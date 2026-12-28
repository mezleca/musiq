#pragma once

#include <arbor/widgets/widget.hpp>

#include <functional>
#include <optional>
#include <string>

class MusiqAccentIconButtonWidget;
class MusiqText;
class SearchBarWidget;
class UserProfileWidget;
class ThumbnailCache;
struct MusicSuggestions;

struct NavigationScrollStyle {
    float background_distance = 11.0f;
    std::optional<ui::Color> gradient_color{};
};

struct NavigationBarActions {
    std::function<void()> back;
    std::function<void()> forward;
    std::function<void(std::string)> submit_search;
    std::function<void(std::string)> suggest;
    std::function<void()> sign_in;
    std::function<void()> choose_channel;
};

class NavigationGradient final : public ui::Container {
public:
    NavigationGradient();
    void set_color(std::optional<ui::Color> color);

protected:
    void on_update(float dt) override;

private:
    std::optional<ui::Color> m_target;
    ui::Color m_color = ui::rgba(0, 0, 0, 0);
    ui::Color m_painted_color = m_color;
};

class NavigationBar final : public ui::Widget {
public:
    NavigationBar(NavigationGradient& gradient, ThumbnailCache& thumbnails, NavigationBarActions actions);
    void set_history_enabled(bool back, bool forward);
    void set_title(std::string title);
    void focus_search();
    void set_search_suggestions(const MusicSuggestions& suggestions);
    UserProfileWidget& profile();
    void update_scroll(const ui::Scroll& scroll, const NavigationScrollStyle& style);

private:
    NavigationGradient& m_gradient;
    MusiqAccentIconButtonWidget* m_back;
    MusiqAccentIconButtonWidget* m_forward;
    SearchBarWidget* m_search;
    MusiqText* m_title;
    UserProfileWidget* m_profile;
};
