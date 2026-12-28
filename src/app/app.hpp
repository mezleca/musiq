#pragma once

#include "app/account/session.hpp"
#include "app/actions/media.hpp"
#include "app/actions/playlist.hpp"
#include "playback/controller.hpp"
#include "playback/mpv/player.hpp"
#include "utils/navigation-history.hpp"
#include "youtube/catalog/browser.hpp"

#include <SDL3/SDL_video.h>
#include <arbor/runtime.hpp>
#include <arbor/surface.hpp>
#include <memory>
#include <string_view>
#include <vector>

class ChannelPickerOverlay;
class HomePage;
class LoadingOverlay;
class NavigationBar;
class OverlayBase;
class PlayerBar;
class PlaylistEditorOverlay;
class QueueOverlay;
class SearchPage;
class SettingsPage;
class Sidebar;
class YtDlp;
struct CatalogActions;

class MusiqApp {
public:
    explicit MusiqApp(SDL_Window* window, SDL_GLContext context);

    void initialize();

    void open_page(OverlayBase& page);
    void open_channel(const MusicItem& item);
    void open_playlist(MusicItem item);
    void show_on_playlist(const std::string& source, const MusicItem& track);

    PlaylistPage& playlist_view(const std::string& id);
    PlaylistPage* find_playlist_view(const std::string& id) const;
    void close_playlist(const std::string& id);
    void set_playlist_pending(const std::string& id, bool pending);

    bool open_context_menu(ui::ContextMenuItems items, ImVec2 position, bool above = false);

    bool is_current_page(const OverlayBase& page) const {
        return m_current_page == &page;
    }

    const YoutubeMusicSession& youtube_session() const {
        return m_session.youtube();
    }

    CatalogBrowser& catalog() {
        return m_catalog;
    }

    PlaybackController& playback() {
        return m_playback;
    }

    PlaylistEditorOverlay& playlist_editor() {
        return *m_playlist_editor;
    }

    PlaylistActions& playlist_actions() {
        return m_playlist_actions;
    }

    ui::TextureRegistry& textures() {
        return m_runtime.textures();
    }

private:
    void apply_fonts();
    void build_navigation(ui::Container& content);
    void build_pages(ui::Container& content);
    void build_player();

    void restore_session();
    void sign_in();
    void log_out();
    void clear_session();
    void authenticate(std::string token, std::string identity = {});
    void choose_channel();
    void cancel_channel_selection();
    void update_session();
    void session_changed(SessionAction action, YoutubeResult<void> result);
    void update_profile();
    void refresh_profile();

    void navigate(std::string_view page);
    void show_page(PlaylistLoad playlist_load = PlaylistLoad::Normal);
    void remove_page(OverlayBase& page);
    void prune_pages();
    void open_search(std::string query);

    void update_catalog();
    CatalogActions catalog_actions();
    void update_playback();
    void update_tracks(ui::Node& root);
    void update_shortcuts();

    MusiqSession m_session;
    CatalogBrowser m_catalog;
    std::shared_ptr<YtDlp> m_dlp;
    MpvPlayer m_player;
    PlaybackController m_playback{m_player, m_dlp};

    MediaActions m_media_actions{*this, m_dlp};
    PlaylistItems m_playlist_items;
    PlaylistActions m_playlist_actions{*this, m_playlist_items};

    NavigationHistory<OverlayBase> m_history;
    std::vector<OverlayBase*> m_recent_pages;
    OverlayBase* m_current_page = nullptr;
    MusicSearchFilter m_search_filter = MusicSearchFilter::All;

    ui::Container* m_pages = nullptr;
    HomePage* m_home = nullptr;
    SearchPage* m_search = nullptr;
    SettingsPage* m_settings_page = nullptr;

    NavigationBar* m_navigation = nullptr;
    Sidebar* m_sidebar = nullptr;
    PlayerBar* m_player_bar = nullptr;

    LoadingOverlay* m_loading = nullptr;
    ChannelPickerOverlay* m_channel_picker = nullptr;
    PlaylistEditorOverlay* m_playlist_editor = nullptr;
    MediaContextMenu* m_context_menu = nullptr;
    QueueOverlay* m_queue_overlay = nullptr;

    ui::Runtime m_runtime;
    ui::Surface m_surface;
};
