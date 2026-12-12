#include "search-bar.hpp"
#include "button.hpp"
#include "../theme.hpp"
#include "../../utils/path.hpp"
#include "../../utils/text.hpp"
#include "../../youtube/schema/catalog.hpp"

#include <arbor/input/router.hpp>
#include <arbor/layout/layer-container.hpp>
#include <arbor/resources/texture-registry.hpp>
#include <arbor/runtime.hpp>
#include <arbor/surface.hpp>
#include <arbor/widgets/text-input.hpp>
#include <arbor/widgets/image.hpp>
#include <algorithm>
#include <utility>

using namespace ui;

class SearchInputWidget final : public TextInputWidget {
public:
    SearchInputWidget() : TextInputWidget({}, {}, LabelPlacement::Inline, "search-query") {
        set_size({grow(), px(48)});
        set_hint("Search songs, albums, artists");
        set_flags(ImGuiInputTextFlags_EscapeClearsAll);
    }

protected:
    void update_frame_appearance(const Theme& theme) override {
        const auto state = input_state();
        if (enabled() && (state.active || state.focused)) {
            frame().animate().to(StyleAnimationProperty::BorderColor, theme.accent_color);
        } else {
            frame().animate().release(StyleAnimationProperty::BorderColor);
        }
    }

    void apply_theme_defaults(const Theme& theme) override {
        TextInputWidget::apply_theme_defaults(theme);
        style().font_size(17.0f);

        frame().set_size({grow(), grow()});
        frame().set_spacing(12.0f);
        MusiqTheme::style_navigation_control(frame().style(), theme);

        set_icon(surface().runtime().textures().acquire("search-icon", utils::path::from_resources("icons/search.svg")));
    }
};

class SearchSuggestionsOverlay final : public LayerContainer {
public:
    SearchSuggestionsOverlay() : LayerContainer("search-suggestions", LayerMode::Window) {
        set_type_name("SearchSuggestionsOverlay");
        set_layout(
            {.size = {grow(), fit()},
             .placement = {.anchor = Anchor::BottomLeft, .origin = Anchor::TopLeft, .offset = {0.0f, 4.0f}},
             .in_flow = false}
        );
        set_spacing(2.0f);
        set_visible(false);
    }

protected:
    bool paint() override {
        if (!LayerContainer::paint()) return false;

        // the page is drawn later, so give the suggestions their own pointer scope above it
        surface().input_router().register_blocker(*this, layout().layout_rect());
        return true;
    }

    ImGuiWindowFlags window_flags() const override {
        // suggestions can refresh while typing, so their window must leave focus in the input
        return LayerContainer::window_flags() | ImGuiWindowFlags_NoFocusOnAppearing;
    }

    void apply_theme_defaults(const Theme& theme) override {
        LayerContainer::apply_theme_defaults(theme);
        style().padding({8.0f});
        style().background_color(theme.background_secondary_color);
        style().border_radius(theme.controls.rounding);
        style().border_thickness(1.0f);
        style().border_color(theme.border_color);
    }
};

class SuggestionButtonWidget final : public MusiqButtonWidget {
public:
    explicit SuggestionButtonWidget(std::string text) : MusiqButtonWidget(std::move(text), {grow(), px(40)}) {
        set_text_alignment({0.0f, 0.5f});
        set_text_overflow(TextOverflow::Ellipsis);
    }

    void set_selected(bool selected) {
        m_selected = selected;
        if (const auto* current_theme = theme()) {
            const auto& background = selected ? current_theme->header_background_color : current_theme->transparent;
            style().background_color(background);
        }
    }

protected:
    void mouse_press_event(UiEvent& event) override {
        // keep the native text input focused until the suggestion's release click submits the query
        event.block_native_input();
    }

    void apply_theme_defaults(const Theme& theme) override {
        MusiqButtonWidget::apply_theme_defaults(theme);
        const auto& background = m_selected ? theme.header_background_color : theme.transparent;
        style().font_size(17.0f);
        style().padding({8.0f, 12.0f, 8.0f, 12.0f});
        style().border_thickness(0.0f);
        style().border_radius(6.0f);
        style().background_color(background);
        set_highlight_color(theme.controls.hover_color);
    }

private:
    bool m_selected = false;
};

SearchBarWidget::SearchBarWidget(std::function<void(std::string)> submit, std::function<void(std::string)> edit)
    : Container("search-bar", StackDirection::Vertical), m_submit(std::move(submit)), m_edit(std::move(edit)) {
    set_type_name("SearchBarWidget");
    set_size({{px(0), px(800)}, fit()});
    set_content_alignment(Anchor::TopCenter);

    m_input = &add<SearchInputWidget>();

    auto& clear = m_input->trailing().add<MusiqIconButtonWidget>("icons/close.svg", 24.0f, 16.0f);
    clear.set_id("clear-search");
    clear.on_click([this] {
        replace_query({});
        m_input->focus();
    });

    m_input->trailing().set_visible(false);
    m_input->on_change([this] {
        hide_suggestions();
        m_input->trailing().set_visible(!m_input->value().empty());
        m_edit(m_input->value());
    });

    m_input->on_submit([this] { confirm_query(); });
    m_input->on_event(EventType::FocusLost, [this](UiEvent& event) {
        if (event.target == m_input) hide_suggestions();
    });
    m_input->on_event(EventType::KeyDown, [this](UiEvent& event) {
        if (!m_input->input_state().focused) return;

        if (event.key == ImGuiKey_UpArrow || event.key == ImGuiKey_DownArrow) {
            move_selection(event.key == ImGuiKey_UpArrow ? -1 : 1);
        } else if (event.key == ImGuiKey_Enter && m_selected) {
            replace_query(m_selected->text());
            confirm_query();
        } else {
            return;
        }

        event.block_native_input();
        event.stop_propagation();
    });

    m_suggestions = &m_input->add<SearchSuggestionsOverlay>();
}

void SearchBarWidget::focus() {
    m_input->focus();
}

void SearchBarWidget::hide_suggestions() {
    // keep rows alive until the next response so a suggestion's click callback can finish
    m_suggestions->set_visible(false);
    m_selected = nullptr;
}

void SearchBarWidget::set_suggestions(const MusicSuggestions& suggestions) {
    hide_suggestions();
    m_suggestions->clear();
    if (!visible() || !m_input->input_state().focused || m_input->value().empty()) return;

    for (std::size_t index = 0; index < std::min<std::size_t>(suggestions.queries.size(), 6); ++index) {
        const auto& query = suggestions.queries[index].query;
        auto& button = m_suggestions->add<SuggestionButtonWidget>(query);
        button.set_id("suggestion-" + std::to_string(index));
        button.on_click([this, query] {
            replace_query(query);
            confirm_query();
        });
    }

    m_suggestions->set_visible(!suggestions.queries.empty());
}

void SearchBarWidget::move_selection(int direction) {
    if (!m_suggestions->visible()) {
        return;
    }

    SuggestionButtonWidget* first = nullptr;
    SuggestionButtonWidget* last = nullptr;
    SuggestionButtonWidget* previous = nullptr;
    SuggestionButtonWidget* next = nullptr;

    for (const auto& child : m_suggestions->children()) {
        if (child->removal_pending()) {
            continue;
        }

        auto* button = static_cast<SuggestionButtonWidget*>(child.get());
        if (!first) {
            first = button;
        }

        if (button == m_selected) {
            previous = last;
        }

        if (last && last == m_selected) {
            next = button;
        }

        last = button;
    }

    auto* selected = direction > 0 ? next : previous;
    if (!selected) {
        selected = direction > 0 ? first : last;
    }

    if (!selected || selected == m_selected) {
        return;
    }

    if (m_selected) {
        m_selected->set_selected(false);
    }

    m_selected = selected;
    m_selected->set_selected(true);
}

void SearchBarWidget::replace_query(std::string query) {
    if (!m_input->set_value(std::move(query))) {
        hide_suggestions();
        m_edit(m_input->value());
    }
}

void SearchBarWidget::confirm_query() {
    hide_suggestions();

    const auto query = utils::text::trim(m_input->value());
    if (query.empty()) return;

    m_submit(std::string(query));
}
