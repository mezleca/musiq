#pragma once

#include "navigation-page.hpp"
#include "../widgets/context-menu.hpp"
#include "../../youtube/schema/catalog.hpp"
#include <memory>

struct CatalogPageState;
struct CatalogChanges;
class CatalogBrowser;
class MusiqText;
class ThumbnailCache;
class SpinnerWidget;
class MediaLinkHandler;
class PlaybackController;

struct CatalogActions {
    MediaLinkHandler& links;
    MediaMenuHandler& menu;
    PlaybackController& playback;
};

struct CatalogRows {
    ui::Container* container = nullptr;
    std::shared_ptr<const MusicPage> page;
    std::size_t next_shelf = 0;
};

class CatalogResultsWidget : public NavigationPage {
public:
    virtual void load(CatalogBrowser& browser, bool reload) = 0;
    virtual bool update_results(CatalogBrowser& browser, const CatalogChanges& changes) = 0;
    NavigationScrollStyle navigation_scroll_style() const override;

protected:
    CatalogResultsWidget(std::string id, ThumbnailCache& thumbnails, CatalogActions actions, float inset = 24.0f);
    void apply_theme_defaults(const ui::Theme& theme) override;
    bool near_bottom() const;
    void show(CatalogRows& rows, const CatalogPageState& state, const char* idle_message = "");

    virtual void append_shelf(const CatalogRows& rows, std::size_t index) = 0;

    ThumbnailCache& m_thumbnails;
    CatalogActions m_actions;
    ui::Container* m_header;
    ui::Container* m_header_content;
    CatalogRows m_results;

private:
    MusiqText* m_status;
    SpinnerWidget* m_loading;
    float m_inset;
};
