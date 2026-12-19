#pragma once

#include "results-page.hpp"
#include <vector>

class MediaCoverWidget;
class YoutubeMusicSession;

class ChannelPage final : public ResultsPage {
public:
    ChannelPage(
        MusicBrowseRequest request, ThumbnailCache& thumbnails, CatalogActions actions, const YoutubeMusicSession& session
    );
    void set_avatars(const std::vector<MusicThumbnail>& avatars);

    void load(CatalogBrowser& browser, bool reload) override;
    bool update_results(CatalogBrowser& browser, const CatalogChanges& changes) override;

    const MusicBrowseRequest& request() const {
        return m_request;
    }

private:
    void apply_theme_defaults(const ui::Theme& theme) override;
    void show_channel(CatalogBrowser& browser);
    void select_panel(std::size_t index);

    MusicBrowseRequest m_request;
    const YoutubeMusicSession& m_session;
    std::vector<MusicThumbnail> m_avatars;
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
