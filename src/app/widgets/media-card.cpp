#include "media-card.hpp"
#include "media-cover.hpp"
#include "placeholder.hpp"
#include "text.hpp"
#include <arbor/surface.hpp>

using namespace ui;

void add_media_card_text(Container& parent, std::string text, FontWeight weight, std::string id, bool loading) {
    MusiqText& label = loading ? parent.add<PlaceholderText>(weight) : parent.add<MusiqText>(std::move(text), weight);
    label.set_id(std::move(id));
    label.set_size({grow(), fit()});
    label.set_overflow(TextOverflow::Ellipsis);
}

MediaCardWidget::MediaCardWidget(
    const MusicItem& item, ThumbnailCache& thumbnails, MediaLinkHandler& links, bool loading, std::size_t number,
    SubtitleFlags subtitle_flags
)
    : MusiqButtonWidget("", {grow(), fit()}), m_numbered(number != 0) {
    set_type_name("MediaCardWidget");
    set_direction(StackDirection::Horizontal);
    set_spacing(10.0f);
    set_content_alignment(Anchor::CenterLeft);
    set_enabled(!loading);

    if (m_numbered) {
        auto& index = add<MusiqSecondaryText>(std::to_string(number), 17.0f);
        index.set_id("index");
        index.set_size({px(28), fit()});
        index.set_alignment({0.5f, 0.5f});
        index.style().font_weight(FontWeight::Semibold);
    }

    const float cover_size = m_numbered ? 44.0f : 48.0f;
    if (loading) {
        add<PlaceholderCover>(cover_size);
    } else {
        add<MediaCoverWidget>(thumbnails, cover_size, item.thumbnails);
    }

    auto& details = add<Container>("details", StackDirection::Vertical);
    details.set_size({grow(), fit()});
    details.set_spacing(m_numbered ? 2.0f : 4.0f);
    add_media_card_text(details, item.title, FontWeight::Bold, "title", loading);
    if (loading) {
        add_media_card_text(details, "", FontWeight::Regular, "artist", true);
    } else {
        details.add<mediaBylineWidget>(links).set_item(item, subtitle_flags);
    }
}

void MediaCardWidget::apply_theme_defaults(const Theme& theme) {
    MusiqButtonWidget::apply_theme_defaults(theme);
    style()
        .padding(BoxInsets{8.0f, m_numbered ? 6.0f : 8.0f})
        .background_color(theme.transparent)
        .border_radius(theme.controls.rounding)
        .border_thickness(0.0f);
    set_highlight_color(theme.controls.hover_color);
}

void MediaCardWidget::set_selected(bool selected) {
    static_cast<MusiqText*>(find("title"))->set_accented(selected);
}

void MediaCardWidget::add_duration(const std::string& duration, bool follows_control) {
    if (duration.empty()) return;

    auto& label = add<MusiqSecondaryText>(duration, 17.0f);
    label.set_size({fit(), fit()});
    label.set_alignment({1.0f, 0.5f});
    label.style().font_weight(FontWeight::Semibold).padding_right(8.0f).padding_left(follows_control ? 10.0f : 0.0f);
}
