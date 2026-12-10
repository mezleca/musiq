#include "catalog-results.hpp"
#include "../widgets/catalog-card.hpp"
#include "../widgets/spinner.hpp"
#include "../widgets/text.hpp"
#include "../widgets/track-list.hpp"
#include "../../youtube/catalog-browser.hpp"

#include <algorithm>
#include <utility>

using namespace ui;

CatalogResultsWidget::CatalogResultsWidget(std::string id, ThumbnailCache& thumbnails, CatalogActions actions, float inset)
    : NavigationPage(std::move(id), StackDirection::Vertical), m_thumbnails(thumbnails), m_actions(actions), m_inset(inset) {
    set_type_name("CatalogResultsWidget");
    set_size({grow(), grow()});
    set_scrollable(true);

    m_header = &add<Container>("header", StackDirection::Vertical);
    m_header->set_size({grow(), fit()});
    m_header->set_spacing(16.0f);
    m_header_content = &m_header->add<Container>("header-content", StackDirection::Vertical);
    m_header_content->set_size({grow(), fit()});
    m_header_content->set_visible(false);
    m_status = &m_header->add<MusiqText>("");
    m_loading = &m_header->add<SpinnerWidget>();
    m_loading->set_size({grow(), px(24)});
    m_loading->set_visible(false);

    m_results.container = &add<Container>("results", StackDirection::Vertical);
    m_results.container->set_size({grow(), fit()});
    m_results.container->set_spacing(24.0f);
}

bool CatalogResultsWidget::near_bottom() const {
    return layout().size().y > 0.0f && scroll().max().y - scroll().position().y < 400.0f;
}

NavigationScrollStyle CatalogResultsWidget::navigation_scroll_style() const {
    return {};
}

void CatalogResultsWidget::show(CatalogRows& rows, const CatalogPageState& state, const char* idle_message) {
    auto& container = *rows.container;

    // clear rows before releasing the page their cards reference
    if (rows.page != state.page) {
        container.clear();
        rows.page = state.page;
        rows.next_shelf = 0;
        scroll().seek_to({0.0f, 0.0f}, ScrollBehavior::Instant);
    }

    // pagination appends to the same page, so resume at the first unrendered shelf
    if (rows.page) {
        for (; rows.next_shelf < rows.page->shelves.size(); ++rows.next_shelf) {
            append_shelf(rows, rows.next_shelf);
        }
    }

    auto* placeholder = container.find("loading");

    // show skeletons before the first page and keep existing rows visible during pagination
    if (state.loading && !rows.page) {
        if (!placeholder) {
            auto& tracks = container.add<TrackList>(m_actions.links, "loading");
            tracks.set_size({grow(), fit()});
            tracks.set_spacing(2.0f);
            tracks.set_items(12, [&tracks, this](std::size_t index) -> Node& {
                if (auto* card = tracks.find_track(index, true)) {
                    return *card;
                }
                return tracks.add_track(index, MusicItem{}, m_thumbnails, true);
            });
        }
    } else if (placeholder) {
        container.remove(*placeholder);
    }

    auto status = state.error;
    if (status.empty() && !state.loading) {
        if (!rows.page) {
            status = idle_message;
        } else if (std::ranges::none_of(rows.page->shelves, [](const MusicShelf& shelf) { return !shelf.items.empty(); })) {
            status = "No results found.";
        }
    }

    m_loading->set_visible(state.loading && rows.page && state.error.empty());
    m_status->set_text(std::move(status));
    m_status->set_visible(!m_status->empty());
}

void CatalogResultsWidget::apply_theme_defaults(const Theme& theme) {
    Container::apply_theme_defaults(theme);
    configure_all_styles([this](Style& style) { style.padding({m_inset, 0.0f}); });
}
