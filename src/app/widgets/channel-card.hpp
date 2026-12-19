#pragma once

#include <arbor/layout/container.hpp>

struct MusicItem;
class ThumbnailCache;
class MediaLinkHandler;

class channelCardBase : public ui::Container {
protected:
    channelCardBase(
        const MusicItem& item, ThumbnailCache& thumbnails, MediaLinkHandler& links, ui::StackDirection direction,
        float avatar_size, float title_size, ImVec2 text_alignment
    );
    void event(ui::UiEvent& event) override;

private:
    const MusicItem& m_item;
    MediaLinkHandler& m_links;
};

class RowChannelCard final : public channelCardBase {
public:
    RowChannelCard(const MusicItem& item, ThumbnailCache& thumbnails, MediaLinkHandler& links);
};

class ChannelCard final : public channelCardBase {
public:
    ChannelCard(const MusicItem& item, ThumbnailCache& thumbnails, MediaLinkHandler& links);
};
