#include "home-catalog.hpp"
#include "catalog-shelves.hpp"
#include "../../youtube/catalog-browser.hpp"

HomeCatalogOverlay::HomeCatalogOverlay(ThumbnailCache& thumbnails, CatalogActions actions)
    : CatalogResultsWidget("home", thumbnails, actions) {}

void HomeCatalogOverlay::load(CatalogBrowser& browser, bool reload) {
    browser.home(reload);
    show(m_results, browser.home_state());
}

bool HomeCatalogOverlay::update_results(CatalogBrowser& browser, const CatalogChanges& changes) {
    if (changes.home || (near_bottom() && browser.more_home())) {
        show(m_results, browser.home_state());
    }
    return changes.home;
}

void HomeCatalogOverlay::append_shelf(const CatalogRows& rows, std::size_t index) {
    CatalogShelves(*rows.container, m_thumbnails, m_actions).append(rows.page, index, CatalogShelves::Layout::Grid);
}
