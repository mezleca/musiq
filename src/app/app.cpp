#include "app.hpp"
#include "theme.hpp"
#include "widgets/text.hpp"
#include "../utils/media.hpp"
#include "../database/cache.hpp"
#include "../database/settings.hpp"
#include "../utils/json.hpp"
#include "../utils/log.hpp"
#include "login.hpp"

#include <SDL3/SDL_timer.h>
#include <arbor/backends/opengl/texture-loader.hpp>
#include <arbor/backends/sdl/backend.hpp>
#include <arbor/layout/container.hpp>
#include <algorithm>
#include <cstdlib>
#include <memory>
#include <optional>
#include <utility>

static constexpr size_t MAX_PAGES = 8;

using namespace ui;
using namespace utils::media;

static RuntimeConfig make_runtime_config() {
    return {
        .performance_directory = {},
        .texture_loader = std::make_unique<OpenGLTextureLoader>(),
        .texture_cache = {.cpu_budget_bytes = 24 * 1024 * 1024, .gpu_budget_bytes = 128 * 1024 * 1024},
    };
}

static SurfaceConfig make_surface_config(SDL_Window* window, SDL_GLContext context) {
    const auto* debugger = std::getenv("MUSIQ_ENABLE_DEBUGGER");
    bool enable_debugger = debugger && std::string_view(debugger) == "1";
    return {
        .backend = std::make_unique<SdlBackend>(window, context),
        .enable_debugger = enable_debugger,
        .file_dialog_backend = nullptr,
    };
}

MusiqApp::MusiqApp(SDL_Window* window, SDL_GLContext context)
    : m_playback(m_player), m_runtime(make_runtime_config()), m_surface(m_runtime, make_surface_config(window, context)) {
    m_surface.set_theme(MusiqTheme::build(MusiqSettings::instance().accent_color()));
    m_surface.set_scale(MusiqSettings::instance().interface_scale());
    apply_fonts();

    auto& main = m_surface.root().add<Container>("main", StackDirection::Horizontal);
    main.set_size({grow(), grow()});

    const auto create_playlist = [this] { m_playlist_editor->show_create(); };
    m_sidebar = &main.add<SideBarOverlay>(
        m_thumbnails, m_media_actions, m_media_actions, [this](std::string_view option) { navigate(option); }, create_playlist,
        [this, create_playlist](ImVec2 position) { return open_playlist_section_menu(position, create_playlist); }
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
    m_channel_picker = &m_surface.root().add<ChannelPickerOverlay>(*m_profile, [this](std::string identity) {
        // channel selection reuses the credentials already owned by the authenticated session
        authenticate({}, std::move(identity));
    });

    m_playlist_editor = &m_surface.root().add<PlaylistEditorOverlay>(
        m_thumbnails, [this](PlaylistDraft draft) { save_playlist(std::move(draft)); },
        [this](std::string id) { delete_playlist(std::move(id)); }
    );

    // keep the popup outside the scrolling cards so their bounds cannot clip it
    m_context_menu = &m_surface.root().add<MediaContextMenu>();
    m_context_menu->set_size({px(220), fit()});
    m_context_menu->set_hover_close_delay(2.0f);
}

void MusiqApp::apply_fonts() {
    FontRequest fonts;
    auto& settings = MusiqSettings::instance();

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
    m_navigation = &content.add<NavigationBar>(gradient, NavigationBarActions{
        .back = [this] {
            if (m_history.back()) {
                show_page();
            }
        },
        .forward = [this] {
            if (m_history.forward()) {
                show_page();
            }
        },
        .submit_search = [this](std::string query) { submit_search(std::move(query)); },
        .suggest = [this](std::string query) { m_catalog.suggest(std::move(query)); },
        .sign_in = [this] { sign_in(); },
        .choose_channel = [this] { choose_channel(); },
    });

    m_profile = &m_navigation->profile();
    m_profile->on_event(EventType::PointerDown, [this](UiEvent& event) {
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

    m_home = &m_pages->add<CatalogResultsWidget>("home", m_thumbnails, catalog_actions(), CatalogLayout::Home);
    m_current_page = m_home;
    m_channel = &m_pages->add<CatalogResultsWidget>("channel", m_thumbnails, catalog_actions(), CatalogLayout::Channel);
    m_channel->set_visible(false);

    m_settings_overlay = &m_pages->add<SettingsOverlay>(
        m_runtime.fonts(), [this] { log_out(); },
        [this](int volume) {
            m_player_bar->set_volume(volume);
            m_player.set_volume(volume);
        },
        [this] { clear_browser_cookies(m_surface); }, [this] { m_tasks.post([this] { apply_fonts(); }); }, m_playback.queue(),
        m_surface.theme().accent_color,
        [this](int color) { m_tasks.post([this, color] { m_surface.set_theme(MusiqTheme::build(color)); }); }
    );
}

void MusiqApp::build_player() {
    m_playback.on_volume([this](int volume) { m_settings_overlay->set_volume(volume); });

    auto& player = m_surface.root().add<Container>("player", StackDirection::Vertical);
    player.set_size({grow(), fit()});
    m_player_bar = &player.add<PlayerBarOverlay>(
        m_thumbnails, m_player, m_playback, [this](int volume) { m_settings_overlay->set_volume(volume); }, m_media_actions,
        m_media_actions
    );

    // keep the floating control outside the player bar's border clip
    player.add<QueueButtonWidget>().on_event(EventType::Click, [this](UiEvent& event) {
        m_queue_overlay->show();
        event.stop_propagation();
    });

    m_queue_overlay = &m_surface.root().add<QueueOverlay>(m_playback, m_thumbnails, m_media_actions, m_media_actions);
}

void MusiqApp::navigate(std::string_view page) {
    m_history.visit({std::string(page), page == "search" ? m_catalog.search_query() : std::string{}});
    show_page();
}

void MusiqApp::show_page(PlaylistLoad playlist_load) {
    const auto& route = m_history.current();
    m_sidebar->select(route.page == "playlist" ? route.query : route.page);
    m_navigation->set_history_enabled(m_history.can_back(), m_history.can_forward());

    const bool settings_open = route.page == "settings";
    m_navigation->show_page(settings_open ? "Settings" : "", route.page == "search" ? route.query : std::string{});
    m_catalog.suggest({});

    NavigationPage* next = nullptr;
    if (route.page == "home") {
        m_catalog.home(playlist_load == PlaylistLoad::Reload);
        m_home->show(m_catalog.home_state());
        next = m_home;
    } else if (route.page == "search") {
        m_catalog.search(route.query, playlist_load == PlaylistLoad::Reload);
        auto [entry, created] = m_searches.try_emplace(route.query, nullptr);
        if (created) {
            entry->second = &m_pages->add<CatalogResultsWidget>("search-" + route.query, m_thumbnails, catalog_actions());
        }

        entry->second->show(m_catalog.search_state());
        next = entry->second;
    } else if (route.page == "channel") {
        m_catalog.channel({route.query, route.params}, playlist_load == PlaylistLoad::Reload);
        m_channel->show_channel(m_catalog);
        next = m_channel;
    } else if (route.page == "playlist") {
        auto& view = playlist_view(route.query);
        view.load(m_session.youtube(), playlist_load);
        next = &view;
    } else {
        next = m_settings_overlay;
    }

    // keep input and measure state when the same page is shown again
    if (next != m_current_page) {
        m_current_page->set_visible(false);
        next->set_visible(true);
        m_current_page = next;
    }

    update_tracks(*m_current_page);

    if (route.page == "search" || route.page == "playlist") {
        std::erase(m_page_order, route);
        m_page_order.push_back(route);
    }
    prune_pages();
}

void MusiqApp::prune_pages() {
    while (m_page_order.size() > MAX_PAGES) {
        const NavigationRoute oldest = std::move(m_page_order.front());
        m_page_order.erase(m_page_order.begin());
        if (oldest.page == "search") {
            m_pages->remove(*m_searches.at(oldest.query));
            m_searches.erase(oldest.query);
        } else {
            // history keeps playlist ids, so recreating an evicted view still needs its source item
            m_pages->remove(*m_playlists.at(oldest.query));
            m_playlists.erase(oldest.query);
        }
    }
}

void MusiqApp::submit_search(std::string query) {
    m_history.visit({"search", std::move(query)});
    show_page();
}

void MusiqApp::update_catalog() {
    const auto changed = m_catalog.update();
    if (changed.library) {
        m_sidebar->set_playlists(m_catalog.library_playlists(), [this](const MusicItem& item) {
            const auto entry = m_playlist_items.find(item.endpoint.browse_id);
            return entry != m_playlist_items.end() && entry->second.deletion == ItemActionState::Pending;
        });
    }

    if (changed.home && m_current_page == m_home) {
        m_home->show(m_catalog.home_state());
        update_tracks(*m_home);
    }

    if (!changed.home && m_current_page == m_home && m_home->near_bottom() && m_catalog.more_home()) {
        m_home->show(m_catalog.home_state());
    }

    if (changed.search && m_history.current().page == "search") {
        auto& view = *m_searches.at(m_history.current().query);
        view.show(m_catalog.search_state());
        update_tracks(view);
    }

    if (m_current_page == m_channel) {
        if (changed.channel) {
            m_channel->show_channel(m_catalog);
            update_tracks(*m_channel);
        } else if (m_channel->near_bottom() && m_catalog.more_channel_section()) {
            m_channel->show_channel(m_catalog);
        }
    }

    if (changed.suggestions) {
        m_navigation->set_search_suggestions(m_catalog.suggestions());
    }
}

CatalogActions MusiqApp::catalog_actions() {
    return {m_media_actions, m_media_actions, m_playback};
}

PlaylistOverlay& MusiqApp::playlist_view(const std::string& id) {
    auto [entry, created] = m_playlists.try_emplace(id, nullptr);
    if (created) {
        entry->second = &m_pages->add<PlaylistOverlay>(
            m_playlist_items.at(id).media, m_thumbnails, m_playback, m_media_actions,
            [this](const MusicPlaylist& playlist) { m_playlist_editor->show_edit(playlist); }, m_media_actions,
            [this, id](const std::string& video_id, const std::string& occurrence_id) {
                if (occurrence_id.empty()) return false;

                const auto& actions = m_playlist_items.at(id).track_actions;
                const auto action = actions.find({video_id, occurrence_id});
                const auto state = action == actions.end() ? nullptr : action->second.lock();
                return state && *state == ItemActionState::Pending;
            }
        );
    }
    return *entry->second;
}

void MusiqApp::open_playlist(MusicItem item) {
    const auto id = item.endpoint.browse_id;
    auto& entry = m_playlist_items[id];
    if (entry.deletion == ItemActionState::Pending) return;
    entry.media = std::move(item);

    m_history.visit({"playlist", id});
    show_page();
}

void MusiqApp::show_on_playlist(const std::string& source, const MusicItem& track) {
    const auto item = m_playlist_items.find(source);
    if (item != m_playlist_items.end() && item->second.deletion == ItemActionState::Pending) return;

    const auto view = m_playlists.find(source);
    const bool already_open = view != m_playlists.end() && view->second == m_current_page;
    if (!already_open) {
        open_playlist(
            item != m_playlist_items.end() ? item->second.media
                                           : MusicItem{.endpoint = {.browse_id = source, .page_type = "MUSIC_PAGE_TYPE_PLAYLIST"}}
        );
    }

    m_playlists.at(source)->reveal_track(track, ScrollBehavior::Smooth);
}

void MusiqApp::update_playback() {
    bool refresh_library = false;
    std::string ready_playlist;

    for (const auto& [browse_id, view] : m_playlists) {
        const auto change = view->poll();
        if (change == PlaylistChange::Loaded) {
            update_playlist_cover(browse_id, view->playlist().thumbnails);
        } else if (change == PlaylistChange::Missing) {
            m_catalog.remove_playlist(browse_id);
            refresh_library = true;
        }

        if (browse_id == m_playlist_to_open && (change == PlaylistChange::Loaded || change == PlaylistChange::Failed)) {
            m_playlist_editor->finish();
            m_playlist_to_open.clear();
            if (change == PlaylistChange::Loaded) {
                ready_playlist = browse_id;
            } else {
                view->invalidate();
            }
        }
    }

    if (!ready_playlist.empty()) {
        m_history.visit({"playlist", std::move(ready_playlist)});
        show_page();
    }

    if (refresh_library) {
        m_catalog.refresh_library();
    }

    const bool changed = m_playback.update();
    if (!changed) {
        return;
    }

    m_settings_overlay->refresh_playback();
    m_player_bar->refresh();
    m_queue_overlay->refresh();

    if (auto* playlist = dynamic_cast<PlaylistOverlay*>(m_current_page)) {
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
    auto& cache = MusiqCache::instance();

    const auto token = cache.get("auth.session");
    if (!token.empty()) {
        const auto saved = json::parse(token, nullptr, false);
        if (m_session.restore(saved)) {
            update_profile();
            m_session.refresh([this](SessionAction action, YoutubeResult<void> result) {
                session_changed(action, std::move(result));
            });
            load_avatar();
            LOG_INFO("[login] restored cached session");
        } else {
            cache.erase_prefix("auth.");
        }
    }

    if (!m_session.youtube().user()) {
        navigate("home");
    }

    auto& backend = static_cast<SdlBackend&>(m_surface.backend());
    auto last_activity = SDL_GetTicks();

    while (!m_surface.is_done()) {
        const int timeout_ms = SDL_GetTicks() - last_activity >= 2000 ? 100 : 0;

        if (backend.process_events(m_surface, timeout_ms)) {
            last_activity = SDL_GetTicks();
        }

        // event handlers can close the surface before the next frame starts
        if (m_surface.is_done()) {
            break;
        }
        
        m_tasks.drain();
        update_session();

        m_surface.begin_frame();
        {
            update_shortcuts();
            update_catalog();
            update_playback();
            m_navigation->update_scroll(m_current_page->scroll(), m_current_page->navigation_scroll_style());

            m_surface.update(ImGui::GetIO().DeltaTime);
            m_surface.draw();

            m_thumbnails.collect();
        }
        m_surface.end_frame();
    }

    // discard ui callbacks before the surface and its widgets are destroyed
    m_tasks.clear();
}
