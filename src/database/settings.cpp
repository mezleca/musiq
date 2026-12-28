#include "settings.hpp"
#include "utils/system.hpp"
#include "utils/path.hpp"
#include "utils/log.hpp"

#include <sqlite_orm/sqlite_orm.h>
#include <algorithm>
#include <stdexcept>

using namespace sqlite_orm;

static constexpr int SettingsVersion = 2;
enum class SettingsStatus {
    Ready,
    SyncSchema,
    InvalidSchema,
    UnsupportedVersion
};

struct SettingsData {
    int id = 1;
    int volume = 80;
    int repeat_mode = static_cast<int>(LoopMode::None);
    int random_selection_method = static_cast<int>(RandomSelectionMethod::TrueRandom);
    float interface_scale = 1.0f;
    int accent_color = MusiqSettings::DefaultAccentColor;
    std::string main_font;
    std::string fallback_font;
    std::string downloads_path;
};

static auto make_settings_table() {
    return make_table(
        "settings", make_column("id", &SettingsData::id, primary_key()), make_column("volume", &SettingsData::volume),
        make_column("repeat_mode", &SettingsData::repeat_mode, default_value(0)),
        make_column("random_selection_method", &SettingsData::random_selection_method, default_value(0)),
        make_column("main_font", &SettingsData::main_font, default_value("")),
        make_column("fallback_font", &SettingsData::fallback_font, default_value("")),
        make_column("interface_scale", &SettingsData::interface_scale, default_value(1.0f)),
        make_column("accent_color", &SettingsData::accent_color, default_value(MusiqSettings::DefaultAccentColor)),
        make_column("downloads_path", &SettingsData::downloads_path, default_value(""))
    );
}

using SettingsStorage = decltype(make_storage("", make_settings_table()));

static SettingsStatus setup_settings(SettingsStorage& storage, int version) {
    if (version < 0 || version > SettingsVersion) {
        return SettingsStatus::UnsupportedVersion;
    }

    const auto schema = storage.sync_schema_simulate().at("settings");
    if (schema == sync_schema_result::already_in_sync) {
        return SettingsStatus::Ready;
    }

    if (version == 0 && schema == sync_schema_result::new_table_created) {
        return SettingsStatus::SyncSchema;
    }

    // add the downloads column without replacing rows from older versions
    if (version < SettingsVersion && schema == sync_schema_result::new_columns_added) {
        return SettingsStatus::SyncSchema;
    }

    return SettingsStatus::InvalidSchema;
}

static void initialize_settings(SettingsStorage& storage) {
    auto transaction = storage.immediate_transaction_guard();
    const int version = storage.pragma.user_version();

    switch (setup_settings(storage, version)) {
        case SettingsStatus::UnsupportedVersion:
            throw std::runtime_error("unsupported settings database version: " + std::to_string(version));
        case SettingsStatus::InvalidSchema:
            // rename the incompatible table so its settings remain recoverable after the reset
            if (storage.table_exists("settings")) {
                std::string backup = "settings_backup";
                for (int suffix = 1; storage.table_exists(backup); ++suffix) {
                    backup = "settings_backup_" + std::to_string(suffix);
                }
                storage.rename_table("settings", backup);
                LOG_WARN("[settings] incompatible schema saved as {}, creating default settings", backup);
            }
            [[fallthrough]]; // tell the compiler we're not breaking on purpose
        case SettingsStatus::SyncSchema:
            storage.sync_schema();
            break;
        case SettingsStatus::Ready:
            break;
    }

    if (!storage.get_pointer<SettingsData>(1)) {
        storage.replace(SettingsData{});
    }

    if (version != SettingsVersion) {
        storage.pragma.user_version(SettingsVersion);
    }

    transaction.commit();
}

static SettingsStorage& settings_storage() {
    static auto storage = [] {
        auto database = make_storage((utils::get_app_dir() / "settings.sqlite").string(), make_settings_table());
        initialize_settings(database);
        return database;
    }();
    return storage;
}

MusiqSettings& MusiqSettings::instance() {
    static MusiqSettings settings;
    return settings;
}

MusiqSettings::MusiqSettings() {
    settings_storage();
    LOG_INFO("[settings] database ready");
}

int MusiqSettings::volume() const {
    return settings_storage().get<SettingsData>(1).volume;
}

void MusiqSettings::set_volume(int volume) {
    settings_storage().update_all(set(c(&SettingsData::volume) = std::clamp(volume, 0, 100)), where(c(&SettingsData::id) == 1));
}

LoopMode MusiqSettings::repeat_mode() const {
    const auto mode = settings_storage().get<SettingsData>(1).repeat_mode;
    return static_cast<LoopMode>(mode);
}

void MusiqSettings::set_repeat_mode(LoopMode mode) {
    settings_storage().update_all(set(c(&SettingsData::repeat_mode) = static_cast<int>(mode)), where(c(&SettingsData::id) == 1));
}

RandomSelectionMethod MusiqSettings::random_selection_method() const {
    const auto method = settings_storage().get<SettingsData>(1).random_selection_method;
    return method == static_cast<int>(RandomSelectionMethod::NeverRepeat) ? RandomSelectionMethod::NeverRepeat
                                                                          : RandomSelectionMethod::TrueRandom;
}

void MusiqSettings::set_random_selection_method(RandomSelectionMethod method) {
    settings_storage().update_all(
        set(c(&SettingsData::random_selection_method) = static_cast<int>(method)), where(c(&SettingsData::id) == 1)
    );
}

float MusiqSettings::interface_scale() const {
    return settings_storage().get<SettingsData>(1).interface_scale;
}

void MusiqSettings::set_interface_scale(float scale) {
    settings_storage().update_all(
        set(c(&SettingsData::interface_scale) = std::clamp(scale, 0.75f, 1.5f)), where(c(&SettingsData::id) == 1)
    );
}

int MusiqSettings::accent_color() const {
    return settings_storage().get<SettingsData>(1).accent_color;
}

void MusiqSettings::set_accent_color(int color) {
    settings_storage().update_all(set(c(&SettingsData::accent_color) = color), where(c(&SettingsData::id) == 1));
}

std::string MusiqSettings::main_font() const {
    return settings_storage().get<SettingsData>(1).main_font;
}

std::string MusiqSettings::fallback_font() const {
    return settings_storage().get<SettingsData>(1).fallback_font;
}

void MusiqSettings::set_fonts(const std::string& main, const std::string& fallback) {
    settings_storage().update_all(
        set(c(&SettingsData::main_font) = main, c(&SettingsData::fallback_font) = fallback), where(c(&SettingsData::id) == 1)
    );
}

std::filesystem::path MusiqSettings::downloads_path() const {
    const auto saved = settings_storage().get<SettingsData>(1).downloads_path;
    if (!saved.empty()) return utils::path::from_utf8(saved);

    return utils::get_downloads_dir();
}

void MusiqSettings::set_downloads_path(const std::filesystem::path& path) {
    // persist paths as UTF-8 text so non-ASCII directories survive on every platform
    const auto value = utils::path::to_utf8(path);
    settings_storage().update_all(set(c(&SettingsData::downloads_path) = value), where(c(&SettingsData::id) == 1));
}
