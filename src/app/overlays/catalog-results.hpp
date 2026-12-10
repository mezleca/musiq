#pragma once

#include "navigation-page.hpp"
#include "../widgets/context-menu.hpp"
#include "../../youtube/schema/catalog.hpp"
#include <memory>
#include <optional>
#include <variant>

struct CatalogPageState;
struct CatalogChanges;
class CatalogBrowser;
class MusiqText;
class ThumbnailCache;
class CatalogTilesWidget;
class SpinnerWidget;
class MediaCoverWidget;
class MediaLinkHandler;
class PlaybackController;

namespace ui {
    class TextWidget;
}

struct CatalogActions {
    MediaLinkHandler& links;
    MediaMenuHandler& menu;
    PlaybackController& playback;
};

using CatalogPageSource = std::variant<std::monostate, std::string, MusicBrowseRequest>;

class CatalogResultsWidget : public NavigationPage {
public:
    CatalogResultsWidget(ThumbnailCache& thumbnails, CatalogActions actions, CatalogPageSource source = {});
    const CatalogPageSource& source() const;
    void load(CatalogBrowser& browser, bool reload);
    bool update_results(CatalogBrowser& browser, const CatalogChanges& changes);
    NavigationScrollStyle navigation_scroll_style() const override;

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;

private:
    bool is_search_page() const;
    bool is_current_search(const CatalogBrowser& browser) const;
    bool is_channel_page() const;
    bool near_bottom() const;
    void show(const CatalogPageState& state);
    void show_channel(CatalogBrowser& browser);
    void rebuild();

    ThumbnailCache& m_thumbnails;
    CatalogActions m_actions;
    MusiqText* m_status;
    SpinnerWidget* m_loading;
    ui::Container* m_rows;
    ui::Container* m_channel_header = nullptr;
    MediaCoverWidget* m_channel_cover = nullptr;
    ui::TextWidget* m_channel_title = nullptr;
    ui::TextWidget* m_channel_audience = nullptr;
    ui::Container* m_channel_tabs = nullptr;
    std::shared_ptr<const MusicPage> m_channel_overview;
    std::shared_ptr<const MusicPage> m_page;
    const CatalogPageSource m_source;
    std::size_t m_shelf_count = 0;
    CatalogTilesWidget* m_singleton_playlists = nullptr;
};
