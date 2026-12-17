#pragma once

#include "results-page.hpp"

#include <string>
#include <vector>

class searchFilterButton;

class SearchPage final : public ResultsPage {
public:
    SearchPage(std::string query, ThumbnailCache& thumbnails, CatalogActions actions, MusicSearchFilter& saved_filter);

    void load(CatalogBrowser& browser, bool reload) override;
    bool update_results(CatalogBrowser& browser, const CatalogChanges& changes) override;

    const std::string& query() const {
        return m_query;
    }

private:
    void ensure_filters(CatalogBrowser& browser);
    void sync_filter();
    void show_results(CatalogBrowser& browser);

    std::string m_query;
    MusicSearchFilter& m_saved_filter;
    ui::Container* m_filter_bar;
    std::vector<searchFilterButton*> m_filter_buttons;
    std::vector<CatalogRows> m_panels;
    std::size_t m_selected_filter = 0;
};
