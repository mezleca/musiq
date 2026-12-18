#include "context-menu.hpp"
#include "button.hpp"

#include <arbor/surface.hpp>

#include <utility>

using namespace ui;

static void style_context_menu(ContextMenuWidget& menu, const Theme& theme) {
    const auto background = theme.background_secondary_color.rgba();
    menu.style()
        .background_color(rgba(background.x, background.y, background.z, 0.8f))
        .border_color(interpolate_color(theme.border_color, theme.text_color, 0.25f))
        .blur(8);

    for (const auto& child : menu.children()) {
        if (auto* submenu = dynamic_cast<ContextMenuWidget*>(child.get())) {
            style_context_menu(*submenu, theme);
        }
    }
}

bool MediaContextMenu::open_at(ContextMenuItems items, ImVec2 position, bool above) {
    if (items.empty()) {
        return false;
    }

    set_items(std::move(items));
    set_text_only_hover(true);
    style_context_menu(*this, surface().theme());

    m_position = position;
    m_above = above;
    ContextMenuWidget::open_at(position);
    return true;
}

void MediaContextMenu::on_measure() {
    Container::on_measure();
    if (!is_open()) return;

    const auto area = viewport_work_area();
    if (!area.valid()) return;

    const auto size = layout().intrinsic_size();
    auto position = m_position;
    if (m_above) position.y -= size.y;
    position = clamp_position(area, size, position);
    const auto scale = dpi_scale();
    auto config = layout().config();
    config.placement.offset = {(position.x - area.min.x) / scale, (position.y - area.min.y) / scale};
    set_layout(config);
}

void add_menu_action(ContextMenuItems& items, std::string label, std::function<void()> run) {
    items.push_back(ContextMenuItem::action(std::move(label), [run = std::move(run)](ContextMenuWidget&) { run(); }));
}

class MenuTrigger final : public MusiqIconButtonWidget {
public:
    MenuTrigger(Widget& owner, OpenMenu open, ImVec2 anchor)
        : MusiqIconButtonWidget("icons/dots-vertical.svg", 24.0f, 16.0f), m_owner(owner), m_open(std::move(open)) {
        set_layout({
            .size = {px(24), px(22)},
            .placement = {.anchor = anchor, .origin = anchor, .offset = {}},
            .in_flow = false,
        });
    }

    void draw() override {
        if (enabled() && (m_owner.subtree_input_state().hovered || input_state().focused)) {
            MusiqIconButtonWidget::draw();
        }
    }

    bool open_at(ImVec2 position) {
        return m_open(position);
    }

protected:
    void apply_theme_defaults(const Theme& theme) override {
        MusiqIconButtonWidget::apply_theme_defaults(theme);
        style().background_color(theme.transparent);
        set_highlight_color(std::nullopt);
    }

    void click_event(UiEvent& event) override {
        open_at(layout().visual_rect().max);
        event.stop_propagation();
    }

private:
    Widget& m_owner;
    OpenMenu m_open;
};

void attach_context_menu(Widget& owner, OpenMenu open, Container* button_parent, ImVec2 anchor) {
    if (button_parent) {
        auto& trigger = button_parent->add<MenuTrigger>(owner, std::move(open), anchor);
        open = [&trigger](ImVec2 position) { return trigger.open_at(position); };
    }

    owner.on_event(EventType::ContextClick, [open = std::move(open)](UiEvent& event) {
        if (open(event.position)) event.stop_propagation();
    });
}
