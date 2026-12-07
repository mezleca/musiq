#pragma once

#include <arbor/layout/container.hpp>
#include "../../youtube/playlist-browser.hpp"
#include "../widgets/context-menu.hpp"
#include "../widgets/track-list.hpp"

#include <functional>
#include <optional>

class ThumbnailCache;
class PlaybackController;
class MediaCoverWidget;
class MusiqText;
class MusiqIconButtonWidget;
class SpinnerWidget;

struct PlaylistTrackReveal {
    std::string video_id;
    std::string set_video_id;
    ui::ScrollBehavior behavior;
};

class PlaylistOverlay final : public ui::Container {
public:
    static constexpr float NavigationGradientHeight = 400.0f;
    static constexpr float NavigationBackgroundTarget = NavigationGradientHeight - 20.0f;

    explicit PlaylistOverlay(
        MusicItem item, ThumbnailCache& thumbnails, PlaybackController& playback,
        std::function<void(const MusicPlaylist&)> edit_playlist = {}, MediaMenu menu = {},
        TrackList::PendingLookup pending_track = {}
    );
    void load(const YoutubeMusicSession& session, PlaylistLoad mode = PlaylistLoad::Normal);
    void invalidate();
    bool append_added_track(MusicItem track);
    void remove_track(std::string_view set_video_id);
    void update_cover(const std::vector<MusicThumbnail>& thumbnails);
    PlaylistChange poll();
    void update_playback();
    bool editable() const;
    ui::Color gradient_color() const;
    void show_action_error(std::string message);
    void reveal_track(const MusicItem& track, ui::ScrollBehavior behavior);
    const MusicPlaylist& playlist() const {
        return m_browser.playlist();
    }

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;
    void draw_children() override;

private:
    void refresh();
    void refresh_recommendations();
    void refresh_track_count();
    void play(std::size_t start);

    MusicItem m_item;
    ThumbnailCache& m_thumbnails;
    PlaybackController& m_playback;
    PlaylistBrowser m_browser;
    std::optional<PlaylistTrackReveal> m_track_reveal;
    ui::Container* m_controls;
    MediaCoverWidget* m_cover;
    MusiqText* m_title;
    MusiqText* m_author;
    MusiqText* m_details;
    MusiqText* m_description;
    MusiqText* m_status;
    SpinnerWidget* m_loading;
    MusiqIconButtonWidget* m_play;
    MusiqIconButtonWidget* m_edit;
    TrackList* m_tracks;
    ui::Container* m_recommended_section;
    MusiqText* m_recommended_status;
    TrackList* m_recommended_tracks;
    MediaMenu m_menu;
};
