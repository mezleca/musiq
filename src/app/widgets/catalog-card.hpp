#pragma once

#include "button.hpp"
#include "context-menu.hpp"

struct MusicItem;
class ThumbnailCache;
class MediaLinkHandler;
class PlaybackController;

class CatalogTileWidget final : public MusiqButtonWidget {
public:
    explicit CatalogTileWidget(
        const MusicItem& item, ThumbnailCache& thumbnails, MediaLinkHandler& links, MediaMenuHandler& menu,
        PlaybackController& playback
    );

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;
};
