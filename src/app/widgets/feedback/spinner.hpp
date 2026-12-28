#pragma once

#include <arbor/widgets/widget.hpp>
#include <arbor/imgui/painter.hpp>
#include <arbor/resources/texture-registry.hpp>

#include <functional>

namespace ui {
    class ImageWidget;
}

enum class ItemActionState {
    Idle,
    Pending,
    Succeeded,
    Failed
};

class itemActionStatus {
public:
    using Listener = std::function<void(ItemActionState)>;

    explicit itemActionStatus(ItemActionState state = ItemActionState::Idle) : m_state(state) {}

    itemActionStatus(const itemActionStatus&) = delete;
    itemActionStatus& operator=(const itemActionStatus&) = delete;

    ItemActionState state() const {
        return m_state;
    }

    float progress() const {
        return m_progress;
    }

    void set_state(ItemActionState state);
    void set_progress(float progress);
    void observe(Listener& listener);
    void stop_observing(const Listener& listener);

private:
    ItemActionState m_state;
    float m_progress = 0.0f;
    Listener* m_listener = nullptr;
};

class SpinnerWidget final : public ui::Widget {
public:
    SpinnerWidget();

protected:
    void paint_content(const ui::PaintContext& context) override;
};

class ItemActionFeedback final : public ui::Widget {
public:
    explicit ItemActionFeedback(ui::TextureHandle check = {}, bool show_spinner = true);
    static void set_pending(ui::Widget& owner, bool pending);
    void set_state(ItemActionState state, float duration = 0.15f);

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;

private:
    SpinnerWidget* m_spinner = nullptr;
    ui::ImageWidget* m_check = nullptr;
    ItemActionState m_state = ItemActionState::Idle;
};
