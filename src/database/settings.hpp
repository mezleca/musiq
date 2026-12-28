#pragma once

#include <filesystem>
#include <string>
#include "playback/queue.hpp"

class MusiqSettings {
public:
    static constexpr int DefaultAccentColor = 0xFF0033;

    static MusiqSettings& instance();

    MusiqSettings(const MusiqSettings&) = delete;
    MusiqSettings& operator=(const MusiqSettings&) = delete;
    MusiqSettings(MusiqSettings&&) = delete;
    MusiqSettings& operator=(MusiqSettings&&) = delete;

    int volume() const;
    void set_volume(int volume);
    LoopMode repeat_mode() const;
    void set_repeat_mode(LoopMode mode);
    RandomSelectionMethod random_selection_method() const;
    void set_random_selection_method(RandomSelectionMethod method);
    float interface_scale() const;
    void set_interface_scale(float scale);

    // stores an opaque color as 0xRRGGBB
    int accent_color() const;
    void set_accent_color(int color);

    std::string main_font() const;
    std::string fallback_font() const;
    void set_fonts(const std::string& main, const std::string& fallback);

    std::filesystem::path downloads_path() const;
    void set_downloads_path(const std::filesystem::path& path);

private:
    MusiqSettings();
};
