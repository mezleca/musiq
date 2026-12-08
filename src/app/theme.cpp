#include "theme.hpp"

#include <arbor/style/style.hpp>

using namespace ui;

MusiqTheme::MusiqTheme(MusiqThemeMode mode) {
    build(mode);
}

Color MusiqTheme::cover_placeholder_gradient(const Theme& theme) {
    const auto background = theme.background_color.rgba();
    const float brightness = 0.2126f * background.x + 0.7152f * background.y + 0.0722f * background.z;
    if (brightness >= 0.5f) {
        return gradient(
            GradientType::Linear,
            {{0.0f, theme.background_color}, {0.55f, theme.background_secondary_color}, {1.0f, theme.background_tertiary_color}},
            {0.0f, 0.0f}, {1.0f, 1.0f}
        );
    }

    return gradient(
        GradientType::Linear,
        {{0.0f, theme.header_background_color},
         {0.45f, theme.background_secondary_color},
         {1.0f, theme.background_tertiary_color}},
        {0.0f, 0.0f}, {1.0f, 1.0f}
    );
}

Color MusiqTheme::navigation_control_background(const Color& background, float opacity) {
    const auto color = background.rgba();
    return rgba(color.x, color.y, color.z, color.w * opacity);
}

void MusiqTheme::style_navigation_control(Style& style, const Theme& theme) {
    style.padding({8.0f, 6.0f})
        .background_color(navigation_control_background(theme.background_secondary_color))
        .border(BorderEdge{1.0f, BorderType::Solid})
        .border_color(theme.border_color)
        .border_radius(theme.controls.rounding);
}

static void build_dark_palette(Theme& theme) {
    theme.scrollbar.grab_color = rgb(85, 85, 85);
    theme.scrollbar.grab_hovered_color = rgb(115, 115, 115);
    theme.scrollbar.grab_active_color = rgb(145, 145, 145);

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
}

void MusiqTheme::build(MusiqThemeMode mode) {
    m_palette = {};
    m_palette.scrollbar.background_color = m_palette.transparent;
    m_palette.scrollbar.size = 8.0f;
    m_palette.scrollbar.grab_rounding = 4.0f;
    m_palette.scrollbar.rounding = 4.0f;
    m_palette.controls.rounding = 4.0f;
    m_palette.metrics.popup_rounding = 4.0f;

    if (mode == MusiqThemeMode::Dark) build_dark_palette(m_palette);
}
