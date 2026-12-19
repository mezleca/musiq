#pragma once

#include <arbor/widgets/text.hpp>

class MusiqText : public ui::TextWidget {
public:
    explicit MusiqText(std::string text, ui::FontWeight weight = ui::FontWeight::Regular, float size = 16.0f);
    void set_accented(bool accented);

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;

private:
    ui::FontWeight m_weight;
    float m_size;
    bool m_accented = false;
};

class MusiqSecondaryText final : public ui::TextWidget {
public:
    explicit MusiqSecondaryText(std::string text, float size = 15.0f);

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;

private:
    float m_size;
};

class musiqLinkText : public MusiqText {
public:
    explicit musiqLinkText(std::string text, ui::FontWeight weight = ui::FontWeight::Regular);
};
