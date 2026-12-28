#include "card.hpp"
#include "cover.hpp"
#include "app/widgets/feedback/placeholder.hpp"
#include "app/widgets/text.hpp"
#include "youtube/schema/common.hpp"

#include <arbor/style/theme.hpp>
#include <utility>

using namespace ui;

MusiqText& add_media_card_text(Container& parent, std::string text, FontWeight weight, std::string id) {
    auto& label = parent.add<MusiqText>(std::move(text), weight);
    label.set_id(std::move(id));
    label.set_size({grow(), fit()});
    label.set_overflow(TextOverflow::Ellipsis);
    return label;
}

MediaCardWidget::MediaCardWidget(std::size_t number, bool loading)
    : skeletonNode("", LayoutSize{grow(), fit()}), m_numbered(number != 0) {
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
}

MediaCardWidget::MediaCardWidget(std::size_t number) : MediaCardWidget(number, true) {
    const auto cover_extent = px(cover_size());
    m_artwork = &add<Container>("artwork");
    m_artwork->set_size({cover_extent, cover_extent});
    build_details();
    show_skeleton(*m_details, true);
}

MediaCardWidget::MediaCardWidget(
    const MusicItem& item, ThumbnailCache& thumbnails, MediaLinkHandler& links, std::size_t number, SubtitleFlags subtitle_flags
)
    : MediaCardWidget(number, false) {
    set_item(item, thumbnails, links, subtitle_flags);
}

void MediaCardWidget::set_item(
    const MusicItem& item, ThumbnailCache& thumbnails, MediaLinkHandler& links, SubtitleFlags subtitle_flags
) {
    if (!m_cover) {
        auto& cover_parent = m_artwork ? *m_artwork : *this;
        m_cover = &cover_parent.add<MediaCoverWidget>(thumbnails, cover_size());
        if (!m_details) build_details();
        m_byline = &m_details->add<mediaBylineWidget>(links);
        if (m_cover_placeholder) m_cover_placeholder->set_visible(false);
        show_skeleton(*m_details, false);
        set_enabled(true);
    }

    m_cover->set_thumbnails(item.thumbnails);
    m_title->set_text(item.title);
    m_byline->set_item(item, subtitle_flags);
}

Node& MediaCardWidget::build_skeleton() {
    m_cover_placeholder = &m_artwork->add<PlaceholderCover>(cover_size());
    auto& skeleton = add_details("skeleton");
    skeleton.add<PlaceholderText>(FontWeight::Bold).set_size({grow(), fit()});
    skeleton.add<PlaceholderText>().set_size({grow(), fit()});
    return skeleton;
}

Container& MediaCardWidget::add_details(std::string id) {
    auto& details = add<Container>(std::move(id), StackDirection::Vertical);
    details.set_size({grow(), fit()});
    details.set_spacing(m_numbered ? 2.0f : 4.0f);
    return details;
}

void MediaCardWidget::build_details() {
    m_details = &add_details("details");
    m_title = &add_media_card_text(*m_details, "", FontWeight::Bold, "title");
}

float MediaCardWidget::cover_size() const {
    return m_numbered ? 44.0f : 48.0f;
}

void MediaCardWidget::apply_theme_defaults(const Theme& theme) {
    MusiqButtonWidget::apply_theme_defaults(theme);
    style()
        .padding(BoxInsets{8.0f, m_numbered ? 6.0f : 8.0f})
        .background_color(theme.transparent)
        .border_radius(theme.controls.rounding)
        .border_thickness(0.0f);
}

void MediaCardWidget::set_selected(bool selected) {
    m_title->set_accented(selected);
}

void MediaCardWidget::set_duration(const std::string& duration, bool follows_control) {
    if (duration.empty()) {
        if (m_duration) m_duration->set_visible(false);
        return;
    }

    if (!m_duration) {
        m_duration = &add<MusiqSecondaryText>("", 17.0f);
        m_duration->set_size({fit(), fit()});
        m_duration->set_alignment({1.0f, 0.5f});
        m_duration->style().font_weight(FontWeight::Semibold).padding_right(8.0f);
    }
    m_duration->set_visible(true);
    m_duration->set_text(duration);
    m_duration->style().padding_left(follows_control ? 10.0f : 0.0f);
}
