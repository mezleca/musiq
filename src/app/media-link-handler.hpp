#pragma once

struct MusicEndpoint;
struct MusicItem;

class MediaLinkHandler {
public:
    virtual ~MediaLinkHandler() = default;
    virtual bool supports(const MusicEndpoint& endpoint) const = 0;
    virtual void open(const MusicItem& item) = 0;
};
