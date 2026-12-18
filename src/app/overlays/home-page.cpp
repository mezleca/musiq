#include "home-page.hpp"
#include "../../youtube/catalog-browser.hpp"

#include <utility>

HomePage::HomePage(std::string id, ThumbnailCache& thumbnails, CatalogActions actions, float inset)
    : ResultsPage(std::move(id), thumbnails, actions, inset) {
    set_gradient_source(m_results);
}

void HomePage::load(CatalogBrowser& browser, bool reload) {
    browser.home(reload);
    show(m_results, browser.home_state());
}

bool HomePage::update_results(CatalogBrowser& browser, const CatalogChanges& changes) {
    if (changes.home || (near_bottom() && browser.more_home())) {
        show(m_results, browser.home_state());
    }
    return changes.home;
}
