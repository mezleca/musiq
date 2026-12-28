#include "github-release.hpp"
#include "http/client.hpp"
#include "log.hpp"
#include "system.hpp"

#include <boost/hash2/sha2.hpp>
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#include <miniz.h>
#include <format>
#include <fstream>
#include <memory>
#include <random>
#include <stdexcept>
#include <stop_token>
#include <string_view>
#include <system_error>

using namespace utils;

static void write_binary(const std::filesystem::path& path, std::string_view bytes, bool archived) {
    std::unique_ptr<void, decltype(&mz_free)> extracted(nullptr, mz_free);

    if (archived) {
        mz_zip_archive archive{};
        if (!mz_zip_reader_init_mem(&archive, bytes.data(), bytes.size(), 0)) {
            throw std::runtime_error("invalid tool archive");
        }

        std::size_t size = 0;
        const auto member = path.filename().string();

        extracted.reset(mz_zip_reader_extract_file_to_heap(&archive, member.c_str(), &size, 0));
        mz_zip_reader_end(&archive);
        if (!extracted) {
            throw std::runtime_error("tool binary missing from archive");
        }

        bytes = {static_cast<const char*>(extracted.get()), size};
    }

    std::filesystem::create_directories(path.parent_path());
    auto temporary = path;
    temporary += std::format(".{}.part", std::random_device{}());

    try {
        std::ofstream file(temporary, std::ios::binary);
        file.exceptions(std::ios::failbit | std::ios::badbit);
        file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        file.close();
#ifndef _WIN32
        std::filesystem::permissions(temporary, std::filesystem::perms::owner_all);
#endif
        std::filesystem::rename(temporary, path);
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        throw;
    }
}

static void throw_if_stopped(std::stop_token stop) {
    if (stop.stop_requested()) throw std::runtime_error("tool installation cancelled");
}

static std::filesystem::path
cached_binary(const std::filesystem::path& cache, const std::filesystem::path& filename) {
    std::error_code error;

    const auto root = cache / filename.stem();
    if (!std::filesystem::is_directory(root, error)) {
        return {};
    }

    // prefer the most recently cached verified version when a pinned release is unavailable
    std::filesystem::path newest_path;
    std::filesystem::file_time_type newest_time{};
    for (std::filesystem::directory_iterator entry(root, error), end; !error && entry != end; entry.increment(error)) {
        const auto candidate = entry->path() / filename;
        std::error_code status_error;
        if (!std::filesystem::is_regular_file(candidate, status_error)) {
            continue;
        }

        const auto modified = std::filesystem::last_write_time(candidate, status_error);
        if (status_error) {
            continue;
        }

        if (newest_path.empty() || modified > newest_time) {
            newest_path = candidate;
            newest_time = modified;
        }
    }

    return newest_path;
}

static std::filesystem::path install_binary(
    const BinaryItem& item, const std::filesystem::path& cache, std::string_view release_url, std::stop_token stop
) {
    if (item.checksum.size() != 64 || item.checksum.find_first_not_of("0123456789abcdef") != std::string::npos) {
        throw std::invalid_argument(std::format("invalid SHA-256 checksum for {}", item.name));
    }

    const std::filesystem::path filename(item.executable_name);
    auto path = cache / filename.stem() / item.checksum / filename;
    if (std::filesystem::is_regular_file(path)) {
        return path;
    }

    throw_if_stopped(stop);

    const auto url = std::format("{}/{}", release_url, item.name);
    LOG_INFO("[tools] downloading {}", url);

    const auto response = http::request({
        .url = url,
        .headers = {{"User-Agent", "musiq"}},
        .parameters = {},
        .timeout = std::chrono::seconds(120),
        .connect_timeout = std::chrono::seconds(5),
        .follow_redirects = true,
        .stop = stop,
        .response_limit = 128 * 1024 * 1024,
    });

    throw_if_stopped(stop);

    if (!http::successful(response)) {
        if (const auto fallback = cached_binary(cache, filename); !fallback.empty()) {
            LOG_WARN("[tools] could not download {}; using a cached copy", item.name);
            return fallback;
        }
        throw std::runtime_error(std::format("tool download failed (HTTP {})", response.status_code));
    }

    // verify the release asset before extracting or writing it
    boost::hash2::sha2_256 hash;
    hash.update(response.text.data(), response.text.size());
    if (boost::hash2::to_string(hash.result()) != item.checksum) {
        throw std::runtime_error("tool checksum mismatch");
    }

    throw_if_stopped(stop);
    write_binary(path, response.text, item.name.ends_with(".zip"));

    return path;
}

std::vector<std::filesystem::path> BinaryRequest::install(std::stop_token stop) const {
    std::vector<std::filesystem::path> paths;
    paths.reserve(items.size());

    const auto cache = get_app_dir() / "tools";
    for (const auto& item : items) {
        throw_if_stopped(stop);
        paths.push_back(install_binary(item, cache, release_url, stop));
    }

    return paths;
}
