#pragma once

#include "context-menu.hpp"
#include "../../youtube/schema/catalog.hpp"
#include <arbor/layout/container.hpp>
#include <memory>
#include <optional>

struct CatalogPageState;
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

enum class CatalogLayout {
    Search,
    Home,
    Channel
};

class CatalogResultsWidget final : public ui::Container {
public:
    static constexpr float NavigationBackgroundTarget = 11.0f;

    CatalogResultsWidget(
        std::string id, ThumbnailCache& thumbnails, CatalogActions actions, CatalogLayout layout = CatalogLayout::Search
    );
    void show(const CatalogPageState& state);
    void show_channel(CatalogBrowser& browser);
    bool near_bottom() const;
    std::optional<ui::Color> gradient_color() const;

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;

private:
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
    const CatalogLayout m_layout;
    std::size_t m_shelf_count = 0;
    CatalogTilesWidget* m_singleton_playlists = nullptr;
};
