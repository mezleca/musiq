#pragma once

#include <arbor/style/theme.hpp>

namespace ui {
    class Style;
}

inline constexpr float NavigationHeight = 64.0f;
inline constexpr float NavigationGradientHeight = 400.0f;
inline constexpr float ArtworkBackgroundDistance = 380.0f;
inline constexpr float NavigationControlOpacity = 0.75f;

enum class MusiqThemeMode {
    Dark,
    Light
};

class MusiqTheme {
public:
    static ui::Theme build(int accent_color, MusiqThemeMode mode = MusiqThemeMode::Dark);

    static ui::Color cover_placeholder_gradient(const ui::Theme& theme);
    static ui::Color cover_gradient_color(const ui::Theme& theme, const ui::Color& accent);
    static ui::Color navigation_control_background(const ui::Color& background, float opacity = NavigationControlOpacity);
    static void style_navigation_control(ui::Style& style, const ui::Theme& theme);
};
