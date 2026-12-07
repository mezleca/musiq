#include "user-profile.hpp"
#include "button.hpp"
#include "../theme.hpp"
#include "../../utils/path.hpp"

#include <arbor/runtime.hpp>
#include <arbor/surface.hpp>
#include <arbor/widgets/image.hpp>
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

        configure_all_styles([&theme](Style& style) {
            style.background_color(navigation_control_background(theme.background_secondary_color));
            style.border_color(theme.border_color);
        });
        for (const auto type : {StyleType::HOVER, StyleType::ACTIVE}) {
            style(type).background_color(navigation_control_background(theme.accent_color));
        }
    }
};

class AccountWidget final : public Widget {
public:
    AccountWidget() : Widget("account", StackDirection::Horizontal, "AccountWidget", InputMode::Target) {
        set_size({fit(), fit()});
        set_content_alignment(Anchor::Center);
        set_visible(false);
        configure_all_styles([](Style& style) { style.cursor(ImGuiMouseCursor_Hand); });

        m_avatar = &add<ImageWidget>();
        m_avatar->set_size({px(40), px(40)});
        m_avatar->set_fit(ImageFit::Cover);
        m_avatar->configure_all_styles([](Style& style) { style.border_radius(20.0f); });
    }

    void set_avatar(Texture* texture) {
        if (texture) {
            m_avatar->set_texture(texture);
        } else {
            auto& textures = surface().runtime().textures();
            m_avatar->set_texture(textures.acquire("missing-artwork", utils::path::from_resources("icons/missing.svg")));
        }
    }

private:
    ImageWidget* m_avatar;
};

UserProfileWidget::UserProfileWidget(std::function<void()> sign_in, std::function<void()> choose_account)
    : Widget("user-profile", "UserProfileWidget", InputMode::None) {
    set_size({fit(), fit()});

    m_sign_in = &add<AuthButtonWidget>();
    m_sign_in->on_click([this, sign_in = std::move(sign_in)] {
        set_busy(true);
        sign_in();
    });

    m_account = &add<AccountWidget>();
    m_account->on_event(EventType::Click, [choose_account = std::move(choose_account)](UiEvent&) { choose_account(); });
}

void UserProfileWidget::set_busy(bool busy) {
    m_sign_in->set_enabled(!busy);
    m_account->set_enabled(!busy);
    m_sign_in->set_text(busy ? "Signing in..." : "Sign in");
}

void UserProfileWidget::set_user(Texture* avatar) {
    m_account->set_avatar(avatar);
    m_sign_in->set_visible(false);
    m_account->set_visible(true);
}

void UserProfileWidget::clear_user() {
    m_account->set_avatar(nullptr);
    m_account->set_visible(false);
    m_sign_in->set_visible(true);
    set_busy(false);
}
