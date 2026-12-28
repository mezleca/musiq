#include "feedback.hpp"
#include "app/widgets/feedback/progress.hpp"

#include <arbor/widgets/text.hpp>

using namespace ui;

static constexpr float InactiveLabelOpacity = 0.35f;
static constexpr float ProgressGutter = 8.0f;

class menuActionFeedbackWidget final : public Widget {
public:
    menuActionFeedbackWidget(
        Widget& row, std::string label, TextureHandle check, std::shared_ptr<itemActionStatus> status, bool show_progress
    )
        : Widget({}, StackDirection::Horizontal, "MenuActionFeedback", InputMode::None), m_row(row), m_status(std::move(status)),
          m_text(std::move(label)), m_show_progress(show_progress),
          m_listener([this](ItemActionState state) { update_feedback(state, 0.15f); }) {
        set_size({grow(), grow()});
        m_label = &add<TextWidget>(m_text);
        m_label->set_size({grow(), grow()});
        m_label->set_alignment(Anchor::CenterLeft);
        m_label->set_overflow(TextOverflow::Ellipsis);
        m_label->set_input_mode(InputMode::None);

        m_feedback = &add<ItemActionFeedback>(std::move(check), !show_progress);
        if (show_progress) m_progress = &add<ItemActionProgress>();
    }

    ~menuActionFeedbackWidget() override {
        m_status->stop_observing(m_listener);
    }

    void observe() {
        // restore the existing state before animating later changes
        update_feedback(m_status->state(), 0.0f);
        m_status->observe(m_listener);
    }

protected:
    void apply_theme_defaults(const Theme& theme) override {
        Widget::apply_theme_defaults(theme);
        if (!m_show_progress) return;

        const LayoutSize row_size = m_row.layout().size_spec();
        LayoutAxis height = fit();
        if (row_size.height.mode == LayoutSizeMode::Fixed) {
            height.minimum = px(row_size.height.value);
        }
        m_row.set_size({row_size.width, height});
    }

private:
    void update_feedback(ItemActionState state, float duration) {
        const bool failed = state == ItemActionState::Failed;
        const bool actionable = state == ItemActionState::Idle || failed;
        const bool pending = state == ItemActionState::Pending;
        m_row.set_enabled(actionable);
        m_label->set_text(failed ? m_text + " failed. Retry?" : m_text);
        m_label->set_opacity(actionable ? 1.0f : InactiveLabelOpacity, {duration});
        m_feedback->set_state(actionable ? ItemActionState::Idle : state, duration);
        if (m_progress) {
            m_label->style().padding(BoxInsets{0.0f, 0.0f, 0.0f, pending ? ProgressGutter : 0.0f});
            m_progress->set_opacity(pending ? 1.0f : 0.0f, {duration});
        }

        if (state == ItemActionState::Succeeded) {
            animator().animate().delay(1.5f).end([status = m_status] { status->set_state(ItemActionState::Idle); });
        }
    }

    void on_update(float) override {
        m_label->style().color(m_row.computed_style().color().value);
        if (m_progress) m_progress->set_progress(m_status->progress());
    }

    Widget& m_row;
    std::shared_ptr<itemActionStatus> m_status;
    std::string m_text;
    bool m_show_progress = false;
    itemActionStatus::Listener m_listener;
    TextWidget* m_label = nullptr;
    ItemActionFeedback* m_feedback = nullptr;
    ItemActionProgress* m_progress = nullptr;
};

static std::function<void()> run_when_available(std::shared_ptr<itemActionStatus> status, std::function<void()> run) {
    return [status = std::move(status), run = std::move(run)] {
        if (status->state() == ItemActionState::Idle || status->state() == ItemActionState::Failed) run();
    };
}

static std::function<void(Widget&)>
feedback_content(std::string label, TextureHandle check, std::shared_ptr<itemActionStatus> status, bool show_progress) {
    return [label = std::move(label), check = std::move(check), status = std::move(status), show_progress](Widget& row) {
        row.add<menuActionFeedbackWidget>(row, label, check, status, show_progress).observe();
    };
}

menuFeedbackAction::menuFeedbackAction(
    std::string label, TextureHandle check, std::shared_ptr<itemActionStatus> status, std::function<void()> run
)
    : menuAction(label, run_when_available(status, std::move(run))) {
    close_on_activate = false;
    build_content = feedback_content(std::move(label), std::move(check), std::move(status), false);
}

menuProgressAction::menuProgressAction(
    std::string label, TextureHandle check, std::shared_ptr<itemActionStatus> status, std::function<void()> run
)
    : menuAction(label, run_when_available(status, std::move(run))) {
    close_on_activate = false;
    build_content = feedback_content(std::move(label), std::move(check), std::move(status), true);
}
