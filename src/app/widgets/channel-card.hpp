#pragma once

#include <arbor/layout/container.hpp>

struct MusicItem;
class ThumbnailCache;
class MediaLinkHandler;

class ChannelCardWidget final : public ui::Container {
public:
    ChannelCardWidget(const MusicItem& item, ThumbnailCache& thumbnails, MediaLinkHandler& links, bool tile = false);

protected:
    void event(ui::UiEvent& event) override;

private:
    const MusicItem& m_item;
    MediaLinkHandler& m_links;
};
