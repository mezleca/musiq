#pragma once

#include "action.hpp"
#include "app/widgets/feedback/spinner.hpp"

#include <memory>

class menuFeedbackAction final : public menuAction {
public:
    menuFeedbackAction(
        std::string label, ui::TextureHandle check, std::shared_ptr<itemActionStatus> status, std::function<void()> run
    );
};
