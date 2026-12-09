#include "navigation-bar.hpp"
#include "button.hpp"
#include "search-bar.hpp"
#include "text.hpp"
#include "user-profile.hpp"
#include "../theme.hpp"

#include <arbor/surface.hpp>

#include <algorithm>
#include <utility>

using namespace ui;

class navigationHistoryControls final : public Container {
public:
    navigationHistoryControls() : Container("history", StackDirection::Horizontal) {
        set_size({fit(), fit()});
        set_content_alignment(Anchor::CenterLeft);
        set_spacing(8.0f);
    }

protected:
    void apply_theme_defaults(const Theme& theme) override {
        Container::apply_theme_defaults(theme);

        configure_all_styles([&theme](Style& style) { MusiqTheme::style_navigation_control(style, theme); });
    }
};

class navigationHistoryButton final : public MusiqAccentIconButtonWidget {
public:
    explicit navigationHistoryButton(std::string icon) : MusiqAccentIconButtonWidget(std::move(icon), 36.0f) {
        set_size({px(36), px(34)});
    }
};

NavigationGradient::NavigationGradient() : Container("content-gradient") {
    set_layout({.size = {grow(), px(NavigationGradientHeight)}, .in_flow = false});
    set_input_mode(InputMode::None);
}

void NavigationGradient::set_color(std::optional<Color> color) {
    if (m_target == color) {
        return;
    }

    m_target = color;
    const auto current = m_color.rgba();
    if (color && current.w == 0.0f) {
        const auto target = color->rgba();
        m_color = rgba(target.x, target.y, target.z, 0.0f);
    }

    animator().cancel();
    animator().animate().to(m_color, color.value_or(rgba(current.x, current.y, current.z, 0.0f)), {0.22f});
}

void NavigationGradient::on_update(float) {
    if (m_painted_color == m_color) {
        return;
    }

    m_painted_color = m_color;
    const auto color = m_color.rgba();
    const auto background = gradient(
        GradientType::Linear,
        {{0.0f, m_color},
         {0.32f, rgba(color.x, color.y, color.z, color.w * 0.7f)},
         {0.68f, rgba(color.x, color.y, color.z, color.w * 0.22f)},
         {1.0f, rgba(color.x, color.y, color.z, 0.0f)}},
        {0.0f, 0.0f}, {0.0f, 1.0f}
    );
    configure_all_styles([&background](Style& style) { style.background_color(background); });
}

NavigationBar::NavigationBar(NavigationGradient& gradient, NavigationBarActions actions)
    : Widget("navigation", StackDirection::Horizontal), m_gradient(gradient) {
    set_size({grow(), px(NavigationHeight)});
    set_content_alignment(Anchor::CenterLeft);
    set_spacing(8.0f);
    configure_all_styles([](Style& style) { style.padding({16.0f, 8.0f}).blur(15.0f); });

    on_event([](UiEvent& event) {
        if (event.type != EventType::Scroll && ui::contains(EventMask::Pointer, event_mask(event.type))) {
            event.stop_propagation();
        }
    });

    auto& history = add<navigationHistoryControls>();
    m_back = &history.add<navigationHistoryButton>("icons/chevron-left.svg");
    m_back->on_click(std::move(actions.back));

    m_forward = &history.add<navigationHistoryButton>("icons/chevron-right.svg");
    m_forward->on_click(std::move(actions.forward));
    set_history_enabled(false, false);

    m_search = &add<SearchBarWidget>(std::move(actions.submit_search), std::move(actions.suggest));
    m_search->set_size({{grow(4), px(0), px(400)}, fit()});

    m_title = &add<MusiqText>("", FontWeight::Bold, 22.0f);
    m_title->set_layout({
        .size = {fit(), fit()},
        .placement = {.anchor = Anchor::Center, .origin = Anchor::Center, .offset = {}},
        .in_flow = false,
    });
    m_title->set_alignment({0.5f, 0.5f});
    m_title->set_visible(false);

    add<Container>("profile-spacer").set_size({grow(), px(1)});
    m_profile = &add<UserProfileWidget>(std::move(actions.sign_in), std::move(actions.choose_channel));
}

void NavigationBar::set_history_enabled(bool back, bool forward) {
    m_back->set_enabled(back);
    m_forward->set_enabled(forward);
}

void NavigationBar::show_page(std::string title, std::string query) {
    const bool show_title = !title.empty();
    m_search->set_visible(!show_title);
    m_title->set_text(std::move(title));
    m_title->set_visible(show_title);
    m_search->set_query(std::move(query));
}

void NavigationBar::set_search_suggestions(const MusicSuggestions& suggestions) {
    m_search->set_suggestions(suggestions);
}

UserProfileWidget& NavigationBar::profile() {
    return *m_profile;
}

void NavigationBar::update_scroll(const Scroll& scroll, const NavigationScrollStyle& scroll_style) {
    const float scroll_y = scroll.position().y / dpi_scale();
    const float background_progress = std::clamp(scroll_y / scroll_style.background_distance, 0.0f, 1.0f);
    const float gradient_progress = std::clamp(scroll_y / NavigationGradientHeight, 0.0f, 1.0f);

    m_gradient.set_color(scroll_style.gradient_color);
    m_gradient.set_opacity(1.0f - gradient_progress, {0.0f});

    const auto& color = surface().theme().background_color;
    const auto channels = color.rgba();
    const auto background = interpolate_color(rgba(channels.x, channels.y, channels.z, 0.0f), color, background_progress);
    configure_all_styles([&background](Style& style) { style.background_color(background); });
}
