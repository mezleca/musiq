#pragma once

#include "navigation-page.hpp"
#include "result-sections.hpp"

struct CatalogPageState;
struct CatalogChanges;
class CatalogBrowser;
class MusiqText;

class ResultsPage : public NavigationPage {
public:
    ResultsPage(std::string id, ThumbnailCache& thumbnails, CatalogActions actions, float inset = 24.0f);

    virtual void load(CatalogBrowser& browser, bool reload) = 0;
    virtual bool update_results(CatalogBrowser& browser, const CatalogChanges& changes) = 0;
    NavigationScrollStyle navigation_scroll_style() const override;

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;
    bool near_bottom() const;
    void show(CatalogRows& rows, const CatalogPageState& state, const char* idle_message = "", ResultSectionOptions options = {});

    ThumbnailCache& m_thumbnails;
    CatalogActions m_actions;
    ui::Container* m_header;
    ui::Container* m_header_content;
    CatalogRows m_results;

private:
    MusiqText* m_status;
    float m_inset;
};
