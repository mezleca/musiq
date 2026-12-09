#pragma once

#include <string_view>

struct MusicEndpoint;
struct MusicItem;

class MediaLinkHandler {
public:
    virtual ~MediaLinkHandler() = default;
    virtual bool supports(const MusicEndpoint& endpoint) const = 0;
    virtual void open(const MusicItem& item) = 0;
    virtual bool track_liked(std::string_view video_id, bool liked) const = 0;
    virtual void toggle_track_like(std::string_view video_id, bool liked) = 0;
};
