#include "dlp.hpp"
#include "youtube/session.hpp"
#include "youtube/schema/request.hpp"
#include "utils/json.hpp"
#include "utils/log.hpp"
#include "utils/path.hpp"

#include <boost/process/v2/popen.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/post.hpp>
#include <boost/asio/use_future.hpp>
#include <boost/asio/write.hpp>
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <stdexcept>
#include <system_error>
#include <utility>
#include <vector>

namespace process = boost::process::v2;
namespace asio = boost::asio;

static constexpr std::string_view ProgressPrefix = "musiq-progress";
static constexpr std::size_t MaxOutput = 1024 * 1024;
static constexpr std::size_t MaxProgressLine = 64 * 1024;

YtDlp::YtDlp(utils::BinaryRequest extractor, utils::BinaryRequest runtime)
    : m_extractor(std::move(extractor)), m_runtime(std::move(runtime)) {}

void YtDlp::prepare(std::stop_token stop) {
    try {
        std::call_once(m_prepared, [this, stop] {
            m_extractor_path = m_extractor.install(stop).at(0);
            m_runtime_path = m_runtime.install(stop).at(0);
        });
    } catch (...) {
        if (stop.stop_requested()) return;
        throw;
    }
}

static std::string authentication_config(const YoutubeMusicSession& session) {
    const auto headers = session.authentication_headers();
    if (!headers) return {};

    // pass cookies through stdin to keep them out of process arguments and off disk
    auto config = "--add-headers " + json("Cookie:" + headers->at("Cookie")).dump() + "\n";
    if (!session.data_sync_token().empty()) {
        config += "--extractor-args " + json("youtube:data_sync_id=" + session.data_sync_token()).dump() + "\n";
    }
    return config;
}

struct dlpRunOptions {
    std::string_view config{};
    std::chrono::seconds timeout{};
    std::stop_token stop{};
    std::function<void(float)> on_progress{};
    bool capture_output = true;
};

static void parse_progress_line(std::string_view line, const std::function<void(float)>& report) {
    if (!line.starts_with(ProgressPrefix)) return;

    line.remove_prefix(ProgressPrefix.size());
    while (!line.empty() && (line.front() == ' ' || line.front() == '\t'))
        line.remove_prefix(1);
    const auto percent_end = line.find('%');
    if (percent_end == std::string_view::npos) return;

    float percent = 0.0f;
    const auto [end, error] = std::from_chars(line.data(), line.data() + percent_end, percent);
    if (error != std::errc{} || end == line.data()) return;
    report(std::clamp(percent / 100.0f, 0.0f, 1.0f));
}

std::string YtDlp::run_track(const std::string& video_id, std::initializer_list<std::string> options, const dlpRunOptions& run) {
    prepare(run.stop);
    if (run.stop.stop_requested()) return {};

    std::vector<std::string> args{
        "--ignore-config",  "--no-playlist",
        "--socket-timeout", "10",
        "--retries",        "1",
        "--js-runtimes",    "deno:" + utils::path::to_utf8(m_runtime_path),
    };
    args.insert(args.end(), options.begin(), options.end());
    args.emplace_back("--");
    args.push_back("https://www.youtube.com/watch?v=" + video_id);

    std::string output;
    asio::io_context io;
    process::popen child(io, process::filesystem::path(m_extractor_path.native()), args);
    asio::write(child.get_stdin(), asio::buffer(run.config));
    child.get_stdin().close();

    const auto abort = [&] {
        boost::system::error_code ignored;
        child.terminate(ignored);
        child.get_stdout().close(ignored);
    };
    // run cancellation on the process executor and close stdout to unblock pending reads
    const std::stop_callback cancel(run.stop, [&] { asio::post(io, abort); });
    auto exit = child.async_wait(asio::use_future);

    // bound stdout so a malformed extractor response cannot grow the buffer indefinitely
    bool reached_eof = false;
    bool output_overflow = false;
    bool stdout_failed = false;
    std::array<char, 4096> chunk{};
    std::string progress_line;
    std::function<void()> read_next;
    read_next = [&] {
        child.get_stdout().async_read_some(asio::buffer(chunk), [&](const auto& error, std::size_t size) {
            if (size > 0) {
                if (run.capture_output) {
                    if (output.size() + size > MaxOutput) {
                        output_overflow = true;
                        abort();
                        return;
                    }
                    output.append(chunk.data(), size);
                }
                if (run.on_progress) {
                    progress_line.append(chunk.data(), size);
                    std::size_t start = 0;
                    while (true) {
                        const auto end = progress_line.find('\n', start);
                        if (end == std::string::npos) break;
                        parse_progress_line(std::string_view(progress_line).substr(start, end - start), run.on_progress);
                        start = end + 1;
                    }
                    progress_line.erase(0, start);
                    if (progress_line.size() > MaxProgressLine) progress_line.clear();
                }
            }

            if (error == asio::error::eof) {
                reached_eof = true;
                return;
            }
            if (error) {
                if (error != asio::error::operation_aborted) {
                    stdout_failed = true;
                    abort();
                }
                return;
            }
            read_next();
        });
    };
    read_next();

    if (run.timeout.count()) {
        io.run_for(run.timeout);
    } else {
        io.run();
    }
    // drain cancelled reads before releasing the output buffer on timeout
    if (!io.stopped()) {
        abort();
        io.run();
        throw std::runtime_error("yt-dlp resolution timed out");
    }
    if (run.stop.stop_requested()) return {};
    if (output_overflow) throw std::runtime_error("yt-dlp stdout exceeded the size limit");
    if (stdout_failed) throw std::runtime_error("yt-dlp stdout read failed");
    if (const int code = exit.get(); code != 0) {
        throw std::runtime_error("yt-dlp exited with status " + std::to_string(code));
    }
    if (!reached_eof) throw std::runtime_error("yt-dlp stdout did not reach EOF");
    return output;
}

static AudioSource parse_audio_source(const json& data) {
    const json::json_pointer header("/http_headers/User-Agent");
    const auto* agent = data.contains(header) ? data.at(header).get_ptr<const std::string*>() : nullptr;
    auto user_agent = agent ? *agent : std::string(music_client_profile(MusicClient::VisionOs).user_agent);
    const auto protocol = data.value("protocol", std::string{});
    const bool hls = protocol == "m3u8" || protocol == "m3u8_native";
    const auto size = hls ? 0 : data.at("filesize").get<std::int64_t>();
    return AudioSource{data.at("url").get<std::string>(), std::move(user_agent), size, hls};
}

YoutubeResult<AudioSource>
YtDlp::resolve(const YoutubeMusicSession& session, const std::string& video_id, const std::string& reason) {
    LOG_INFO("[player] using yt-dlp fallback: {}", reason);
    try {
        const auto config = authentication_config(session);
        const auto output = run_track(
            video_id,
            {"--no-warnings", "--extractor-retries", "1", "--config-locations", "-", "--format",
             "bestaudio[protocol=https][filesize>0]/bestaudio[protocol=m3u8_native]/bestaudio[protocol=m3u8]",
             "--dump-single-json"},
            {.config = config, .timeout = std::chrono::seconds(60)}
        );
        return parse_audio_source(json::parse(output));
    } catch (const std::exception& error) {
        return youtube_error(YoutubeErrorKind::Api, std::string("yt-dlp fallback failed: ") + error.what());
    }
}

void YtDlp::download(
    const std::string& video_id, const std::filesystem::path& directory, std::stop_token stop,
    std::function<void(float)> on_progress
) {
    if (video_id.size() != 11 ||
        video_id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos) {
        throw std::invalid_argument("invalid YouTube video ID");
    }
    if (stop.stop_requested()) return;

    std::filesystem::create_directories(directory);
    run_track(
        video_id,
        {"--no-overwrites", "--quiet", "--progress", "--newline", "--progress-delta", "0.1", "--progress-template",
         "download:musiq-progress %(progress._percent_str)s", "--format", "bestaudio", "--paths",
         "home:" + utils::path::to_utf8(directory), "--output", "%(title).150B [%(id)s].%(ext)s"},
        {.stop = stop, .on_progress = std::move(on_progress), .capture_output = false}
    );
}
