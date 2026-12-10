#pragma once

#include "catalog-results.hpp"

class HomeCatalogOverlay final : public CatalogResultsWidget {
public:
    HomeCatalogOverlay(ThumbnailCache& thumbnails, CatalogActions actions);

    void load(CatalogBrowser& browser, bool reload) override;
    bool update_results(CatalogBrowser& browser, const CatalogChanges& changes) override;

private:
    void append_shelf(const CatalogRows& rows, std::size_t index) override;
};
