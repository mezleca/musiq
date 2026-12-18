#include "search-page.hpp"
#include "../theme.hpp"
#include "../widgets/button.hpp"
#include "../widgets/media-cover.hpp"
#include "../../youtube/catalog-browser.hpp"

#include <arbor/surface.hpp>
#include <algorithm>
#include <array>
#include <utility>

using namespace ui;

static constexpr auto QUERY_MSG = "Type a query then press enter.";

struct SearchFilterOption {
    MusicSearchFilter filter;
    std::string_view title;
};

static constexpr std::array<SearchFilterOption, 7> SearchFilters = {{
    {MusicSearchFilter::All, "All"},
    {MusicSearchFilter::Songs, "Songs"},
    {MusicSearchFilter::Videos, "Videos"},
    {MusicSearchFilter::Albums, "Albums"},
    {MusicSearchFilter::Artists, "Artists"},
    {MusicSearchFilter::Playlists, "Playlists"},
    {MusicSearchFilter::Profiles, "Profiles"},
}};

static constexpr ResultSectionOptions SearchSections{.tracks = CatalogShelfLayout::List, .channel_cards = true};

static bool is_track_filter(MusicSearchFilter filter) {
    return filter == MusicSearchFilter::Songs || filter == MusicSearchFilter::Videos;
}

static const MediaCoverWidget* first_result_cover(const Node& node) {
    if (!node.visible() || node.removal_pending()) return nullptr;

    if (const auto* cover = dynamic_cast<const MediaCoverWidget*>(&node)) {
        return cover->awaiting_artwork() || cover->accent() ? cover : nullptr;
    }

    for (const auto& child : node.children()) {
        if (const auto* cover = first_result_cover(*child)) return cover;
    }

    return nullptr;
}

class searchFilterButton final : public MusiqButtonWidget {
public:
    explicit searchFilterButton(std::string text) : MusiqButtonWidget(std::move(text), {fit(), px(32.0f)}) {}

    void set_selected(bool selected) {
        if (m_selected == selected) {
            return;
        }

        m_selected = selected;
        if (const auto* current_theme = theme()) {
            apply_theme_defaults(*current_theme);
        }
    }

protected:
    buttonBackground background_colors(const ComputedStyle& current_style) const override {
        const auto* current_theme = theme();
        if (!enabled() || current_theme == nullptr) {
            return {current_style.background_color().value, std::nullopt};
        }

        const auto input = subtree_input_state();
        if (m_selected) {
            return {selected_background(*current_theme, input.hovered || input.active), std::nullopt};
        }
        if (input.hovered || input.active) {
            return {current_theme->controls.hover_color, std::nullopt};
        }
        return {current_theme->controls.background_color, std::nullopt};
    }

    void apply_theme_defaults(const Theme& theme) override {
        MusiqButtonWidget::apply_theme_defaults(theme);
        set_highlight_color(std::nullopt);
        style()
            .font_size(16.0f)
            .padding({14.0f, 6.0f})
            .border_radius(theme.controls.rounding)
            .border_thickness(1.0f)
            .border_color(m_selected ? theme.text_secondary_color : theme.controls.border_color)
            .background_color(m_selected ? selected_background(theme, false) : theme.controls.background_color)
            .color(theme.text_color);
    }

private:
    static Color selected_background(const Theme& theme, bool hovered) {
        return interpolate_color(theme.controls.hover_color, theme.text_color, hovered ? 0.16f : 0.10f);
    }

    bool m_selected = false;
};

class searchFilterBar final : public Container {
public:
    searchFilterBar() : Container("search-filters", StackDirection::Horizontal) {
        set_size({grow(), fit()});
        set_spacing(8.0f);
        set_scrollable(false, true);
        style().margin_bottom(4.0f).scrollbar_size(0.0f);
    }

protected:
    void dispatch_event(UiEvent& event) override {
        // route vertical wheel input into horizontal scrolling while the row has room left
        if (event.type == EventType::Scroll && event.scroll.x == 0.0f && event.scroll.y != 0.0f) {
            event.scroll.x = event.scroll.y;
        }
        Container::dispatch_event(event);
    }
};

SearchPage::SearchPage(std::string query, ThumbnailCache& thumbnails, CatalogActions actions, MusicSearchFilter& saved_filter)
    : ResultsPage("search-" + query, thumbnails, actions), m_query(std::move(query)), m_saved_filter(saved_filter) {
    set_spacing(6.0f);
    m_header->set_spacing(6.0f);
    m_header->style().padding_top(6.0f);
    m_header_content->set_visible(!m_query.empty());

    m_filter_bar = &m_header_content->add<searchFilterBar>();
    m_filter_bar->set_size({grow(), fit()});

    for (const auto& option : SearchFilters) {
        auto& panel = m_results.container->add<Container>("filter-" + std::string(option.title), StackDirection::Vertical);
        panel.set_size({grow(), fit()});
        panel.set_spacing(is_track_filter(option.filter) ? 2.0f : 24.0f);
        panel.set_visible(m_panels.empty());
        m_panels.push_back({.rows = {.container = &panel}});
    }
}

void SearchPage::load(CatalogBrowser& browser, bool reload) {
    sync_filter();
    ensure_filters(browser);
    if (!m_query.empty()) {
        const MusicSearchRequest request{.query = m_query, .filter = SearchFilters[m_selected_filter].filter};
        browser.search(request, reload);
    }
    show_results(browser);
}

bool SearchPage::update_results(CatalogBrowser& browser, const CatalogChanges& changes) {
    if (m_query.empty()) {
        return false;
    }

    ensure_filters(browser);
    const MusicSearchRequest request{.query = m_query, .filter = SearchFilters[m_selected_filter].filter};
    if (changes.search || (near_bottom() && browser.more_search(request))) {
        show_results(browser);
    }
    return changes.search;
}

void SearchPage::on_update(float) {
    auto& panel = m_panels[m_selected_filter];
    if (panel.rows.page && !panel.cover_accent) {
        if (const auto* cover = first_result_cover(*panel.rows.container)) {
            panel.cover_accent = cover->accent();
        }
    }
}

NavigationScrollStyle SearchPage::navigation_scroll_style() const {
    const auto& accent = m_panels[m_selected_filter].cover_accent;
    if (!accent) return ResultsPage::navigation_scroll_style();

    return {
        .background_distance = ArtworkBackgroundDistance,
        .gradient_color = MusiqTheme::cover_gradient_color(surface().theme(), *accent),
    };
}

void SearchPage::ensure_filters(CatalogBrowser& browser) {
    if (!m_filter_buttons.empty()) {
        return;
    }

    for (std::size_t index = 0; index < SearchFilters.size(); ++index) {
        auto& button = m_filter_bar->add<searchFilterButton>(std::string(SearchFilters[index].title));
        button.set_selected(index == m_selected_filter);
        button.on_click([this, &browser, index] {
            if (index != m_selected_filter) {
                m_saved_filter = SearchFilters[index].filter;
                load(browser, false);
            }
        });
        m_filter_buttons.push_back(&button);
    }
}

void SearchPage::sync_filter() {
    const auto option = std::ranges::find(SearchFilters, m_saved_filter, &SearchFilterOption::filter);
    const auto index = static_cast<std::size_t>(option - SearchFilters.begin());
    if (option == SearchFilters.end() || index == m_selected_filter) {
        return;
    }

    if (!m_filter_buttons.empty()) {
        m_filter_buttons[m_selected_filter]->set_selected(false);
        m_filter_buttons[index]->set_selected(true);
    }

    m_panels[m_selected_filter].rows.container->set_visible(false);
    m_selected_filter = index;
    m_panels[index].rows.container->set_visible(true);
    scroll().seek_to({0.0f, 0.0f}, ScrollBehavior::Instant);
}

void SearchPage::show_results(CatalogBrowser& browser) {
    auto& panel = m_panels[m_selected_filter];
    if (m_query.empty()) {
        show(panel.rows, {}, QUERY_MSG);
        return;
    }

    const MusicSearchRequest request{.query = m_query, .filter = SearchFilters[m_selected_filter].filter};
    auto sections = SearchSections;
    if (is_track_filter(request.filter)) {
        sections.section_bottom_padding = 0.0f;
    }

    const auto& state = browser.search_state(request);
    if (panel.rows.page != state.page) panel.cover_accent.reset();
    show(panel.rows, state, QUERY_MSG, sections);
}
