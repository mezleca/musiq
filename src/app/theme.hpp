#pragma once

#include <arbor/style/theme.hpp>

namespace ui {
    class Style;
}

inline constexpr float NavigationHeight = 64.0f;
inline constexpr float NavigationGradientHeight = 400.0f;
inline constexpr float NavigationControlOpacity = 0.75f;

enum class MusiqThemeMode {
    Dark,
    Light
};

class MusiqTheme {
public:
    explicit MusiqTheme(MusiqThemeMode mode = MusiqThemeMode::Dark);

    void build(MusiqThemeMode mode);
    const ui::Theme& palette() const {
        return m_palette;
    }

    static ui::Color cover_placeholder_gradient(const ui::Theme& theme);
    static ui::Color navigation_control_background(const ui::Color& background, float opacity = NavigationControlOpacity);
    static void style_navigation_control(ui::Style& style, const ui::Theme& theme);

private:
    ui::Theme m_palette;
};
