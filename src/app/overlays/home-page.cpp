#include "home-page.hpp"
#include "../../youtube/catalog-browser.hpp"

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
