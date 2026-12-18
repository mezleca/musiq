#include "overlay-base.hpp"

#include <arbor/surface.hpp>
#include <utility>

using namespace ui;

void OverlayBase::set_cover_gradient(std::function<std::optional<Color>()> source, overlayGradientOptions options) {
    m_cover_accent_source = std::move(source);
    m_gradient_options = options;
}

NavigationScrollStyle OverlayBase::navigation_scroll_style() const {
    if (!m_cover_accent_source) return {};

    const auto accent = m_cover_accent_source();
    const auto& options = m_gradient_options;
    NavigationScrollStyle style;
    if (accent || options.use_theme_fallback) {
        const auto& theme = surface().theme();
        const auto& color = accent ? *accent : theme.background_secondary_color;
        style.background_distance = 380.0f;
        style.gradient_color = interpolate_color(theme.background_color, color, options.cover_mix);
    }

    style.background_distance = options.background_distance.value_or(style.background_distance);
    return style;
}
