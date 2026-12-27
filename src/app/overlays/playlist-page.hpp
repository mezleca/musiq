#pragma once

#include "overlay-base.hpp"
#include "../../youtube/playlist-browser.hpp"
#include "../widgets/track-list.hpp"

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class MediaCoverWidget;
class MediaMenuHandler;
class MusiqText;
class PlaybackController;
class mediaBylineWidget;
class playlistControlWidget;
class playlistDescriptionWidget;
class recommendationsRefreshButton;

struct PlaylistTrackReveal {
    std::string video_id;
    std::string set_video_id;
    ui::ScrollBehavior behavior;
};

class PlaylistPage final : public OverlayBase {
public:
    explicit PlaylistPage(
        MusicItem item, ThumbnailCache& thumbnails, PlaybackController& playback, MediaLinkHandler& links,
        std::function<void(const MusicPlaylist&)> edit_playlist, MediaMenuHandler& menu,
        TrackList::PendingLookup pending_track = {}
    );
    void load(const YoutubeMusicSession& session, PlaylistLoad mode = PlaylistLoad::Normal);
    void invalidate();
    bool append_added_track(MusicItem track);
    void set_recommendation_add_action(std::function<void(const MusicItem&)> add);
    void remove_track(std::string_view set_video_id);
    void set_track_pending(std::string_view set_video_id, bool pending);
    void update_cover(const std::vector<MusicThumbnail>& thumbnails);
    void on_change(std::function<void(PlaylistPage&, PlaylistChange)> notify);
    void retry_load();
    void update_playback();
    bool editable() const;
    const std::string& browse_id() const;
    void show_action_error(std::string message);
    void reveal_track(const MusicItem& track, ui::ScrollBehavior behavior);
    const MusicPlaylist& playlist() const {
        return m_browser.playlist();
    }

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;
    void draw_children() override;

private:
    void refresh_from_browser(PlaylistChange change);
    void refresh();
    void refresh_recommendations();
    void refresh_track_count();
    void play(std::size_t start);

    MusicItem m_item;
    PlaybackController& m_playback;
    PlaylistBrowser m_browser;
    std::optional<PlaylistTrackReveal> m_track_reveal;
    ui::Container* m_controls;
    MediaCoverWidget* m_cover;
    MusiqText* m_title;
    mediaBylineWidget* m_author;
    MusiqText* m_details;
    playlistDescriptionWidget* m_description;
    MusiqText* m_status;
    playlistControlWidget* m_play;
    playlistControlWidget* m_edit;
    TrackList* m_tracks;
    ui::Container* m_recommended_section;
    recommendationsRefreshButton* m_recommended_refresh;
    MusiqText* m_recommended_status;
    TrackList* m_recommended_tracks;
    MediaMenuHandler& m_menu;
    std::function<void(const MusicItem&)> m_add_recommendation;
};
