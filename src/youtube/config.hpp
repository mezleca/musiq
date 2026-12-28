#pragma once

#include <string>
#include <string_view>

inline constexpr std::string_view YoutubeMusicApiUrl = "https://music.youtube.com/youtubei/v1";
inline constexpr std::string_view YoutubeMusicWebUrl = "https://music.youtube.com";

struct YoutubeMusicConfig {
    std::string api_url{YoutubeMusicApiUrl};
    std::string web_url{YoutubeMusicWebUrl};
};
