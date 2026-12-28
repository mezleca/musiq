#include "profile.hpp"
#include "app/widgets/button.hpp"
#include "app/widgets/media/cover.hpp"
#include "app/theme.hpp"

#include <utility>

using namespace ui;

class AuthButtonWidget final : public MusiqButtonWidget {
public:
    AuthButtonWidget() : MusiqButtonWidget("Sign in", {grow(), fit()}) {
        set_type_name("AuthButtonWidget");
    }

protected:
    void apply_theme_defaults(const Theme& theme) override {
        MusiqButtonWidget::apply_theme_defaults(theme);

        style().background_color(MusiqTheme::navigation_control_background(theme.background_secondary_color));
        style().border_color(theme.border_color);
        set_widget_style(button_style(theme, MusiqTheme::navigation_control_background(theme.accent_color)));
    }
};

class AccountWidget final : public Widget {
public:
    explicit AccountWidget(ThumbnailCache& thumbnails)
        : Widget("account", StackDirection::Horizontal, "AccountWidget", InputMode::Target) {
        set_size({fit(), fit()});
        set_content_alignment(Anchor::Center);
        set_visible(false);
        style().cursor(ImGuiMouseCursor_Hand);

        m_avatar = &add<avatarWidget>(thumbnails, 40.0f);
    }

    void set_avatars(std::span<const MusicThumbnail> avatars) {
        m_avatar->set_thumbnails(avatars);
    }

private:
    avatarWidget* m_avatar;
};

UserProfileWidget::UserProfileWidget(
    ThumbnailCache& thumbnails, std::function<void()> sign_in, std::function<void()> choose_account
)
    : Widget("user-profile", "UserProfileWidget", InputMode::None) {
    set_size({fit(), fit()});

    m_sign_in = &add<AuthButtonWidget>();
    m_sign_in->on_click([this, sign_in = std::move(sign_in)] {
        set_busy(true);
        sign_in();
    });

    m_account = &add<AccountWidget>(thumbnails);
    m_account->on_event(EventType::Click, [choose_account = std::move(choose_account)](UiEvent&) { choose_account(); });
}

void UserProfileWidget::set_busy(bool busy) {
    m_sign_in->set_enabled(!busy);
    m_account->set_enabled(!busy);
    m_sign_in->set_text(busy ? "Signing in..." : "Sign in");
}

void UserProfileWidget::set_user(const std::optional<MusicUser>& user) {
    m_account->set_avatars(user ? std::span<const MusicThumbnail>(user->avatars) : std::span<const MusicThumbnail>{});
    m_account->set_visible(user.has_value());
    m_sign_in->set_visible(!user);
    if (!user) set_busy(false);
}
