#pragma once

#include "menu-action.hpp"
#include "spinner.hpp"

#include <memory>

class menuFeedbackAction final : public menuAction {
public:
    menuFeedbackAction(
        std::string label, ui::TextureHandle check, std::shared_ptr<itemActionStatus> status, std::function<void()> run
    );
};
