#include "settings.hpp"
#include "app/theme.hpp"
#include "app/widgets/text.hpp"
#include "app/widgets/button.hpp"
#include "app/widgets/slider.hpp"
#include "database/settings.hpp"
#include "utils/log.hpp"
#include "utils/path.hpp"

#include <arbor/surface.hpp>
#include <arbor/widgets/color-picker.hpp>
#include <arbor/widgets/dropdown.hpp>
#include <arbor/widgets/file-dialog.hpp>

#include <algorithm>
#include <exception>
#include <filesystem>
#include <system_error>
#include <utility>
#include <cmath>
#include <format>

using namespace ui;

class SettingsSectionWidget final : public Container {
public:
    explicit SettingsSectionWidget(std::string id) : Container(std::move(id), StackDirection::Vertical) {
        set_type_name("SettingsSectionWidget");
        set_size({grow(), fit()});
        set_spacing(12.0f);
    }

protected:
    void apply_theme_defaults(const Theme& theme) override {
        Container::apply_theme_defaults(theme);
        style().padding({12.0f});
        style().background_color(theme.background_secondary_color);
        style().border_radius(theme.controls.rounding);
        style().border_thickness(0.0f);
    }
};

class SettingsDropdown final : public Container {
public:
    SettingsDropdown(
        std::string value, std::vector<DropdownOption> options, std::string label,
        std::function<void(const std::string&)> on_select
    )
        : Container({}, StackDirection::Vertical), m_value(std::move(value)),
          m_dropdown(add<DropdownWidget>(m_value, std::move(options), std::move(label))), m_description(add<MusiqText>("")) {
        set_size({grow(), fit()});
        set_spacing(12.0f);
        m_dropdown.set_size({grow(), fit()});
        m_description.set_size({grow(), fit()});

        update_description();
        m_dropdown.on_select([this, on_select = std::move(on_select)] {
            update_description();
            on_select(m_value);
        });
    }

    bool set_value(std::string value) {
        if (m_value == value) return false;

        m_value = std::move(value);
        update_description();
        return true;
    }

private:
    void update_description() {
        const auto& options = m_dropdown.options();
        const auto selected = std::ranges::find(options, m_value, &DropdownOption::value);
        m_description.set_text(selected == options.end() ? "" : selected->description);
    }

    std::string m_value;
    DropdownWidget& m_dropdown;
    MusiqText& m_description;
};

SettingsPage::SettingsPage(
    FontRegistry& font_registry, std::function<void()> log_out, std::function<void(int)> volume_changed,
    std::function<void()> clear_cookies, std::function<void()> fonts_changed, PlaybackQueue& queue, Color accent_color,
    std::function<void(int)> accent_changed
)
    : OverlayBase("settings", StackDirection::Vertical), m_volume_changed(std::move(volume_changed)),
      m_fonts_changed(std::move(fonts_changed)), m_queue(queue) {
    set_type_name("SettingsPage");
    set_size({grow(), grow()});
    set_spacing(12.0f);
    set_scrollable(true);
    set_visible(false);

    auto& settings = MusiqSettings::instance();

    try {
        m_volume = settings.volume();
    } catch (const std::exception& error) {
        LOG_WARN("[settings] could not read volume: {}", error.what());
    }

    m_status = &add<MusiqText>("Changes are saved automatically.");

    auto& appearance = add<SettingsSectionWidget>("appearance");
    appearance.add<MusiqText>("Appearance", FontWeight::Bold, 22.0f);

    auto& accent =
        appearance.add<ColorPickerWidget>(std::move(accent_color), "Accent color", LabelPlacement::Inline, "accent-color");
    accent.set_content_alignment(Anchor::CenterLeft);
    accent.set_alpha_visible(false);
    accent.on_change([this, &accent, accent_changed = std::move(accent_changed), saved = settings.accent_color()]() mutable {
        const auto rgba = accent.color().rgba();
        if (rgba.w != 1.0f) {
            accent.set_color(rgb(rgba.x, rgba.y, rgba.z));
            return;
        }

        const auto red = static_cast<int>(std::lround(rgba.x * 255.0f));
        const auto green = static_cast<int>(std::lround(rgba.y * 255.0f));
        const auto blue = static_cast<int>(std::lround(rgba.z * 255.0f));
        const int color = (red << 16) | (green << 8) | blue;

        if (color != saved && save_accent_color(color)) {
            saved = color;
            accent_changed(color);
        }
    });

    m_interface_scale = settings.interface_scale();
    appearance.add<MusiqText>("Interface scale");
    auto& scale_row = appearance.add<Container>("interface-scale", StackDirection::Horizontal);
    scale_row.set_size({grow(), fit()});
    scale_row.set_spacing(12.0f);
    scale_row.set_content_alignment(Anchor::CenterLeft);

    auto& scale = scale_row.add<MusiqSliderWidget>(m_interface_scale);
    auto& scale_text = scale_row.add<MusiqText>(std::format("{:.2f}x", m_interface_scale));

    scale.set_range(0.75, 1.5);
    scale.set_commit_on_release(true);
    scale.on_change([this, &scale_text] {
        scale_text.set_text(std::format("{:.2f}x", m_interface_scale));
        save_scale();
    });

    m_main_font = settings.main_font();
    m_fallback_font = settings.fallback_font();
    std::vector<DropdownOption> main_options{{.label = "System Font", .value = {}, .description = {}}};
    std::vector<DropdownOption> fallback_options{{.label = "Automatic", .value = {}, .description = {}}};
    for (const auto& family : font_registry.families()) {
        main_options.push_back({.label = family.name, .value = family.id, .description = {}});
        if (family.coverage.supports(FontScript::Han) || family.coverage.supports(FontScript::Hiragana) ||
            family.coverage.supports(FontScript::Katakana) || family.coverage.supports(FontScript::Hangul)) {
            fallback_options.push_back({.label = family.name, .value = family.id, .description = {}});
        }
    }

    auto& main_font = appearance.add<DropdownWidget>(m_main_font, std::move(main_options), "Main font");
    auto& fallback_font = appearance.add<DropdownWidget>(m_fallback_font, std::move(fallback_options), "Fallback font");

    main_font.set_size({grow(), fit()});
    main_font.on_select([this] { save_fonts(); });

    fallback_font.set_size({grow(), fit()});
    fallback_font.on_select([this] { save_fonts(); });

    auto& audio = add<SettingsSectionWidget>("audio");
    audio.add<MusiqText>("Audio", FontWeight::Bold, 22.0f);

    audio.add<MusiqText>("Volume");
    auto& row = audio.add<Container>("volume", StackDirection::Horizontal);
    row.set_size({grow(), fit()});
    row.set_spacing(12.0f);
    row.set_content_alignment(Anchor::CenterLeft);

    auto& volume = row.add<MusiqSliderWidget>(m_volume);
    m_volume_text = &row.add<MusiqText>(std::format("{}%", static_cast<int>(m_volume)));

    volume.on_change([this] { save_volume(); });

    auto& playback = add<SettingsSectionWidget>("playback");
    playback.add<MusiqText>("Playback", FontWeight::Bold, 22.0f);
    m_queue.set_loop(settings.repeat_mode());
    m_repeat_mode = &playback.add<SettingsDropdown>(
        std::to_string(static_cast<int>(m_queue.loop())),
        std::vector<DropdownOption>{
            {.label = "Off",
             .value = std::to_string(static_cast<int>(LoopMode::None)),
             .description = "Tracks are not repeated and the queue does not loop back to the beginning."},
            {.label = "Once",
             .value = std::to_string(static_cast<int>(LoopMode::Once)),
             .description = "Repeat the selected track once, then turn repeat off and continue."},
            {.label = "Track",
             .value = std::to_string(static_cast<int>(LoopMode::Track)),
             .description = "Repeat the selected track continuously. Selecting another track repeats that track instead."},
            {.label = "Playlist",
             .value = std::to_string(static_cast<int>(LoopMode::Playlist)),
             .description = "Loop the queue. With shuffle enabled, follow the selected random selection method."}
        },
        "Repeat mode", [this](const std::string& value) {
            m_queue.set_loop(static_cast<LoopMode>(std::stoi(value)));
            save_repeat_mode();
        }
    );

    const auto random_method = settings.random_selection_method();
    m_queue.set_random_selection_method(random_method);

    playback.add<SettingsDropdown>(
        std::string(random_method == RandomSelectionMethod::NeverRepeat ? "never-repeat" : "true-random"),
        std::vector<DropdownOption>{
            {.label = "True random",
             .value = "true-random",
             .description = "Pick any track at random except the one currently playing."},
            {.label = "Never repeat",
             .value = "never-repeat",
             .description = "Shuffle unplayed tracks. Start a new round only with Playlist repeat."}
        },
        "Random selection method", [this](const std::string& value) {
            const auto method = value == "never-repeat" ? RandomSelectionMethod::NeverRepeat : RandomSelectionMethod::TrueRandom;
            m_queue.set_random_selection_method(method);

            try {
                MusiqSettings::instance().set_random_selection_method(method);
                m_status->set_text("Changes are saved automatically.");
            } catch (const std::exception& error) {
                LOG_ERROR("[settings] could not save random selection method: {}", error.what());
                m_status->set_text("Could not save changes. Try again.");
            }
        }
    );

    auto& downloads = add<SettingsSectionWidget>("downloads");
    downloads.add<MusiqText>("Downloads", FontWeight::Bold, 22.0f);

    auto& folder = downloads.add<FileDialogWidget>("Folder", LabelPlacement::Above, "downloads-path");
    folder.set_value(utils::path::to_utf8(settings.downloads_path()));

    folder.button().on_click([this, &folder] {
        FileDialogResult result;
        try {
            FileDialogOptions options;
            options.title = "Choose downloads folder";
            options.default_path = MusiqSettings::instance().downloads_path();

            std::error_code error;
            if (!std::filesystem::is_directory(options.default_path, error)) {
                options.default_path.clear();
            }

            result = surface().file_dialog().show(FileDialogOperation::SelectFolder, options);
        } catch (const std::exception& error) {
            LOG_ERROR("[settings] could not open downloads folder picker: {}", error.what());
            m_status->set_text("Could not select a downloads folder.");
            return;
        }

        if (result.status == FileDialogStatus::Cancelled) {
            return;
        }

        if (!result.accepted() || result.paths.empty()) {
            LOG_WARN("[settings] could not select downloads folder: {}", result.error);
            m_status->set_text("Could not select a downloads folder.");
            return;
        }

        try {
            const auto& selected = result.paths.front();
            MusiqSettings::instance().set_downloads_path(selected);
            folder.set_value(utils::path::to_utf8(selected));
            m_status->set_text("Changes are saved automatically.");
        } catch (const std::exception& error) {
            LOG_ERROR("[settings] could not save downloads path: {}", error.what());
            m_status->set_text("Could not save changes. Try again.");
        }
    });

    m_account = &add<SettingsSectionWidget>("account");
    m_account->add<MusiqText>("Account", FontWeight::Bold, 22.0f);

    auto& logout = m_account->add<MusiqButtonWidget>("Log out");
    logout.set_id("log-out");
    logout.on_click([this, log_out = std::move(log_out)] {
        try {
            log_out();
        } catch (const std::exception& error) {
            LOG_ERROR("[settings] could not log out: {}", error.what());
            m_status->set_text("Could not log out. Try again.");
        }
    });

    set_authenticated(false);

    auto& browser = add<SettingsSectionWidget>("browser");
    browser.add<MusiqText>("Webview", FontWeight::Bold, 22.0f);
    browser.add<MusiqButtonWidget>("Clear cookies").on_click([this, clear_cookies = std::move(clear_cookies)] {
        try {
            clear_cookies();
            m_status->set_text("Webview cookies cleared.");
        } catch (const std::exception& error) {
            LOG_ERROR("[settings] could not clear browser cookies: {}", error.what());
            m_status->set_text("Could not clear browser cookies. Try again.");
        }
    });
}

void SettingsPage::set_authenticated(bool authenticated) {
    m_account->set_visible(authenticated);
}

void SettingsPage::save_volume() {
    auto& settings = MusiqSettings::instance();

    try {
        const auto volume = static_cast<int>(std::lround(m_volume));
        settings.set_volume(volume);
        m_volume_changed(volume);
        m_volume_text->set_text(std::format("{}%", volume));
        m_status->set_text("Changes are saved automatically.");
    } catch (const std::exception& error) {
        LOG_ERROR("[settings] could not save volume: {}", error.what());
        m_status->set_text("Could not save changes. Try again.");
    }
}

void SettingsPage::refresh_playback() {
    if (m_repeat_mode->set_value(std::to_string(static_cast<int>(m_queue.loop())))) {
        save_repeat_mode();
    }
}

void SettingsPage::save_repeat_mode() {
    try {
        MusiqSettings::instance().set_repeat_mode(m_queue.loop());
        m_status->set_text("Changes are saved automatically.");
    } catch (const std::exception& error) {
        LOG_ERROR("[settings] could not save repeat mode: {}", error.what());
        m_status->set_text("Could not save changes. Try again.");
    }
}

void SettingsPage::set_volume(int volume) {
    m_volume = volume;
    save_volume();
}

void SettingsPage::save_fonts() {
    try {
        MusiqSettings::instance().set_fonts(m_main_font, m_fallback_font);
        m_fonts_changed();
        m_status->set_text("Changes are saved automatically.");
    } catch (const std::exception& error) {
        LOG_ERROR("[settings] could not save fonts: {}", error.what());
        m_status->set_text("Could not save changes. Try again.");
    }
}

void SettingsPage::save_scale() {
    try {
        const auto scale = static_cast<float>(m_interface_scale);
        MusiqSettings::instance().set_interface_scale(scale);
        surface().set_scale(scale);
        m_status->set_text("Changes are saved automatically.");
    } catch (const std::exception& error) {
        LOG_ERROR("[settings] could not save interface scale: {}", error.what());
        m_status->set_text("Could not save changes. Try again.");
    }
}

bool SettingsPage::save_accent_color(int color) {
    try {
        MusiqSettings::instance().set_accent_color(color);
        m_status->set_text("Changes are saved automatically.");
        return true;
    } catch (const std::exception& error) {
        LOG_ERROR("[settings] could not save accent color: {}", error.what());
        m_status->set_text("Could not save changes. Try again.");
        return false;
    }
}

void SettingsPage::apply_theme_defaults(const Theme& theme) {
    Container::apply_theme_defaults(theme);

    style().padding({12.0f, 16.0f});
    style().border_radius(0.0f);
}
