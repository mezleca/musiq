#include "menu-action.hpp"

menuAction::menuAction(std::string label, std::function<void()> run)
    : ContextMenuItem(action(std::move(label), [run = std::move(run)](ui::ContextMenuWidget&) { run(); })) {}
