#pragma once

#include "../../playback/queue.hpp"

#include <arbor/layout/container.hpp>
#include <functional>
#include <string>

class MusiqText;
class SettingsDropdown;

class SettingsOverlay final : public ui::Container {
public:
    static constexpr float NavigationBackgroundTarget = 11.0f;

    SettingsOverlay(
        ui::FontRegistry& fonts, std::function<void()> log_out, std::function<void(int)> volume_changed,
        std::function<void()> clear_cookies, std::function<void()> fonts_changed, PlaybackQueue& queue, ui::Color accent_color,
        std::function<void(int)> accent_changed
    );
    void set_authenticated(bool authenticated);
    void set_volume(int volume);
    void refresh_playback();

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;

private:
    void save_volume();
    void save_fonts();
    void save_scale();
    bool save_accent_color(int color);
    void save_repeat_mode();

    MusiqText* m_status;
    MusiqText* m_volume_text;
    SettingsDropdown* m_repeat_mode;
    ui::Container* m_account;
    double m_volume = 80;
    double m_interface_scale = 1.0;
    std::function<void(int)> m_volume_changed;
    std::function<void()> m_fonts_changed;
    std::string m_main_font;
    std::string m_fallback_font;
    PlaybackQueue& m_queue;
};
