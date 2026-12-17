#pragma once

#include "results-page.hpp"
#include <vector>

class MediaCoverWidget;

class ChannelPage final : public ResultsPage {
public:
    ChannelPage(MusicBrowseRequest request, ThumbnailCache& thumbnails, CatalogActions actions);

    void load(CatalogBrowser& browser, bool reload) override;
    bool update_results(CatalogBrowser& browser, const CatalogChanges& changes) override;
    NavigationScrollStyle navigation_scroll_style() const override;

    const MusicBrowseRequest& request() const {
        return m_request;
    }

private:
    void apply_theme_defaults(const ui::Theme& theme) override;
    void show_channel(CatalogBrowser& browser);
    void select_panel(std::size_t index);

    MusicBrowseRequest m_request;
    ui::Container* m_channel_header;
    MediaCoverWidget* m_channel_cover;
    MusiqText* m_channel_title;
    MusiqText* m_channel_audience;
    ui::Container* m_channel_tabs;
    std::shared_ptr<const MusicPage> m_channel_overview;
    std::vector<CatalogRows> m_sections;
    std::optional<MusicBrowseRequest> m_section_request;
    std::size_t m_selected_section = 0;
};
