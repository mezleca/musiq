#pragma once

#include <arbor/widgets/widget.hpp>
#include "../../youtube/session.hpp"
#include <functional>

class AuthButtonWidget;
class AccountWidget;
class ThumbnailCache;

class UserProfileWidget final : public ui::Widget {
public:
    UserProfileWidget(ThumbnailCache& thumbnails, std::function<void()> sign_in, std::function<void()> choose_account);

    void set_busy(bool busy);
    void set_user(const std::optional<MusicUser>& user);

private:
    AuthButtonWidget* m_sign_in;
    AccountWidget* m_account;
};
