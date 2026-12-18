#include "app.hpp"
#include "../utils/media.hpp"
#include "../utils/log.hpp"
#include "../utils/path.hpp"
#include "../youtube/client.hpp"
#include "../youtube/playlists.hpp"

#include <algorithm>
#include <memory>
#include <utility>
#include <arbor/resources/texture-registry.hpp>
#include <arbor/widgets/text.hpp>

using namespace ui;
using namespace utils::media;

class playlistDestinationLabel final : public TextWidget {
public:
    using TextWidget::TextWidget;

private:
    void apply_theme_defaults(const Theme&) override {}
};

class PlaylistDestinationWidget final : public Widget {
public:
    PlaylistDestinationWidget(std::string title, TextureHandle check, std::shared_ptr<ItemActionState> status)
        : Widget({}, StackDirection::Horizontal, "PlaylistDestination", InputMode::None), m_status(std::move(status)) {
        set_size({grow(), grow()});
        m_label = &add<playlistDestinationLabel>(std::move(title));
        m_label->set_size({grow(), grow()});
        m_label->set_alignment(Anchor::CenterLeft);
        m_label->set_overflow(TextOverflow::Ellipsis);
        m_label->set_input_mode(InputMode::None);

        m_feedback = &add<ItemActionFeedback>(std::move(check));
    }

private:
    void on_update(float) override {
        const auto& menu = static_cast<const ContextMenuWidget&>(*parent()->parent());
        if (!menu.is_open()) {
            if (*m_status == ItemActionState::Succeeded) *m_status = ItemActionState::Idle;
            if (m_displayed != ItemActionState::Idle) {
                m_displayed = ItemActionState::Idle;
                animator().cancel();
                parent()->set_enabled(true);
                m_label->set_opacity(1.0f, {0.0f});
                m_feedback->set_state(ItemActionState::Idle, 0.0f);
            }
            return;
        }

        if (m_displayed == *m_status) return;
        m_displayed = *m_status;
        const bool idle = m_displayed == ItemActionState::Idle;
        parent()->set_enabled(idle);
        m_label->set_opacity(idle ? 1.0f : 0.0f, {0.15f});
        m_feedback->set_state(m_displayed);
        if (m_displayed == ItemActionState::Succeeded) {
            animator().animate().delay(1.5f).end([status = m_status] {
                if (*status == ItemActionState::Succeeded) *status = ItemActionState::Idle;
            });
        }
    }

    std::shared_ptr<ItemActionState> m_status;
    TextWidget* m_label = nullptr;
    ItemActionFeedback* m_feedback = nullptr;
    ItemActionState m_displayed = ItemActionState::Idle;
};

struct PlaylistCreation {
    std::string id;
    std::string title;
    bool has_cover = false;
};

void MusiqApp::save_playlist(PlaylistDraft draft) {
    if (draft.mode == PlaylistEditorMode::Save) {
        create_playlist(std::move(draft));
    } else {
        edit_playlist(std::move(draft));
    }
}

void MusiqApp::create_playlist(PlaylistDraft&& draft) {
    if (!m_session.youtube().user()) {
        m_playlist_editor->fail("Sign in to create playlists.");
        return;
    }

    MusicPlaylistCreateRequest request;
    request.title = std::move(draft.title);
    request.description = std::move(draft.description);
    request.privacy = draft.privacy;

    m_tasks.enqueue(
        [session = m_session.youtube(), request = std::move(request),
         cover_path = std::move(draft.cover_path)]() mutable -> YoutubeResult<PlaylistCreation> {
            const YoutubeMusicClient client(session);
            const YoutubeMusicPlaylists playlists(client);
            auto created = playlists.create(request);
            if (!created) return std::unexpected(std::move(created.error()));

            PlaylistCreation result{.id = std::move(created->id), .title = std::move(request.title)};

            // attach the cover before opening the page so creation does not trigger two loads
            if (!cover_path.empty()) {
                MusicPlaylistUpdateRequest cover_request;
                cover_request.playlist_id = result.id;
                cover_request.thumbnail_path = cover_path;
                const auto cover = playlists.update(cover_request);
                if (!cover) {
                    LOG_WARN("[playlist] cover upload failed for {}: {}", result.id, cover.error().message);
                }
                result.has_cover = cover.has_value();
            }
            return result;
        },
        [this, identity = m_session.youtube().identity()](TaskOutcome<YoutubeResult<PlaylistCreation>> outcome) {
            if (identity != m_session.youtube().identity()) return;

            auto result = youtube_result(std::move(outcome));
            if (!result) {
                m_playlist_editor->fail(result.error().message);
                return;
            }

            MusicItem item;
            item.title = std::move(result->title);
            item.endpoint.browse_id = playlist_browse_id(result->id);
            item.playlist_owned = true;
            m_catalog.add_library_playlist(item);

            m_playlist_to_open = item.endpoint.browse_id;
            m_playlist_items[m_playlist_to_open].media = std::move(item);
            const auto load = result->has_cover ? PlaylistLoad::NewlyCreatedWithCover : PlaylistLoad::NewlyCreated;
            playlist_view(m_playlist_to_open).load(m_session.youtube(), load);
        }
    );
}

void MusiqApp::edit_playlist(PlaylistDraft&& draft) {
    MusicPlaylistUpdateRequest request;
    request.playlist_id = draft.id;
    request.title = std::move(draft.title);
    request.description = std::move(draft.description);
    request.privacy = draft.privacy;

    if (!draft.cover_path.empty()) {
        request.thumbnail_path = std::move(draft.cover_path);
    }

    m_tasks.enqueue(
        [session = m_session.youtube(), request = std::move(request)] {
            const YoutubeMusicClient client(session);
            return YoutubeMusicPlaylists(client).update(request);
        },
        [this, id = std::move(draft.id)](TaskOutcome<YoutubeResult<MusicPlaylistEditResult>> outcome) {
            auto result = youtube_result(std::move(outcome));
            if (!result) {
                m_playlist_editor->fail(result.error().message);
                return;
            }

            m_catalog.refresh_library();
            m_playlist_editor->finish();

            refresh_playlist(id);
        }
    );
}

void MusiqApp::delete_playlist(std::string id) {
    const auto& session = m_session.youtube();
    if (!session.user()) {
        m_playlist_editor->fail("Sign in to delete playlists.");
        return;
    }

    auto browse_id = playlist_browse_id(id);
    auto& state = m_playlist_items[browse_id].deletion;
    if (state == ItemActionState::Pending) return;

    state = ItemActionState::Pending;
    m_sidebar->set_playlist_pending(browse_id, true);

    m_tasks.enqueue(
        m_playlist_writes,
        [session, id = std::move(id)] {
            const YoutubeMusicClient client(session);
            return YoutubeMusicPlaylists(client).erase(id);
        },
        [this, browse_id = std::move(browse_id)](TaskOutcome<YoutubeResult<void>> outcome) {
            const auto result = youtube_result(std::move(outcome));
            if (!result) {
                m_playlist_items.at(browse_id).deletion = ItemActionState::Idle;
                m_sidebar->set_playlist_pending(browse_id, false);
                m_playlist_editor->fail(result.error().message);
                return;
            }

            m_playlist_editor->finish();
            m_catalog.remove_playlist(browse_id);

            if (auto* view = find_playlist_view(browse_id)) {
                remove_page(*view);
                m_navigation->set_history_enabled(m_history.can_back(), m_history.can_forward());
            }

            m_playlist_items.erase(browse_id);
        }
    );
}

void MusiqApp::set_playlist_saved(MusicItem item, bool saved) {
    const auto browse_id = playlist_browse_id(item.endpoint.browse_id);
    item.endpoint.browse_id = browse_id;

    m_tasks.enqueue(
        [session = m_session.youtube(), browse_id, saved] {
            const YoutubeMusicClient client(session);
            const YoutubeMusicPlaylists playlists(client);
            return saved ? playlists.save(browse_id) : playlists.unsave(browse_id);
        },
        [this, item = std::move(item), saved,
         identity = m_session.youtube().identity()](TaskOutcome<YoutubeResult<void>> outcome) mutable {
            if (identity != m_session.youtube().identity()) return;

            const auto result = youtube_result(std::move(outcome));
            if (!result) {
                const auto& browse_id = item.endpoint.browse_id;
                LOG_WARN("[playlist] could not {} {}: {}", saved ? "save" : "unsave", browse_id, result.error().message);
                if (auto* view = find_playlist_view(browse_id)) {
                    view->show_action_error(result.error().message);
                }
                return;
            }

            if (saved) {
                m_catalog.add_library_playlist(std::move(item));
            } else {
                m_catalog.remove_playlist(item.endpoint.browse_id);
            }
        }
    );
}

bool MusiqApp::open_playlist_section_menu(ImVec2 position, const std::function<void()>& create_playlist) {
    ContextMenuItems items;
    add_menu_action(items, "Create", create_playlist);
    add_menu_action(items, "Refresh", [this] { m_catalog.refresh_library(); });

    return m_context_menu->open_at(std::move(items), position);
}

ContextMenuItems MusiqApp::media_menu(const MusicItem& item, MediaMenuContext context) {
    ContextMenuItems items;
    const bool signed_in = m_session.youtube().user().has_value();

    if (is_playlist_destination(item.endpoint)) {
        const bool album = is_album(item.endpoint);
        add_menu_action(items, "Open", [this, item] { m_media_actions.open(item); });
        if (!signed_in || is_liked_music_playlist(item.endpoint.browse_id)) return items;

        const auto* view = find_playlist_view(item.endpoint.browse_id);
        if (view && view->editable()) {
            add_menu_action(items, "Edit playlist", [this, id = item.endpoint.browse_id] {
                const auto* current = find_playlist_view(id);
                if (current && current->editable()) {
                    m_playlist_editor->show_edit(current->playlist());
                }
            });
        }

        if (context.library_entry && !album) {
            if (item.playlist_owned) {
                add_menu_action(items, "Delete", [this, item] {
                    m_playlist_items.try_emplace(playlist_browse_id(item.endpoint.browse_id), PlaylistItem{.media = item});
                    m_playlist_editor->show_delete(item.endpoint.browse_id, item.title);
                });
            } else {
                add_menu_action(items, "Remove from library", [this, item] { set_playlist_saved(item, false); });
            }
        } else if (!album && !item.playlist_owned && !item.endpoint.browse_id.empty()) {
            const auto id = playlist_write_id(item.endpoint.browse_id);
            const auto& library = m_catalog.library_playlists();
            if (std::ranges::none_of(library, [id](const MusicItem& playlist) {
                    return playlist_write_id(playlist.endpoint.browse_id) == id;
                })) {
                add_menu_action(items, "Add to library", [this, item] { set_playlist_saved(item, true); });
            }
        }

        return items;
    }

    if (!is_playable(item)) {
        return items;
    }

    const auto& video_id = item.endpoint.video_id;
    const bool queued =
        context.queue_entry_id != 0 || std::ranges::any_of(m_playback.queue().entries(), [&video_id](const QueueEntry& entry) {
            return entry.media.endpoint.video_id == video_id;
        });
    if (!queued) {
        const auto track = std::make_shared<MusicItem>(item);
        add_menu_action(items, "Play next", [this, track] { m_playback.queue().play_next(*track); });
        add_menu_action(items, "Add to queue", [this, track] { m_playback.queue().append(*track); });
    } else if (context.queue_entry_id != 0) {
        add_menu_action(items, "Remove from queue", [this, id = context.queue_entry_id] { m_playback.remove(id); });
    }

    if (const auto* release = media_album(item)) {
        MusicItem album;
        album.title = release->text;
        album.endpoint = release->endpoint;
        add_menu_action(items, "Open album", [this, album = std::move(album)] { m_media_actions.open(album); });
    }

    if (context.active_track) {
        const auto* current = m_playback.queue().current();
        if (current && !current->playlist_source.empty()) {
            add_menu_action(items, "Show on playlist", [this, source = current->playlist_source, track = item] {
                show_on_playlist(source, track);
            });
        }
    }

    if (!signed_in) {
        return items;
    }

    ContextMenuItems destinations;
    const auto check = m_runtime.textures().acquire("icons/check.svg", utils::path::from_resources("icons/check.svg"));
    const auto track = std::make_shared<MusicItem>(item);
    for (const auto& playlist : m_catalog.library_playlists()) {
        if (!playlist.playlist_owned || is_liked_music_playlist(playlist.endpoint.browse_id)) continue;

        auto& entry = m_playlist_items.try_emplace(playlist.endpoint.browse_id, PlaylistItem{.media = playlist}).first->second;
        if (entry.deletion == ItemActionState::Pending) continue;

        std::erase_if(entry.track_actions, [](const auto& action) { return action.second.expired(); });
        auto& state = entry.track_actions[{video_id, {}}];
        auto status = state.lock();
        if (!status) {
            status = std::make_shared<ItemActionState>(ItemActionState::Idle);
            state = status;
        }

        auto destination =
            ContextMenuItem::action(playlist.title, [this, id = playlist.endpoint.browse_id, track, status](ContextMenuWidget&) {
                add_playlist_track(id, *track, status);
            });
        destination.close_on_activate = false;
        destination.build_content = [title = playlist.title, check, status](Widget& row) {
            row.add<PlaylistDestinationWidget>(title, check, status);
        };
        destinations.push_back(std::move(destination));
    }
    if (!destinations.empty()) {
        items.push_back(ContextMenuItem::submenu("Add to playlist", std::move(destinations)));
    }

    if (!context.playlist_id.empty() && !item.playlist_set_video_id.empty()) {
        MusicPlaylistRemoveRequest::Entry entry{.video_id = video_id, .set_video_id = item.playlist_set_video_id};
        add_menu_action(items, "Remove from playlist", [this, id = std::string(context.playlist_id), entry = std::move(entry)] {
            remove_playlist_track(id, entry);
        });
    }

    return items;
}

void MusiqApp::add_playlist_track(std::string playlist_id, MusicItem track, std::shared_ptr<ItemActionState> status) {
    const auto entry = m_playlist_items.find(playlist_id);
    if (entry == m_playlist_items.end() || entry->second.deletion == ItemActionState::Pending || *status != ItemActionState::Idle)
        return;

    *status = ItemActionState::Pending;
    MusicPlaylistAddRequest request{.playlist_id = playlist_id, .video_ids = {track.endpoint.video_id}};

    m_tasks.enqueue(
        m_playlist_writes,
        [session = m_session.youtube(), request = std::move(request)] {
            const YoutubeMusicClient client(session);
            return YoutubeMusicPlaylists(client).add(request);
        },
        [this, status = std::move(status), playlist_id = std::move(playlist_id), track = std::move(track),
         identity = m_session.youtube().identity()](TaskOutcome<YoutubeResult<MusicPlaylistEditResult>> outcome) mutable {
            const auto result = youtube_result(std::move(outcome));
            if (!result) {
                *status = ItemActionState::Idle;
                LOG_WARN("[playlist] add failed for {}: {}", playlist_id, result.error().message);
                return;
            }

            *status = ItemActionState::Succeeded;
            const auto entry = m_playlist_items.find(playlist_id);
            if (identity != m_session.youtube().identity() || entry == m_playlist_items.end()) return;

            if (auto* view = entry->second.view) {
                const auto added = std::ranges::find(result->added, track.endpoint.video_id, &MusicPlaylistAddedEntry::video_id);
                track.playlist_set_video_id = added == result->added.end() ? std::string{} : added->set_video_id;
                if (track.playlist_set_video_id.empty() || !view->append_added_track(std::move(track))) {
                    view->load(m_session.youtube(), PlaylistLoad::Reload);
                    return;
                }
            }
            refresh_playlist_cover(playlist_id);
        }
    );
}

void MusiqApp::remove_playlist_track(std::string playlist_id, MusicPlaylistRemoveRequest::Entry entry) {
    auto browse_id = playlist_browse_id(playlist_id);
    const auto playlist = m_playlist_items.find(browse_id);
    if (playlist == m_playlist_items.end() || playlist->second.deletion == ItemActionState::Pending ||
        entry.set_video_id.empty()) {
        return;
    }

    auto key = std::pair{entry.video_id, entry.set_video_id};
    auto& action = playlist->second.track_actions[key];
    if (!action.expired()) return;

    auto status = std::make_shared<ItemActionState>(ItemActionState::Pending);
    action = status;

    MusicPlaylistRemoveRequest request{.playlist_id = std::move(playlist_id), .entries = {}};
    request.entries.push_back(std::move(entry));
    m_tasks.enqueue(
        m_playlist_writes,
        [session = m_session.youtube(), request = std::move(request)] {
            const YoutubeMusicClient client(session);
            return YoutubeMusicPlaylists(client).remove(request);
        },
        [this, browse_id = std::move(browse_id), key = std::move(key),
         status = std::move(status)](TaskOutcome<YoutubeResult<MusicPlaylistEditResult>> outcome) {
            *status = ItemActionState::Idle;

            const auto playlist = m_playlist_items.find(browse_id);
            if (playlist == m_playlist_items.end()) {
                return;
            }

            playlist->second.track_actions.erase(key);

            auto* view = playlist->second.view;
            const auto result = youtube_result(std::move(outcome));
            if (!result) {
                if (view) {
                    view->show_action_error(result.error().message);
                }

                return;
            }

            if (view) {
                view->remove_track(key.second);
            }

            refresh_playlist_cover(browse_id);
        }
    );
}

void MusiqApp::refresh_playlist_cover(std::string browse_id) {
    m_tasks.enqueue(
        [session = m_session.youtube(), browse_id] {
            const YoutubeMusicClient client(session);
            return YoutubeMusicPlaylists(client).get(browse_id);
        },
        [this, browse_id, identity = m_session.youtube().identity()](TaskOutcome<YoutubeResult<MusicPlaylist>> outcome) {
            if (identity != m_session.youtube().identity()) return;
            const auto result = youtube_result(std::move(outcome));
            if (result) update_playlist_cover(browse_id, result->thumbnails);
        }
    );
}

void MusiqApp::update_playlist_cover(const std::string& browse_id, const std::vector<MusicThumbnail>& thumbnails) {
    if (auto* view = find_playlist_view(browse_id)) {
        view->update_cover(thumbnails);
    }
    m_catalog.update_playlist_cover(browse_id, thumbnails);
    m_playlist_editor->update_cover(browse_id, thumbnails);
}

void MusiqApp::update_playlists() {
    bool refresh_library = false;
    PlaylistPage* ready_playlist = nullptr;

    for (const auto& page : m_pages->children()) {
        auto* view = dynamic_cast<PlaylistPage*>(page.get());
        if (!view || view->removal_pending()) {
            continue;
        }

        const auto& browse_id = view->browse_id();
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
                ready_playlist = view;
            } else {
                view->invalidate();
            }
        }
    }

    if (ready_playlist) {
        open_page(*ready_playlist);
    }

    if (refresh_library) {
        m_catalog.refresh_library();
    }
}

void MusiqApp::refresh_playlist(const std::string& playlist_id) {
    const auto browse_id = playlist_browse_id(playlist_id);
    auto* view = find_playlist_view(browse_id);
    if (!view) {
        return;
    }

    if (view == m_current_page) {
        view->load(m_session.youtube(), PlaylistLoad::Reload);
    } else {
        view->invalidate();
    }
}
