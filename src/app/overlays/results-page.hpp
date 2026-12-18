#pragma once

#include "overlay-base.hpp"
#include "result-sections.hpp"

struct CatalogPageState;
struct CatalogChanges;
class CatalogBrowser;
class MusiqText;

class ResultsPage : public OverlayBase {
public:
    ResultsPage(std::string id, ThumbnailCache& thumbnails, CatalogActions actions, float inset = 24.0f);

    virtual void load(CatalogBrowser& browser, bool reload) = 0;
    virtual bool update_results(CatalogBrowser& browser, const CatalogChanges& changes) = 0;

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;
    bool near_bottom() const;
    void show(CatalogRows& rows, const CatalogPageState& state, const char* idle_message = "", ResultSectionOptions options = {});
    void set_gradient_source(CatalogRows& rows);

    ThumbnailCache& m_thumbnails;
    CatalogActions m_actions;
    ui::Container* m_header;
    ui::Container* m_header_content;
    CatalogRows m_results;

private:
    void on_update(float dt) override;

    CatalogRows* m_gradient_source = nullptr;
    MusiqText* m_status;
    float m_inset;
};
