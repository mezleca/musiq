#pragma once

#include "results-page.hpp"

class HomePage final : public ResultsPage {
public:
    using ResultsPage::ResultsPage;

    void load(CatalogBrowser& browser, bool reload) override;
    bool update_results(CatalogBrowser& browser, const CatalogChanges& changes) override;
};
