#pragma once

#include "../youtube/session.hpp"
#include "../youtube/catalog-browser.hpp"
#include "../utils/navigation-history.hpp"
#include "../session/session.hpp"
#include "resources/thumbnails.hpp"
#include "overlays/catalog-results.hpp"
#include "overlays/channel-picker.hpp"
#include "overlays/playlist-editor.hpp"
#include "overlays/loading.hpp"
#include "overlays/player-bar.hpp"
#include "overlays/playlist.hpp"
#include "overlays/queue.hpp"
#include "overlays/settings.hpp"
#include "overlays/sidebar.hpp"
#include "widgets/button.hpp"
#include "media-actions.hpp"
#include "theme.hpp"
#include "widgets/spinner.hpp"
#include "widgets/user-profile.hpp"
#include "../playback/controller.hpp"
#include "../playback/mpv-player.hpp"
#include "../utils/task-queue.hpp"
#include <SDL3/SDL_video.h>
#include <arbor/runtime.hpp>
#include <arbor/surface.hpp>
#include <map>
#include <memory>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

struct PlaylistItem {
    MusicItem media;
    ItemActionState deletion = ItemActionState::Idle;
    // an empty occurrence id identifies an addition, which targets a video rather than an existing row
    std::map<std::pair<std::string, std::string>, std::weak_ptr<ItemActionState>> track_actions{};
};

class MusiqApp {
public:
    explicit MusiqApp(SDL_Window* window, SDL_GLContext context);

    void initialize();

private:
    friend class MediaActions;
    void apply_fonts();
    void build_navigation(ui::Container& content);
    void build_pages(ui::Container& content);
    void build_player();

    void sign_in();
    void log_out();
    void clear_session();
    void authenticate(std::string token, std::string identity = {});
    void choose_channel();
    void load_avatar();
    void cancel_channel_selection();
    void update_session();
    void session_changed(SessionAction action, YoutubeResult<void> result);
    void update_profile();
    void refresh_profile();

    void navigate(std::string_view page);
    void open_page(NavigationPage& page);
    void show_page(PlaylistLoad playlist_load = PlaylistLoad::Normal);
    void prune_pages();
    void submit_search(std::string query);
    void open_channel(MusicBrowseRequest request);
    CatalogResultsWidget& catalog_view(CatalogPageSource source);

    void update_catalog();
    CatalogActions catalog_actions();
    ui::ContextMenuItems media_menu(const MusicItem& item, MediaMenuContext context);
    bool open_playlist_section_menu(ImVec2 position, const std::function<void()>& create_playlist);
    void update_playback();
    void update_tracks(ui::Node& root);
    void open_playlist(MusicItem item);
    PlaylistOverlay& playlist_view(const std::string& id);
    void show_on_playlist(const std::string& source, const MusicItem& track);
    void save_playlist(PlaylistDraft draft);
    void create_playlist(PlaylistDraft&& draft);
    void edit_playlist(PlaylistDraft&& draft);
    void delete_playlist(std::string id);
    void set_playlist_saved(MusicItem item, bool saved);
    void load_track_likes();
    void add_playlist_track(std::string playlist_id, MusicItem track, std::shared_ptr<ItemActionState> status);
    void remove_playlist_track(std::string playlist_id, MusicPlaylistRemoveRequest::Entry entry);
    void refresh_playlist(const std::string& playlist_id);
    void refresh_playlist_cover(std::string browse_id);
    void update_playlist_cover(const std::string& browse_id, const std::vector<MusicThumbnail>& thumbnails);
    void update_shortcuts();

    MediaActions m_media_actions{*this};
    MusiqSession m_session;
    SideBarOverlay* m_sidebar = nullptr;
    UserProfileWidget* m_profile = nullptr;
    LoadingOverlay* m_loading = nullptr;
    SettingsOverlay* m_settings_overlay = nullptr;
    ChannelPickerOverlay* m_channel_picker = nullptr;
    PlaylistEditorOverlay* m_playlist_editor = nullptr;
    TaskScope m_playlist_writes;

    TaskScope m_track_like_tasks;
    std::map<std::string, bool, std::less<>> m_track_likes;
    std::map<std::string, bool, std::less<>> m_pending_track_likes;

    std::string m_playlist_to_open;
    MediaContextMenu* m_context_menu = nullptr;
    NavigationHistory<NavigationPage> m_history;
    TaskQueue& m_tasks = TaskQueue::instance();
    CatalogBrowser m_catalog;
    CatalogResultsWidget* m_home = nullptr;
    std::unordered_map<std::string, PlaylistOverlay*> m_playlists;
    std::unordered_map<std::string, PlaylistItem> m_playlist_items;
    std::vector<NavigationPage*> m_page_order;
    ui::Container* m_pages = nullptr;
    NavigationPage* m_current_page = nullptr;
    NavigationBar* m_navigation = nullptr;
    ThumbnailCache m_thumbnails;
    MpvPlayer m_player;
    PlaybackController m_playback;
    PlayerBarOverlay* m_player_bar = nullptr;
    QueueOverlay* m_queue_overlay = nullptr;

    ui::Runtime m_runtime;
    ui::Surface m_surface;
};
