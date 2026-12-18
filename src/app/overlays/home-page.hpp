#pragma once

#include "results-page.hpp"

class HomePage final : public ResultsPage {
public:
    HomePage(std::string id, ThumbnailCache& thumbnails, CatalogActions actions, float inset = 24.0f);

    void load(CatalogBrowser& browser, bool reload) override;
    bool update_results(CatalogBrowser& browser, const CatalogChanges& changes) override;
};
