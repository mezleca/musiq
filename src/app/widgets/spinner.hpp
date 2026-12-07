#pragma once

#include <arbor/widgets/widget.hpp>
#include <arbor/imgui/painter.hpp>
#include <arbor/resources/texture-registry.hpp>

namespace ui {
    class ImageWidget;
}

enum class ItemActionState {
    Idle,
    Pending,
    Succeeded
};

void paint_spinner(const ui::Painter& painter, ui::Rect rect, const ui::Color& color);

class SpinnerWidget final : public ui::Widget {
public:
    SpinnerWidget();

protected:
    void paint_content(const ui::PaintContext& context) override;
};

class ItemActionFeedback final : public ui::Widget {
public:
    explicit ItemActionFeedback(ui::TextureHandle check = {});
    static void set_pending(ui::Widget& owner, bool pending);
    void set_state(ItemActionState state, float duration = 0.15f);

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;

private:
    SpinnerWidget* m_spinner;
    ui::ImageWidget* m_check = nullptr;
    ItemActionState m_state = ItemActionState::Idle;
};
