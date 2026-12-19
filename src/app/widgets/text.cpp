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
    style().font_weight(m_weight).font_size(m_size + 1.0f);

    if (m_accented) {
        style().color(theme.accent_color);
    }
}

MusiqSecondaryText::MusiqSecondaryText(std::string text, float size) : TextWidget(std::move(text)), m_size(size) {
    set_size({grow(), fit()});
    set_overflow(TextOverflow::Ellipsis);
}

void MusiqSecondaryText::apply_theme_defaults(const Theme& theme) {
    style().color(theme.text_secondary_color).font_size(m_size);
}

musiqLinkText::musiqLinkText(std::string text, FontWeight weight) : MusiqText(std::move(text), weight) {
    set_input_mode(InputMode::Target);
    style().cursor(ImGuiMouseCursor_Hand);
}
