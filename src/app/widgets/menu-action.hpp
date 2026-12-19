#pragma once

#include <arbor/widgets/context-menu.hpp>

class menuAction : public ui::ContextMenuItem {
public:
    menuAction(std::string label, std::function<void()> run);
};
