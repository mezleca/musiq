#pragma once

#include "app/widgets/button.hpp"
#include "link.hpp"
#include "app/widgets/feedback/skeleton.hpp"

#include <cstddef>
#include <string>

class MediaCoverWidget;
class MusiqSecondaryText;
class MusiqText;
class ThumbnailCache;

MusiqText& add_media_card_text(ui::Container& parent, std::string text, ui::FontWeight weight, std::string id);

class MediaCardWidget final : public skeletonNode<MusiqButtonWidget> {
public:
    explicit MediaCardWidget(std::size_t number = 0);
    MediaCardWidget(
        const MusicItem& item, ThumbnailCache& thumbnails, MediaLinkHandler& links, std::size_t number = 0,
        SubtitleFlags subtitle_flags = SubtitleFlags::Artist
    );
    void set_item(const MusicItem& item, ThumbnailCache& thumbnails, MediaLinkHandler& links, SubtitleFlags subtitle_flags);
    void set_selected(bool selected);
    void set_duration(const std::string& duration, bool follows_control);

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;
    ui::Node& build_skeleton() override;

private:
    MediaCardWidget(std::size_t number, bool loading);
    ui::Container& add_details(std::string id);
    void build_details();
    float cover_size() const;

    const bool m_numbered;
    ui::Container* m_artwork = nullptr;
    ui::Container* m_details = nullptr;
    MusiqText* m_title = nullptr;
    ui::Node* m_cover_placeholder = nullptr;
    MediaCoverWidget* m_cover = nullptr;
    mediaBylineWidget* m_byline = nullptr;
    MusiqSecondaryText* m_duration = nullptr;
};
