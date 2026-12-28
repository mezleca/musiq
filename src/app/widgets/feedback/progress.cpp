#include "progress.hpp"

#include <arbor/imgui/painter.hpp>
#include <arbor/style/theme.hpp>
#include <imgui.h>
#include <algorithm>

using namespace ui;

ItemActionProgress::ItemActionProgress() : StyledNode("item-action-progress", "ItemActionProgress") {
    set_input_mode(InputMode::None);
    set_opacity(0.0f, {});
    set_layout({
        .size = {grow(), px(2.0f)},
        .placement = {.anchor = Anchor::BottomLeft, .origin = Anchor::BottomLeft, .offset = {}},
        .in_flow = false,
    });
}

void ItemActionProgress::set_progress(float progress) {
    m_progress = std::clamp(progress, 0.0f, 1.0f);
}

void ItemActionProgress::apply_theme_defaults(const Theme& theme) {
    style().padding({}).border_thickness(0.0f).background_color(theme.transparent);
    m_track = theme.border_color;
    m_fill = theme.accent_color;
}

bool ItemActionProgress::paint() {
    const Painter paint = painter();
    const Rect outer = Rect::from_position_size(ImGui::GetCursorScreenPos(), layout().size());
    const Rect rect = paint.to_logical(content_rect(outer));
    if (!rect.valid()) {
        return true;
    }

    const float radius = rect.size().y * 0.5f;
    paint.rect_filled(rect, m_track, radius);
    if (m_progress <= 0.0f) {
        return true;
    }

    auto filled = rect;
    filled.max.x = rect.min.x + rect.size().x * m_progress;
    paint.rect_filled(filled, m_fill, radius);
    return true;
}
