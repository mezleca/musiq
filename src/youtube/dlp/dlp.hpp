#pragma once

#include "youtube/error.hpp"
#include "playback/source.hpp"
#include "utils/github-release.hpp"

#include <filesystem>
#include <functional>
#include <initializer_list>
#include <mutex>
#include <stop_token>
#include <string>

class YoutubeMusicSession;
struct dlpRunOptions;

class YtDlp {
public:
    YtDlp(utils::BinaryRequest extractor, utils::BinaryRequest runtime);

    void prepare(std::stop_token stop = {});
    YoutubeResult<AudioSource>
    resolve(const YoutubeMusicSession& session, const std::string& video_id, const std::string& reason);
    void download(
        const std::string& video_id, const std::filesystem::path& directory, std::stop_token stop,
        std::function<void(float)> on_progress = {}
    );

private:
    std::string run_track(const std::string& video_id, std::initializer_list<std::string> options, const dlpRunOptions& run);

    utils::BinaryRequest m_extractor;
    utils::BinaryRequest m_runtime;
    std::filesystem::path m_extractor_path;
    std::filesystem::path m_runtime_path;
    std::once_flag m_prepared;
};
