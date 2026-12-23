#pragma once

#include <arbor/widgets/button.hpp>

namespace ui {
    class ImageWidget;
}

class MusiqButtonWidget : public ui::ButtonWidget {
public:
    explicit MusiqButtonWidget(std::string text, ui::LayoutSize size = {ui::fit(), ui::fit()});

protected:
    static ui::ButtonStyle button_style(const ui::Theme& theme, std::optional<ui::Color> highlight);
    void apply_theme_defaults(const ui::Theme& theme) override;
};

class MusiqDangerButtonWidget final : public MusiqButtonWidget {
public:
    using MusiqButtonWidget::MusiqButtonWidget;

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;
};

class MusiqIconButtonWidget : public MusiqButtonWidget {
public:
    explicit MusiqIconButtonWidget(std::string icon_path, float size = 32.0f, float icon_size = 24.0f);

    void set_icon(std::string path);
    void set_selected(bool value);

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;
    ui::ImageWidget& icon();
    bool selected() const;

private:
    void load_icon();

    std::string m_path;
    ui::ImageWidget* m_icon;
    bool m_selected = false;
};

class MusiqAccentIconButtonWidget : public MusiqIconButtonWidget {
public:
    using MusiqIconButtonWidget::MusiqIconButtonWidget;

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;
    void input_state_changed() override;
    void disabled_changed() override;

private:
    void update_icon_color(const ui::Theme& theme);
};
