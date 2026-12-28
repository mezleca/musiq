#pragma once

#include "youtube/error.hpp"
#include "playback/source.hpp"

class YoutubeMusicSession;

namespace dlp {

    YoutubeResult<AudioSource>
    resolve(const YoutubeMusicSession& session, const std::string& video_id, const std::string& reason);

} // namespace dlp
