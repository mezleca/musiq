#include "app.hpp"
#include "app/account/login.hpp"
#include "app/layout/player.hpp"
#include "app/layout/sidebar.hpp"
#include "app/overlays/channel-picker.hpp"
#include "app/overlays/loading.hpp"
#include "app/overlays/playlist-editor.hpp"
#include "app/overlays/queue.hpp"
#include "app/pages/catalog/channel.hpp"
#include "app/pages/catalog/home.hpp"
#include "app/pages/catalog/search.hpp"
#include "app/pages/playlist.hpp"
#include "app/pages/settings.hpp"
#include "app/resources/thumbnails.hpp"
#include "app/widgets/account/profile.hpp"
#include "theme.hpp"
#include "database/settings.hpp"
#include "utils/github-release.hpp"
#include "utils/tasks/queue.hpp"
#include "youtube/dlp/dlp.hpp"

#include <SDL3/SDL_timer.h>
#include <arbor/backends/opengl/texture-loader.hpp>
#include <arbor/backends/sdl/backend.hpp>
#include <arbor/layout/container.hpp>
#include <cstdlib>
#include <memory>
#include <utility>

static constexpr size_t MAX_PAGES = 8;
static constexpr size_t CPU_BUDGET_MB = 24 * 1024 * 1024;
static constexpr size_t GPU_BUDGET_MB = 128 * 1024 * 1024;

static const utils::BinaryRequest YtDlpRelease{
    .release_url = "https://github.com/yt-dlp/yt-dlp/releases/download/2026.12.12",
    .items = {
#ifdef _WIN32
        {"yt-dlp.exe", "4ecf269cf8d492df9a1e5c8b52658a2b531bb18cb7739045229707fa3d8c76b6", "yt-dlp.exe"},
#else
        {"yt-dlp_linux", "57fb976d662123be366065e364f0f4a8924007c2988c7b1ca3b309201333cc7a", "yt-dlp"},
#endif
    },
};

static const utils::BinaryRequest DenoRelease{
    .release_url = "https://github.com/denoland/deno/releases/download/v2.9.10",
    .items = {
#ifdef _WIN32
        {"deno-x86_64-pc-windows-msvc.zip", "a450f28de01bcad49005eb4a1963883e871c19a0a1f642292882e5d079f3482d", "deno.exe"},
#else
        {"deno-x86_64-unknown-linux-gnu.zip", "8ce63c0f2940d01c56d01c24669876398f2308ace98791f0648e882e09cb2b63", "deno"},
#endif
    },
};

using namespace ui;

static RuntimeConfig make_runtime_config() {
    return {
        .performance_directory = {},
        .texture_loader = std::make_unique<OpenGLTextureLoader>(),
        .texture_cache = {.cpu_budget_bytes = CPU_BUDGET_MB, .gpu_budget_bytes = GPU_BUDGET_MB},
    };
}

static SurfaceConfig make_surface_config(SDL_Window* window, SDL_GLContext context) {
    const auto* inspector = std::getenv("MUSIQ_ENABLE_INSPECTOR");
    const bool enable_inspector = inspector && std::string_view(inspector) == "1";
    return {
        .backend = std::make_unique<SdlBackend>(window, context),
        .enable_inspector = enable_inspector,
        .file_dialog_backend = nullptr,
    };
}

MusiqApp::MusiqApp(SDL_Window* window, SDL_GLContext context)
    : m_dlp(std::make_shared<YtDlp>(YtDlpRelease, DenoRelease)), m_runtime(make_runtime_config()),
      m_surface(m_runtime, make_surface_config(window, context)) {
    const auto& settings = MusiqSettings::instance();
    m_surface.set_theme(MusiqTheme::build(settings.accent_color()));
    m_surface.set_scale(settings.interface_scale());
    apply_fonts();

    auto& main = m_surface.root().add<Container>("main", StackDirection::Horizontal);
    main.set_size({grow(), grow()});

    const auto create_playlist = [this] { m_playlist_editor->show_create(); };
    m_sidebar = &main.add<Sidebar>(
        m_media_actions, [this](std::string_view option) { navigate(option); }, create_playlist,
        [this, create_playlist](ImVec2 position) { return m_playlist_actions.open_section_menu(position, create_playlist); }
    );

    auto& content = main.add<Container>("content", StackDirection::Vertical);
    content.set_size({grow(), grow()});

    build_navigation(content);
    build_pages(content);
    build_player();
    m_playback.on_queue_change([this] {
        m_queue_overlay->refresh(true);
        update_tracks(m_surface.root());
    });

    m_loading = &m_surface.root().add<LoadingOverlay>();
    m_channel_picker = &m_surface.root().add<ChannelPickerOverlay>(m_navigation->profile(), [this](std::string identity) {
        authenticate({}, std::move(identity));
    });

    m_playlist_editor = &m_surface.root().add<PlaylistEditorOverlay>(
        [this](PlaylistDraft draft) { m_playlist_actions.save(std::move(draft)); },
        [this](std::string id) { m_playlist_actions.erase(std::move(id)); }
    );

    // keep the popup outside the scrolling cards so their bounds cannot clip it
    m_context_menu = &m_surface.root().add<MediaContextMenu>();
    m_context_menu->set_size({px(220), fit()});
    m_context_menu->set_hover_close_delay(2.0f);
}

void MusiqApp::apply_fonts() {
    FontRequest fonts;
    const auto& settings = MusiqSettings::instance();

    const auto main_font = settings.main_font();
    const auto fallback_font = settings.fallback_font();

    if (!main_font.empty()) {
        fonts.main = FontSelection::family(main_font);
    }

    if (!fallback_font.empty()) {
        fonts.fallback = FontSelection::family(fallback_font);
    }

    m_surface.set_primary_font(m_runtime.fonts().set("interface", fonts));
    m_surface.set_theme(m_surface.theme());
}

void MusiqApp::build_navigation(Container& content) {
    auto& gradient = content.add<NavigationGradient>();
    m_navigation = &content.add<NavigationBar>(
        gradient, NavigationBarActions{
                      .back =
                          [this] {
                              if (m_history.back()) {
                                  show_page();
                              }
                          },
                      .forward =
                          [this] {
                              if (m_history.forward()) {
                                  show_page();
                              }
                          },
                      .submit_search = [this](std::string query) { open_search(std::move(query)); },
                      .suggest = [this](std::string query) { m_catalog.suggest(std::move(query)); },
                      .sign_in = [this] { sign_in(); },
                      .choose_channel = [this] { choose_channel(); },
                  }
    );

    m_navigation->profile().on_event(EventType::PointerDown, [this](UiEvent& event) {
        if (event.button != PointerButton::Left || !m_channel_picker->visible()) return;

        // consume the press before the native popup dismisses it and the release becomes a new click
        m_channel_picker->close_popup();
        event.prevent_default();
        event.stop_propagation();
    });
}

void MusiqApp::build_pages(Container& content) {
    m_pages = &content.add<Container>("pages", StackDirection::Vertical);
    m_pages->set_size({grow(), grow()});
    m_pages->style().padding_bottom(8.0f);

    m_home = &m_pages->add<HomePage>("home", catalog_actions());
    m_current_page = m_home;
    m_history.visit(*m_home);

    m_search = &m_pages->add<SearchPage>("", catalog_actions(), m_search_filter);
    m_search->set_visible(false);

    m_settings_page = &m_pages->add<SettingsPage>(
        m_runtime.fonts(), [this] { log_out(); },
        [this](int volume) {
            m_player_bar->set_volume(volume);
            m_playback.set_volume(volume);
        },
        [this] { clear_browser_cookies(m_surface); }, [this] { TaskQueue::instance().post([this] { apply_fonts(); }); },
        m_playback.queue(), m_surface.theme().accent_color,
        [this](int color) { TaskQueue::instance().post([this, color] { m_surface.set_theme(MusiqTheme::build(color)); }); }
    );
}

void MusiqApp::build_player() {
    const auto save_volume = [this](int volume) { m_settings_page->set_volume(volume); };
    m_playback.on_volume(save_volume);

    auto& root = m_surface.root();
    m_player_bar = &root.add<PlayerBar>(m_playback, m_media_actions, [this] { m_queue_overlay->show(); }, save_volume);
    m_queue_overlay = &root.add<QueueOverlay>(m_playback, m_media_actions);
}

void MusiqApp::navigate(std::string_view page) {
    if (page == "search") {
        open_page(*m_search);
        m_navigation->focus_search();
    } else if (page == "settings") {
        open_page(*m_settings_page);
    } else {
        open_page(*m_home);
    }
}

void MusiqApp::open_page(OverlayBase& page) {
    m_history.visit(page);
    show_page();
}

void MusiqApp::show_page(PlaylistLoad playlist_load) {
    auto* next = m_history.current();
    auto* playlist = dynamic_cast<PlaylistPage*>(next);
    auto* results = dynamic_cast<ResultsPage*>(next);
    auto* search = dynamic_cast<SearchPage*>(next);

    std::string_view selected = next->id();

    if (playlist) {
        selected = playlist->browse_id();
    } else if (search) {
        selected = "search";
    }

    m_sidebar->select(selected);
    m_navigation->set_title(next == m_settings_page ? "Settings" : "");

    // drop suggestions from the previous query so their late response cannot reopen the popup
    m_catalog.suggest({});

    if (results) {
        results->load(m_catalog, playlist_load == PlaylistLoad::Reload);
    } else if (playlist) {
        playlist->load(m_session.youtube(), playlist_load);
    }

    // keep input and measure state when the same page is shown again
    if (next != m_current_page) {
        m_current_page->set_visible(false);
        next->set_visible(true);
        m_current_page = next;
    }

    update_tracks(*m_current_page);

    // keep dynamic pages in eviction order and leave permanent pages out of the cache
    if (next != m_home && next != m_settings_page && next != m_search) {
        std::erase(m_recent_pages, next);
        m_recent_pages.push_back(next);
    }

    prune_pages();
}

void MusiqApp::remove_page(OverlayBase& page) {
    m_history.discard(page);
    std::erase(m_recent_pages, &page);

    // release the cached view while keeping the playlist metadata and pending actions
    if (const auto* playlist = dynamic_cast<const PlaylistPage*>(&page)) {
        m_playlist_items.at(playlist->browse_id()).view = nullptr;
    }

    if (&page == m_current_page) {
        show_page();
    }

    m_pages->remove(page);
}

void MusiqApp::prune_pages() {
    while (m_recent_pages.size() > MAX_PAGES) {
        remove_page(*m_recent_pages.front());
    }
    m_navigation->set_history_enabled(m_history.can_back(), m_history.can_forward());
}

void MusiqApp::close_playlist(const std::string& id) {
    if (auto* view = find_playlist_view(id)) {
        remove_page(*view);
        m_navigation->set_history_enabled(m_history.can_back(), m_history.can_forward());
    }
}

bool MusiqApp::open_context_menu(ContextMenuItems items, ImVec2 position, bool above) {
    return m_context_menu->open_at(std::move(items), position, above);
}

void MusiqApp::set_playlist_pending(const std::string& id, bool pending) {
    m_sidebar->set_playlist_pending(id, pending);
}

void MusiqApp::open_search(std::string query) {
    // reopen the cached search to keep its results and scroll position
    for (auto* page : m_recent_pages) {
        auto* view = dynamic_cast<SearchPage*>(page);
        if (view && view->query() == query) {
            open_page(*view);
            return;
        }
    }

    open_page(m_pages->add<SearchPage>(std::move(query), catalog_actions(), m_search_filter));
}

void MusiqApp::open_channel(const MusicItem& item) {
    MusicBrowseRequest request{item.endpoint.browse_id, item.endpoint.params};
    // match the full browse request because one channel can have different destinations
    for (auto* page : m_recent_pages) {
        auto* view = dynamic_cast<ChannelPage*>(page);
        if (view && view->request() == request) {
            view->set_avatars(item.thumbnails);
            open_page(*view);
            return;
        }
    }

    auto& view = m_pages->add<ChannelPage>(std::move(request), catalog_actions(), m_session.youtube());
    view.set_avatars(item.thumbnails);
    open_page(view);
}

void MusiqApp::update_catalog() {
    const auto changed = m_catalog.update();
    if (changed.library) {
        m_sidebar->set_playlists(m_catalog.library_playlists(), [this](const MusicItem& item) {
            const auto entry = m_playlist_items.find(item.endpoint.browse_id);
            return entry != m_playlist_items.end() && entry->second.deletion == ItemActionState::Pending;
        });
    }

    if (auto* view = dynamic_cast<ResultsPage*>(m_current_page); view && view->update_results(m_catalog, changed)) {
        update_tracks(*view);
    }

    if (changed.suggestions) {
        m_navigation->set_search_suggestions(m_catalog.suggestions());
    }
}

CatalogActions MusiqApp::catalog_actions() {
    return {m_media_actions, m_playback};
}

PlaylistPage& MusiqApp::playlist_view(const std::string& id) {
    auto& entry = m_playlist_items.at(id);
    if (!entry.view) {
        entry.view = &m_pages->add<PlaylistPage>(
            entry.media, m_playback, m_media_actions,
            [this](const MusicPlaylist& playlist) { m_playlist_editor->show_edit(playlist); },
            [this, id](const std::string& occurrence_id) { return m_playlist_actions.track_pending(id, occurrence_id); }
        );
        entry.view->on_change([this](PlaylistPage& page, PlaylistChange change) {
            m_playlist_actions.page_changed(page, change);
        });
        entry.view->set_recommendation_add_action([this, id](const MusicItem& track) {
            m_playlist_actions.add_recommended_track(id, track);
        });
    }
    return *entry.view;
}

PlaylistPage* MusiqApp::find_playlist_view(const std::string& id) const {
    const auto entry = m_playlist_items.find(id);
    return entry == m_playlist_items.end() ? nullptr : entry->second.view;
}

void MusiqApp::open_playlist(MusicItem item) {
    const auto id = item.endpoint.browse_id;
    auto& entry = m_playlist_items[id];
    if (entry.deletion == ItemActionState::Pending) return;
    entry.media = std::move(item);

    open_page(playlist_view(id));
}

void MusiqApp::show_on_playlist(const std::string& source, const MusicItem& track) {
    const auto item = m_playlist_items.find(source);
    if (item != m_playlist_items.end() && item->second.deletion == ItemActionState::Pending) return;

    const bool already_open = item != m_playlist_items.end() && item->second.view == m_current_page;
    if (!already_open) {
        open_playlist(
            item != m_playlist_items.end() ? item->second.media
                                           : MusicItem{.endpoint = {.browse_id = source, .page_type = "MUSIC_PAGE_TYPE_PLAYLIST"}}
        );
    }

    m_playlist_items.at(source).view->reveal_track(track, ScrollBehavior::Smooth);
}

void MusiqApp::update_playback() {
    if (!m_playback.update()) {
        return;
    }

    m_settings_page->refresh_playback();
    m_player_bar->refresh();
    m_queue_overlay->refresh();

    if (auto* playlist = dynamic_cast<PlaylistPage*>(m_current_page)) {
        playlist->update_playback();
    }
}

void MusiqApp::update_tracks(Node& root) {
    const auto* current = m_playback.queue().current();
    update_track_lists(root, current ? current->media.endpoint.video_id : "");
}

void MusiqApp::update_shortcuts() {
    if (m_loading->visible() || m_channel_picker->native_popup_open() || m_queue_overlay->visible()) return;
    if (ImGui::IsKeyPressed(ImGuiKey_F5, false)) show_page(PlaylistLoad::Reload);
}

void MusiqApp::initialize() {
    m_playback.warm_up();
    restore_session();

    if (!m_session.youtube().user()) {
        navigate("home");
    }

    auto& tasks = TaskQueue::instance();
    auto& thumbnails = ThumbnailCache::instance();
    auto& backend = static_cast<SdlBackend&>(m_surface.backend());
    auto last_activity = SDL_GetTicks();

    while (!m_surface.is_done()) {
        // wait for events after three seconds of inactivity to reduce idle polling
        const int timeout_ms = SDL_GetTicks() - last_activity >= 3000 ? 100 : 0;

        if (backend.process_events(m_surface, timeout_ms)) {
            last_activity = SDL_GetTicks();
        }

        // stop if an event handler closed the surface
        if (m_surface.is_done()) {
            break;
        }

        tasks.drain();
        update_session();

        m_surface.begin_frame();

        // apply input and refresh the visible views
        update_shortcuts();
        update_catalog();
        m_playlist_actions.update();
        update_playback();

        // update cover gradient based on scroll
        m_navigation->update_scroll(m_current_page->scroll(), m_current_page->navigation_scroll_style());

        // update widgets state and layout
        m_surface.update(ImGui::GetIO().DeltaTime);
        m_surface.draw();

        // drop expired thumbnail entries
        thumbnails.collect();
        m_surface.end_frame();
    }

    // discard ui callbacks before destroying the surface
    tasks.clear();
}
