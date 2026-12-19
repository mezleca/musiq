#pragma once

#include "button.hpp"
#include "media-link.hpp"

#include <cstddef>

class ThumbnailCache;

void add_media_card_text(ui::Container& parent, std::string text, ui::FontWeight weight, std::string id, bool loading = false);

class MediaCardWidget final : public MusiqButtonWidget {
public:
    MediaCardWidget(
        const MusicItem& item, ThumbnailCache& thumbnails, MediaLinkHandler& links, bool loading = false, std::size_t number = 0,
        SubtitleFlags subtitle_flags = SubtitleFlags::Artist
    );
    void set_selected(bool selected);
    void add_duration(const std::string& duration, bool follows_control);

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;

private:
    const bool m_numbered;
};
