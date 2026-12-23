#include "button.hpp"
#include "../../utils/path.hpp"

#include <arbor/surface.hpp>
#include <arbor/widgets/image.hpp>
#include <arbor/resources/texture-registry.hpp>
#include <arbor/runtime.hpp>
#include <utility>

using namespace ui;

MusiqButtonWidget::MusiqButtonWidget(std::string text, LayoutSize size) : ButtonWidget(std::move(text), size) {
    set_type_name("MusiqButtonWidget");
}

void MusiqButtonWidget::apply_theme_defaults(const Theme& theme) {
    ButtonWidget::apply_theme_defaults(theme);
    style().font_size(15.0f);
}

ButtonStyle MusiqButtonWidget::button_style(const Theme& theme, std::optional<Color> highlight) {
    auto appearance = ButtonStyle::from_theme(theme);
    appearance.hover_background = highlight;
    appearance.pressed_background = highlight;
    appearance.flash = highlight;
    return appearance;
}

void MusiqDangerButtonWidget::apply_theme_defaults(const Theme& theme) {
    MusiqButtonWidget::apply_theme_defaults(theme);
    style().background_color(theme.accent_color).color(rgb(255, 255, 255));
    set_widget_style(button_style(theme, theme.accent_hover_color));
}

MusiqIconButtonWidget::MusiqIconButtonWidget(std::string icon_path, float size, float icon_size)
    : MusiqButtonWidget("", {px(size), px(size)}), m_path(std::move(icon_path)) {
    set_type_name("MusiqIconButtonWidget");
    set_content_alignment(Anchor::Center);

    m_icon = &add<ImageWidget>();
    m_icon->set_size({px(icon_size), px(icon_size)});
}

void MusiqIconButtonWidget::apply_theme_defaults(const Theme& theme) {
    MusiqButtonWidget::apply_theme_defaults(theme);

    const auto background = m_selected ? theme.controls.hover_color : theme.transparent;
    style().padding({}).background_color(background).color(theme.text_color).border_thickness(0.0f).border_radius(8.0f);

    const auto hover = m_selected ? theme.transparent : theme.controls.hover_color;
    set_widget_style(button_style(theme, hover));

    load_icon();
}

void MusiqIconButtonWidget::set_selected(bool value) {
    if (m_selected == value) return;
    m_selected = value;
    if (const auto* current_theme = theme()) apply_theme_defaults(*current_theme);
}

void MusiqIconButtonWidget::set_icon(std::string path) {
    if (m_path == path) {
        return;
    }

    m_path = std::move(path);
    load_icon();
}

ImageWidget& MusiqIconButtonWidget::icon() {
    return *m_icon;
}

bool MusiqIconButtonWidget::selected() const {
    return m_selected;
}

void MusiqIconButtonWidget::load_icon() {
    m_icon->set_visible(!m_path.empty());

    if (!m_path.empty()) {
        m_icon->set_texture(surface().runtime().textures().acquire(m_path, utils::path::from_resources(m_path)));
    }
}

void MusiqAccentIconButtonWidget::apply_theme_defaults(const Theme& theme) {
    MusiqIconButtonWidget::apply_theme_defaults(theme);
    style().background_color(theme.transparent);
    set_widget_style(button_style(theme, std::nullopt));

    update_icon_color(theme);
}

void MusiqAccentIconButtonWidget::input_state_changed() {
    MusiqIconButtonWidget::input_state_changed();
    if (const auto* current_theme = theme()) {
        update_icon_color(*current_theme);
    }
}

void MusiqAccentIconButtonWidget::disabled_changed() {
    MusiqIconButtonWidget::disabled_changed();
    if (const auto* current_theme = theme()) {
        update_icon_color(*current_theme);
    }
}

void MusiqAccentIconButtonWidget::update_icon_color(const Theme& theme) {
    const auto state = input_state();
    const bool accented = selected() || (enabled() && (state.hovered || state.active));
    const auto& color = accented ? theme.accent_color : theme.text_color;
    icon().style().color(color);
}
