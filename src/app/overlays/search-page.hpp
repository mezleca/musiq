#pragma once

#include "results-page.hpp"

#include <optional>
#include <string>
#include <vector>

class searchFilterButton;

struct searchResultPanel {
    CatalogRows rows;
    std::optional<ui::Color> cover_accent;
};

class SearchPage final : public ResultsPage {
public:
    SearchPage(std::string query, ThumbnailCache& thumbnails, CatalogActions actions, MusicSearchFilter& saved_filter);

    void load(CatalogBrowser& browser, bool reload) override;
    bool update_results(CatalogBrowser& browser, const CatalogChanges& changes) override;
    NavigationScrollStyle navigation_scroll_style() const override;

    const std::string& query() const {
        return m_query;
    }

private:
    void on_update(float dt) override;
    void ensure_filters(CatalogBrowser& browser);
    void sync_filter();
    void show_results(CatalogBrowser& browser);

    std::string m_query;
    MusicSearchFilter& m_saved_filter;
    ui::Container* m_filter_bar;
    std::vector<searchFilterButton*> m_filter_buttons;
    std::vector<searchResultPanel> m_panels;
    std::size_t m_selected_filter = 0;
};
