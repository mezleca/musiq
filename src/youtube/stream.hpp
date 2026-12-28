#pragma once

#include "config.hpp"
#include "error.hpp"
#include "playback/source.hpp"

#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>

struct MusicFormat;
struct MusicStreamingData;
class YoutubeMusicClient;
class YoutubeMusicSession;
class YtDlp;

class YoutubeMediaStream {
public:
    explicit YoutubeMediaStream(YoutubeMusicConfig config = {}, std::shared_ptr<YtDlp> dlp = {});
    static const MusicFormat* select_audio_format(const MusicStreamingData& data);
    void warm_up();
    YoutubeResult<AudioSource> resolve_direct(const std::string& video_id);
    YoutubeResult<AudioSource> resolve(const YoutubeMusicSession& session, const std::string& video_id);

private:
    YoutubeResult<std::string> visitor_data(const YoutubeMusicClient& client);
    void reject_visitor(std::string_view visitor, bool retry_exhausted);

    YoutubeMusicConfig m_config;
    std::shared_ptr<YtDlp> m_dlp;
    std::mutex m_mutex;
    std::string m_visitor_data;
    std::chrono::steady_clock::time_point m_visitor_expires;
    std::chrono::steady_clock::time_point m_visitor_recovery_after;
    bool m_visitor_rejected = false;
};
