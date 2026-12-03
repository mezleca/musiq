#pragma once

#include <arbor/layout/container.hpp>

struct MusicItem;
class ThumbnailCache;

class ChannelCardWidget final : public ui::Container {
public:
    ChannelCardWidget(const MusicItem& item, ThumbnailCache& thumbnails, bool tile = false);
};
