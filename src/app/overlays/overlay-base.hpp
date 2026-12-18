#pragma once

#include "../widgets/navigation-bar.hpp"

#include <functional>
#include <optional>

struct overlayGradientOptions {
    std::optional<float> background_distance;
    float cover_mix = 0.55f;
    bool use_theme_fallback = false;
};

class OverlayBase : public ui::Container {
public:
    using ui::Container::Container;

    NavigationScrollStyle navigation_scroll_style() const;

protected:
    void set_cover_gradient(std::function<std::optional<ui::Color>()> source, overlayGradientOptions options = {});

private:
    std::function<std::optional<ui::Color>()> m_cover_accent_source;
    overlayGradientOptions m_gradient_options;
};
