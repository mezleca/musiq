#pragma once

#include "button.hpp"
#include "context-menu.hpp"
#include "media-link.hpp"
#include <cstddef>

struct MusicItem;
class ThumbnailCache;
class MediaLinkHandler;
class PlaybackController;

class MediaCardWidget final : public MusiqButtonWidget {
public:
    MediaCardWidget(
        const MusicItem& item, ThumbnailCache& thumbnails, MediaLinkHandler& links, bool loading = false, std::size_t number = 0,
        SubtitleFlags subtitle_flags = SubtitleFlags::Artist
    );
    void set_selected(bool selected);

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;

private:
    const bool m_numbered;
};

class CatalogTileWidget final : public MusiqButtonWidget {
public:
    explicit CatalogTileWidget(
        const MusicItem& item, ThumbnailCache& thumbnails, MediaLinkHandler& links, MediaMenuHandler& menu,
        PlaybackController& playback
    );

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;
};
