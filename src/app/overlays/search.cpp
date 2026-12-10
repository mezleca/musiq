#include "search.hpp"
#include "catalog-shelves.hpp"
#include "../../youtube/catalog-browser.hpp"

#include <utility>

static constexpr auto QUERY_MSG = "Type a query then press enter.";

SearchOverlay::SearchOverlay(std::string query, ThumbnailCache& thumbnails, CatalogActions actions)
    : CatalogResultsWidget("search-" + query, thumbnails, actions), m_query(std::move(query)) {
    m_header->configure_all_styles([](ui::Style& style) { style.padding_top(8.0f); });
}

void SearchOverlay::load(CatalogBrowser& browser, bool reload) {
    if (m_query.empty()) {
        show(m_results, {}, QUERY_MSG);
        return;
    }

    browser.search(m_query, reload);
    show(m_results, browser.search_state(), QUERY_MSG);
}

bool SearchOverlay::update_results(CatalogBrowser& browser, const CatalogChanges& changes) {
    if (!changes.search || m_query.empty() || m_query != browser.search_query()) {
        return false;
    }

    show(m_results, browser.search_state(), QUERY_MSG);
    return true;
}

void SearchOverlay::append_shelf(const CatalogRows& rows, std::size_t index) {
    CatalogShelves(*rows.container, m_thumbnails, m_actions).append(rows.page, index, CatalogShelves::Layout::List);
}
