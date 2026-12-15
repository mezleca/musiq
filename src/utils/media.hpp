#pragma once

#include <span>
#include <string>
#include <stop_token>

struct MusicItem;
struct MusicEndpoint;
struct MusicThumbnail;
struct MusicTextRun;

namespace utils::media {
    bool is_playlist_destination(const MusicEndpoint& endpoint);
    std::string subtitle_part(const MusicItem& item, int index = 0);
    std::string media_type(const MusicItem& item);
    std::string media_artist(const MusicItem& item);
    const MusicTextRun* media_album(const MusicItem& item);

    // choose the smallest variant that fills a square in physical pixels, or the largest available
    const MusicThumbnail* select_thumbnail(std::span<const MusicThumbnail> thumbnails, float pixel_size);
    std::string fetch_thumbnail(const std::string& url, std::stop_token stop = {});
} // namespace utils::media
