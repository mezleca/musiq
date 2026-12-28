#include "spinner.hpp"

#include <arbor/widgets/image.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>

using namespace ui;

constexpr float pi = std::numbers::pi_v<float>;

static void paint_spinner(const Painter& painter, Rect rect, const Color& source) {
    const float angle = static_cast<float>(std::fmod(ImGui::GetTime(), 0.75) / 0.75) * 2.0f * pi;
    const ImVec2 center = painter.to_screen({(rect.min.x + rect.max.x) * 0.5f, (rect.min.y + rect.max.y) * 0.5f});
    const float scale = dpi_scale();
    const auto size = rect.size();
    const float diameter = std::min({size.x, size.y, 24.0f * scale});
    if (diameter <= 0.0f) return;
    const float radius = diameter * (9.5f / 24.0f);
    const float stroke = diameter * (3.0f / 24.0f);

    auto color = source.rgba();
    color.w *= painter.alpha();

    const ImU32 packed = ImGui::ColorConvertFloat4ToU32(color);
    auto& draw_list = painter.draw_list();
    draw_list.PathArcTo(center, radius, angle, angle + 1.5f * pi, 32);
    draw_list.PathStroke(packed, 0, stroke);

    for (const float end : {angle, angle + 1.5f * pi}) {
        draw_list.AddCircleFilled({center.x + std::cos(end) * radius, center.y + std::sin(end) * radius}, stroke / 2.0f, packed);
    }
}

SpinnerWidget::SpinnerWidget() : Widget("spinner", "SpinnerWidget", InputMode::None) {
    set_size({px(24), px(24)});
}

void SpinnerWidget::paint_content(const PaintContext& context) {
    paint_spinner(context.painter, context.content_rect, context.style.color().value);
}

ItemActionFeedback::ItemActionFeedback(TextureHandle check, bool show_spinner)
    : Widget("item-action-feedback", StackDirection::Horizontal, "ItemActionFeedback", InputMode::None) {
    set_layout({
        .size = {grow(), grow()},
        .placement = {.anchor = Anchor::Center, .origin = Anchor::Center, .offset = {}},
        .in_flow = false,
    });
    set_content_alignment(Anchor::Center);
    set_opacity(0.0f, {0.0f});
    if (show_spinner) m_spinner = &add<SpinnerWidget>();
    if (check) {
        m_check = &add<ImageWidget>(std::move(check));
        m_check->set_input_mode(InputMode::None);
        m_check->set_visible(false);
    }
}

void ItemActionFeedback::set_pending(Widget& owner, bool pending) {
    const auto existing = std::ranges::find_if(owner.children(), [](const auto& child) {
        return !child->removal_pending() && dynamic_cast<ItemActionFeedback*>(child.get());
    });
    auto* feedback = existing == owner.children().end() ? nullptr : static_cast<ItemActionFeedback*>(existing->get());
    if (!feedback) {
        if (!pending) return;
        feedback = &owner.add<ItemActionFeedback>();
    }
    const auto state = pending ? ItemActionState::Pending : ItemActionState::Idle;
    if (feedback->m_state == state) return;

    owner.set_enabled(!pending);

    for (const auto& child : owner.children()) {
        if (child.get() == feedback) continue;
        if (auto* widget = dynamic_cast<StyledNode*>(child.get())) {
            widget->set_opacity(pending ? 0.0f : 1.0f, {0.15f});
        }
    }

    feedback->set_state(state);
}

void ItemActionFeedback::set_state(ItemActionState state, float duration) {
    m_state = state;
    if (state != ItemActionState::Idle) {
        if (m_spinner) m_spinner->set_visible(state == ItemActionState::Pending);
        if (m_check) {
            const bool succeeded = state == ItemActionState::Succeeded;
            m_check->set_visible(succeeded);
            if (succeeded && duration > 0.0f) {
                m_check->set_opacity(0.0f, {0.0f});
                m_check->fade_in({duration});
            }
        }
    }
    set_opacity(state == ItemActionState::Idle ? 0.0f : 1.0f, {duration});
}

void ItemActionFeedback::apply_theme_defaults(const Theme& theme) {
    Widget::apply_theme_defaults(theme);
    const auto size = px(theme.controls.font_size);
    if (m_spinner) m_spinner->set_size({size, size});
    if (m_check) m_check->set_size({size, size});
}

void itemActionStatus::set_state(ItemActionState state) {
    if (m_state == state) return;
    m_state = state;
    if (m_listener) (*m_listener)(state);
}

void itemActionStatus::set_progress(float progress) {
    m_progress = std::clamp(progress, 0.0f, 1.0f);
}

void itemActionStatus::observe(Listener& listener) {
    m_listener = &listener;
}

void itemActionStatus::stop_observing(const Listener& listener) {
    if (m_listener == &listener) m_listener = nullptr;
}
