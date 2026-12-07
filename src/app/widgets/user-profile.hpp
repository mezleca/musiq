#pragma once

#include <arbor/widgets/widget.hpp>
#include <functional>

namespace ui {
    class Texture;
} // namespace ui

class AuthButtonWidget;
class AccountWidget;

class UserProfileWidget final : public ui::Widget {
public:
    UserProfileWidget(std::function<void()> sign_in, std::function<void()> choose_account);

    void set_busy(bool busy);
    void set_user(ui::Texture* avatar);
    void clear_user();

private:
    AuthButtonWidget* m_sign_in;
    AccountWidget* m_account;
};
