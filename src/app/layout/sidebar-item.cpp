#include "sidebar-item.hpp"
#include "app/widgets/text.hpp"
#include "app/widgets/media/cover.hpp"
#include "app/widgets/media/link.hpp"
#include "utils/path.hpp"

#include <arbor/resources/texture-registry.hpp>
#include <arbor/runtime.hpp>
#include <arbor/surface.hpp>
#include <arbor/widgets/image.hpp>
#include <utility>

using namespace ui;

static MusiqText& add_label(Container& parent, std::string text, float size = 16.0f) {
    auto& label = parent.add<MusiqText>(std::move(text), FontWeight::Regular, size);
    label.set_size({grow(), fit()});
    label.set_overflow(TextOverflow::Ellipsis);
    return label;
}

OptionsWidget::OptionsWidget(std::string id, std::string text, std::string icon_path, bool selected)
    : OptionsWidget(std::move(id)) {
    m_selected = selected;
    m_icon_path = std::move(icon_path);
    m_icon = &add<ImageWidget>();
    m_icon->set_size({px(24), px(24)});
    m_icon->set_fit(ImageFit::Contain);
    add_label(*this, std::move(text));
}

OptionsWidget::OptionsWidget(std::string id) : Widget(std::move(id), StackDirection::Horizontal, "OptionsWidget") {
    set_size({grow(), px(40)});
    set_content_alignment({0.0f, 0.5f});
    set_spacing(12.0f);
}

OptionsWidget::OptionsWidget(const MusicItem& playlist, ThumbnailCache& thumbnails, MediaLinkHandler& links)
    : OptionsWidget(playlist.endpoint.browse_id) {
    set_size({grow(), px(56)});
    m_cover = &add<MediaCoverWidget>(thumbnails, 40.0f);

    auto& details = add<Container>("details", StackDirection::Vertical);
    details.set_size({grow(), fit()});
    details.set_spacing(2.0f);
    details.style().padding_right(32.0f);
    m_title = &add_label(details, "", 17.0f);
    m_creator = &details.add<mediaBylineWidget>(links);
    set_playlist(playlist);
}

void OptionsWidget::set_playlist(const MusicItem& playlist) {
    m_playlist = playlist;
    m_cover->set_thumbnails(playlist.thumbnails);
    m_title->set_text(playlist.title);
    m_creator->set_item(playlist, SubtitleFlags::Artist);
}

void OptionsWidget::set_selected(bool selected) {
    m_selected = selected;

    if (m_title) {
        m_title->set_accented(selected);
    }
}

void OptionsWidget::paint_surface(const PaintContext& context) const {
    const auto* current_theme = theme();
    if (current_theme == nullptr) {
        Widget::paint_surface(context);
        return;
    }

    const auto input = subtree_input_state();
    const Color* background = &context.style.background_color().value;
    if (enabled() && input.active) {
        background = &current_theme->controls.active_color;
    } else if (enabled() && input.hovered) {
        background = &current_theme->controls.hover_color;
    } else if (m_selected) {
        background = &current_theme->header_background_color;
    }
    context.painter.frame_surface(context.rect, context.style, *background);
}

void OptionsWidget::apply_theme_defaults(const Theme& theme) {
    Widget::apply_theme_defaults(theme);

    style().padding({8.0f, 4.0f, 8.0f, 4.0f});
    style().border_thickness(0.0f);
    style().border_radius(theme.controls.rounding);
    style().background_color(theme.transparent);
    style().cursor(ImGuiMouseCursor_Hand);

    if (!m_icon_path.empty()) {
        auto& textures = surface().runtime().textures();
        m_icon->set_texture(textures.acquire(m_icon_path, utils::path::from_resources(m_icon_path)));
        m_icon->style().color(theme.text_color);
    }
}
