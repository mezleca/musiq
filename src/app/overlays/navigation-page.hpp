#pragma once

#include "../widgets/navigation-bar.hpp"

class NavigationPage : public ui::Container {
public:
    using ui::Container::Container;

    virtual NavigationScrollStyle navigation_scroll_style() const = 0;
};
