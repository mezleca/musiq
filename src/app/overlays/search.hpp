#pragma once

#include "catalog-results.hpp"

#include <string>

class SearchOverlay final : public CatalogResultsWidget {
public:
    SearchOverlay(std::string query, ThumbnailCache& thumbnails, CatalogActions actions);

    void load(CatalogBrowser& browser, bool reload) override;
    bool update_results(CatalogBrowser& browser, const CatalogChanges& changes) override;

    const std::string& query() const {
        return m_query;
    }

protected:
    CatalogShelfLayout shelf_layout() const override {
        return CatalogShelfLayout::List;
    }

private:
    std::string m_query;
};
