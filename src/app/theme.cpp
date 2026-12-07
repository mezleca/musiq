#include "theme.hpp"

#include <arbor/style/style.hpp>

using namespace ui;

Color navigation_control_background(const Color& background, float opacity) {
    const auto color = background.rgba();
    return rgba(color.x, color.y, color.z, color.w * opacity);
}

void style_navigation_control(Style& style, const Theme& theme) {
    style.padding({8.0f, 6.0f})
        .background_color(navigation_control_background(theme.background_secondary_color))
        .border(BorderEdge{1.0f, BorderType::Solid})
        .border_color(theme.border_color)
        .border_radius(theme.controls.rounding);
}

Theme musiq_theme() {
    Theme theme;

    theme.scrollbar.background_color = theme.transparent;
    theme.scrollbar.grab_color = rgb(85, 85, 85);
    theme.scrollbar.grab_hovered_color = rgb(115, 115, 115);
    theme.scrollbar.grab_active_color = rgb(145, 145, 145);
    theme.scrollbar.size = 8.0f;
    theme.scrollbar.grab_rounding = 4.0f;
    theme.scrollbar.rounding = 4.0f;

    theme.background_color = rgb(15, 15, 18);
    theme.background_secondary_color = rgb(21, 21, 23);
    theme.background_tertiary_color = rgb(12, 12, 18);
    theme.header_background_color = rgb(23, 23, 26);
    theme.text_color = rgb(255, 255, 255);
    theme.text_secondary_color = rgb(180, 180, 180);
    theme.border_color = rgb(48, 48, 48);
    theme.header_border_color = theme.border_color;
    theme.accent_color = rgb(255, 0, 51);
    theme.accent_hover_color = rgb(255, 61, 90);
    theme.button_active_color = rgb(40, 40, 40);
    theme.controls.background_color = rgb(33, 33, 33);
    theme.controls.hover_color = rgb(45, 45, 45);
    theme.controls.active_color = theme.controls.hover_color;
    theme.controls.border_color = theme.border_color;
    theme.controls.mark_color = theme.accent_color;
    theme.controls.rounding = 4.0f;
    theme.metrics.popup_rounding = 4.0f;
    return theme;
}
