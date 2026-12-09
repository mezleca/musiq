#include "settings.hpp"
#include "storage.hpp"
#include "../utils/system.hpp"
#include "../utils/log.hpp"

#include <sqlite_orm/sqlite_orm.h>
#include <algorithm>
#include <memory>

using namespace sqlite_orm;

struct SettingsData {
    int id = 1;
    int volume = 80;
    int repeat_mode = static_cast<int>(LoopMode::None);
    int random_selection_method = static_cast<int>(RandomSelectionMethod::TrueRandom);
    float interface_scale = 1.0f;
    int accent_color = MusiqSettings::DefaultAccentColor;
    std::string main_font;
    std::string fallback_font;
};

static auto make_musiq_storage(const std::string& path) {
    return make_storage(
        path, make_table(
                  "settings", make_column("id", &SettingsData::id, primary_key()), make_column("volume", &SettingsData::volume),
                  make_column("repeat_mode", &SettingsData::repeat_mode, default_value(0)),
                  make_column("random_selection_method", &SettingsData::random_selection_method, default_value(0)),
                  make_column("main_font", &SettingsData::main_font, default_value("")),
                  make_column("fallback_font", &SettingsData::fallback_font, default_value("")),
                  make_column("interface_scale", &SettingsData::interface_scale, default_value(1.0f)),
                  make_column("accent_color", &SettingsData::accent_color, default_value(MusiqSettings::DefaultAccentColor))
              )
    );
}

using SettingsStorage = decltype(make_musiq_storage(""));

static std::unique_ptr<SettingsStorage> settings_storage;

MusiqSettings& MusiqSettings::instance() {
    static MusiqSettings settings;
    return settings;
}

MusiqSettings::MusiqSettings() {
    settings_storage = open_storage((utils::get_app_dir() / "settings.sqlite").string(), "settings", make_musiq_storage);
    if (!settings_storage->get_pointer<SettingsData>(1)) {
        settings_storage->replace(SettingsData{});
    }

    LOG_INFO("[settings] database ready");
}

int MusiqSettings::volume() const {
    return settings_storage->get<SettingsData>(1).volume;
}

void MusiqSettings::set_volume(int volume) {
    settings_storage->update_all(set(c(&SettingsData::volume) = std::clamp(volume, 0, 100)), where(c(&SettingsData::id) == 1));
}

LoopMode MusiqSettings::repeat_mode() const {
    const auto mode = settings_storage->get<SettingsData>(1).repeat_mode;
    return static_cast<LoopMode>(mode);
}

void MusiqSettings::set_repeat_mode(LoopMode mode) {
    settings_storage->update_all(set(c(&SettingsData::repeat_mode) = static_cast<int>(mode)), where(c(&SettingsData::id) == 1));
}

RandomSelectionMethod MusiqSettings::random_selection_method() const {
    const auto method = settings_storage->get<SettingsData>(1).random_selection_method;
    return method == static_cast<int>(RandomSelectionMethod::NeverRepeat) ? RandomSelectionMethod::NeverRepeat
                                                                          : RandomSelectionMethod::TrueRandom;
}

void MusiqSettings::set_random_selection_method(RandomSelectionMethod method) {
    settings_storage->update_all(
        set(c(&SettingsData::random_selection_method) = static_cast<int>(method)), where(c(&SettingsData::id) == 1)
    );
}

float MusiqSettings::interface_scale() const {
    return settings_storage->get<SettingsData>(1).interface_scale;
}

void MusiqSettings::set_interface_scale(float scale) {
    settings_storage->update_all(
        set(c(&SettingsData::interface_scale) = std::clamp(scale, 0.75f, 1.5f)), where(c(&SettingsData::id) == 1)
    );
}

int MusiqSettings::accent_color() const {
    return settings_storage->get<SettingsData>(1).accent_color;
}

void MusiqSettings::set_accent_color(int color) {
    settings_storage->update_all(set(c(&SettingsData::accent_color) = color), where(c(&SettingsData::id) == 1));
}

std::string MusiqSettings::main_font() const {
    return settings_storage->get<SettingsData>(1).main_font;
}

std::string MusiqSettings::fallback_font() const {
    return settings_storage->get<SettingsData>(1).fallback_font;
}

void MusiqSettings::set_fonts(const std::string& main, const std::string& fallback) {
    settings_storage->update_all(
        set(c(&SettingsData::main_font) = main, c(&SettingsData::fallback_font) = fallback), where(c(&SettingsData::id) == 1)
    );
}
