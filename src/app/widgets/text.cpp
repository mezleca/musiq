#include "text.hpp"

#include <arbor/surface.hpp>
#include <utility>

using namespace ui;

MusiqText::MusiqText(std::string text, FontWeight weight, float size)
    : TextWidget(std::move(text)), m_weight(weight), m_size(size) {}

void MusiqText::set_accented(bool accented) {
    if (m_accented == accented) {
        return;
    }

    m_accented = accented;
    apply_theme_defaults(surface().theme());
}

void MusiqText::apply_theme_defaults(const Theme& theme) {
    TextWidget::apply_theme_defaults(theme);
    configure_all_styles([this](Style& style) { style.font_weight(m_weight).font_size(m_size + 1.0f); });

    if (m_accented) {
        configure_all_styles([&theme](Style& style) { style.color(theme.accent_color); });
    }
}

MusiqSecondaryText::MusiqSecondaryText(std::string text) : TextWidget(std::move(text)) {
    set_size({grow(), fit()});
    set_overflow(TextOverflow::Ellipsis);
}

void MusiqSecondaryText::apply_theme_defaults(const Theme& theme) {
    configure_all_styles([&theme](Style& style) { style.color(theme.text_secondary_color).font_size(15.0f); });
}

musiqLinkText::musiqLinkText(std::string text) : MusiqText(std::move(text)) {
    set_input_mode(InputMode::Target);
    configure_all_styles([](Style& style) { style.cursor(ImGuiMouseCursor_Hand); });
}
