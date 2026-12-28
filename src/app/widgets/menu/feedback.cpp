#include "feedback.hpp"

#include <arbor/widgets/text.hpp>

using namespace ui;

class menuActionFeedbackWidget final : public Widget {
public:
    menuActionFeedbackWidget(Widget& row, std::string label, TextureHandle check, std::shared_ptr<itemActionStatus> status)
        : Widget({}, StackDirection::Horizontal, "MenuActionFeedback", InputMode::None), m_row(row), m_status(std::move(status)),
          m_listener([this](ItemActionState state) { update_feedback(state); }) {
        set_size({grow(), grow()});
        m_label = &add<TextWidget>(std::move(label));
        m_label->set_size({grow(), grow()});
        m_label->set_alignment(Anchor::CenterLeft);
        m_label->set_overflow(TextOverflow::Ellipsis);
        m_label->set_input_mode(InputMode::None);

        m_feedback = &add<ItemActionFeedback>(std::move(check));
    }

    ~menuActionFeedbackWidget() override {
        m_status->stop_observing(m_listener);
    }

    void observe() {
        m_status->observe(m_listener);
    }

private:
    void update_feedback(ItemActionState state) {
        const bool idle = state == ItemActionState::Idle;
        m_row.set_enabled(idle);
        m_label->set_opacity(idle ? 1.0f : 0.0f, {0.15f});
        m_feedback->set_state(state);

        if (state == ItemActionState::Succeeded) {
            animator().animate().delay(1.5f).end([status = m_status] { status->set_state(ItemActionState::Idle); });
        }
    }

    void on_update(float) override {
        m_label->style().color(m_row.computed_style().color().value);
    }

    Widget& m_row;
    std::shared_ptr<itemActionStatus> m_status;
    itemActionStatus::Listener m_listener;
    TextWidget* m_label = nullptr;
    ItemActionFeedback* m_feedback = nullptr;
};

static std::function<void()> run_when_idle(std::shared_ptr<itemActionStatus> status, std::function<void()> run) {
    return [status = std::move(status), run = std::move(run)] {
        if (status->state() == ItemActionState::Idle) run();
    };
}

menuFeedbackAction::menuFeedbackAction(
    std::string label, TextureHandle check, std::shared_ptr<itemActionStatus> status, std::function<void()> run
)
    : menuAction(label, run_when_idle(status, std::move(run))) {
    close_on_activate = false;
    build_content = [label = std::move(label), check = std::move(check), status = std::move(status)](Widget& row) {
        row.add<menuActionFeedbackWidget>(row, label, check, status).observe();
    };
}
