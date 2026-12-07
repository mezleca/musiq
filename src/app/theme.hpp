#pragma once

#include <arbor/style/theme.hpp>

namespace ui {
    class Style;
}

inline constexpr float NavigationHeight = 64.0f;
inline constexpr float NavigationControlOpacity = 0.75f;

ui::Theme musiq_theme();
ui::Color navigation_control_background(const ui::Color& background, float opacity = NavigationControlOpacity);
void style_navigation_control(ui::Style& style, const ui::Theme& theme);
