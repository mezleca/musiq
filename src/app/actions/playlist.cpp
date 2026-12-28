#include "playlist.hpp"
#include "app/app.hpp"
#include "app/overlays/playlist-editor.hpp"
#include "app/pages/playlist.hpp"
#include "utils/media.hpp"
#include "utils/log.hpp"
#include "youtube/client.hpp"
#include "youtube/playlist/api.hpp"
#include "app/widgets/menu/feedback.hpp"

#include <algorithm>
#include <memory>
#include <utility>

using namespace ui;
using namespace utils::media;

struct playlistCreation {
    std::string id;
    std::string title;
    bool has_cover = false;
};

void PlaylistActions::reset() {
    m_writes.clear();
    m_refresh_library = false;

    if (!m_to_open.empty()) {
        m_to_open.clear();
        m_app.playlist_editor().finish();
    }

    for (auto& [id, item] : m_playlists) {
        if (item.deletion == ItemActionState::Pending) {
            item.deletion = ItemActionState::Idle;
            m_app.playlist_editor().finish();
        }

        item.track_additions.clear();
        item.track_removals.clear();
        if (item.view) {
            item.view->invalidate();
        }
    }
}

void PlaylistActions::save(PlaylistDraft draft) {
    if (draft.mode == PlaylistEditorMode::Save) {
        create(std::move(draft));
    } else {
        edit(std::move(draft));
    }
}

void PlaylistActions::create(PlaylistDraft&& draft) {
    if (!m_app.youtube_session().user()) {
        m_app.playlist_editor().fail("Sign in to create playlists.");
        return;
    }

    MusicPlaylistCreateRequest request;
    request.title = std::move(draft.title);
    request.description = std::move(draft.description);
    request.privacy = draft.privacy;

    TaskQueue::instance().enqueue(
        [session = m_app.youtube_session(), request = std::move(request),
         cover_path = std::move(draft.cover_path)]() mutable -> YoutubeResult<playlistCreation> {
            const YoutubeMusicClient client(session);
            const YoutubeMusicPlaylists playlists(client);

            auto created = playlists.create(request);
            if (!created) {
                return std::unexpected(std::move(created.error()));
            }

            playlistCreation result{.id = std::move(created->id), .title = std::move(request.title)};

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
        [this, identity = m_app.youtube_session().identity()](TaskOutcome<YoutubeResult<playlistCreation>> outcome) {
            if (identity != m_app.youtube_session().identity()) {
                return;
            }

            auto result = youtube_result(std::move(outcome));
            if (!result) {
                m_app.playlist_editor().fail(result.error().message);
                return;
            }

            MusicItem item;
            item.title = std::move(result->title);
            item.endpoint.browse_id = playlist_browse_id(result->id);
            item.playlist_owned = true;
            m_app.catalog().add_library_playlist(item);

            m_to_open = item.endpoint.browse_id;
            m_playlists[m_to_open].media = std::move(item);
            const auto load = result->has_cover ? PlaylistLoad::NewlyCreatedWithCover : PlaylistLoad::NewlyCreated;
            m_app.playlist_view(m_to_open).load(m_app.youtube_session(), load);
        }
    );
}

void PlaylistActions::edit(PlaylistDraft&& draft) {
    MusicPlaylistUpdateRequest request;
    request.playlist_id = draft.id;
    request.title = std::move(draft.title);
    request.description = std::move(draft.description);
    request.privacy = draft.privacy;

    if (!draft.cover_path.empty()) {
        request.thumbnail_path = std::move(draft.cover_path);
    }

    TaskQueue::instance().enqueue(
        [session = m_app.youtube_session(), request = std::move(request)] {
            const YoutubeMusicClient client(session);
            return YoutubeMusicPlaylists(client).update(request);
        },
        [this, id = std::move(draft.id)](TaskOutcome<YoutubeResult<MusicPlaylistEditResult>> outcome) {
            auto result = youtube_result(std::move(outcome));
            if (!result) {
                m_app.playlist_editor().fail(result.error().message);
                return;
            }

            m_app.catalog().refresh_library();
            m_app.playlist_editor().finish();

            refresh(id);
        }
    );
}

void PlaylistActions::erase(std::string id) {
    const auto& session = m_app.youtube_session();
    if (!session.user()) {
        m_app.playlist_editor().fail("Sign in to delete playlists.");
        return;
    }

    auto browse_id = playlist_browse_id(id);
    auto& state = m_playlists[browse_id].deletion;
    if (state == ItemActionState::Pending) return;

    state = ItemActionState::Pending;
    m_app.set_playlist_pending(browse_id, true);

    TaskQueue::instance().enqueue(
        m_writes,
        [session, id = std::move(id)] {
            const YoutubeMusicClient client(session);
            return YoutubeMusicPlaylists(client).erase(id);
        },
        [this, browse_id = std::move(browse_id)](TaskOutcome<YoutubeResult<void>> outcome) {
            const auto result = youtube_result(std::move(outcome));
            if (!result) {
                m_playlists.at(browse_id).deletion = ItemActionState::Idle;
                m_app.set_playlist_pending(browse_id, false);
                m_app.playlist_editor().fail(result.error().message);
                return;
            }

            m_app.playlist_editor().finish();
            m_app.catalog().remove_playlist(browse_id);
            m_app.close_playlist(browse_id);
            m_playlists.erase(browse_id);
        }
    );
}

void PlaylistActions::set_saved(MusicItem item, bool saved) {
    const auto browse_id = playlist_browse_id(item.endpoint.browse_id);
    item.endpoint.browse_id = browse_id;

    TaskQueue::instance().enqueue(
        [session = m_app.youtube_session(), browse_id, saved] {
            const YoutubeMusicClient client(session);
            const YoutubeMusicPlaylists playlists(client);
            return saved ? playlists.save(browse_id) : playlists.unsave(browse_id);
        },
        [this, item = std::move(item), saved,
         identity = m_app.youtube_session().identity()](TaskOutcome<YoutubeResult<void>> outcome) mutable {
            if (identity != m_app.youtube_session().identity()) return;

            const auto result = youtube_result(std::move(outcome));
            if (!result) {
                const auto& browse_id = item.endpoint.browse_id;
                LOG_WARN("[playlist] could not {} {}: {}", saved ? "save" : "unsave", browse_id, result.error().message);
                if (auto* view = m_app.find_playlist_view(browse_id)) {
                    view->show_action_error(result.error().message);
                }
                return;
            }

            if (saved) {
                m_app.catalog().add_library_playlist(std::move(item));
            } else {
                m_app.catalog().remove_playlist(item.endpoint.browse_id);
            }
        }
    );
}

bool PlaylistActions::open_section_menu(ImVec2 position, const std::function<void()>& create_playlist) {
    ContextMenuItems items;
    items.push_back(menuAction("Create", create_playlist));
    items.push_back(menuAction("Refresh", [this] { m_app.catalog().refresh_library(); }));

    return m_app.open_context_menu(std::move(items), position);
}

void PlaylistActions::append_playlist_actions(ContextMenuItems& items, const MusicItem& item, MediaMenuContext context) {
    if (!m_app.youtube_session().user() || is_liked_music_playlist(item.endpoint.browse_id)) return;

    const auto* view = m_app.find_playlist_view(item.endpoint.browse_id);
    if (view && view->editable()) {
        items.push_back(menuAction("Edit playlist", [this, id = item.endpoint.browse_id] {
            const auto* current = m_app.find_playlist_view(id);
            if (current && current->editable()) {
                m_app.playlist_editor().show_edit(current->playlist());
            }
        }));
    }

    if (is_album(item.endpoint)) return;

    if (context.library_entry) {
        if (item.playlist_owned) {
            items.push_back(menuAction("Delete", [this, item] {
                m_playlists.try_emplace(playlist_browse_id(item.endpoint.browse_id), PlaylistItem{.media = item});
                m_app.playlist_editor().show_delete(item.endpoint.browse_id, item.title);
            }));
        } else {
            items.push_back(menuAction("Remove from library", [this, item] { set_saved(item, false); }));
        }
    } else if (!item.playlist_owned && !item.endpoint.browse_id.empty()) {
        const auto id = playlist_write_id(item.endpoint.browse_id);
        const auto& library = m_app.catalog().library_playlists();
        if (std::ranges::none_of(library, [id](const MusicItem& playlist) {
                return playlist_write_id(playlist.endpoint.browse_id) == id;
            })) {
            items.push_back(menuAction("Add to library", [this, item] { set_saved(item, true); }));
        }
    }
}

static std::shared_ptr<itemActionStatus> track_addition_status(PlaylistItem& entry, const std::string& video_id) {
    std::erase_if(entry.track_additions, [](const auto& action) { return action.second.expired(); });
    auto& state = entry.track_additions[video_id];
    auto status = state.lock();
    if (!status) {
        status = std::make_shared<itemActionStatus>();
        state = status;
    }
    return status;
}

void PlaylistActions::append_track_actions(
    ContextMenuItems& items, const std::shared_ptr<const MusicItem>& track, MediaMenuContext context, TextureHandle check
) {
    const auto& video_id = track->endpoint.video_id;
    ContextMenuItems destinations;

    for (const auto& playlist : m_app.catalog().library_playlists()) {
        if (!playlist.playlist_owned || is_liked_music_playlist(playlist.endpoint.browse_id)) continue;

        auto [destination, inserted] = m_playlists.try_emplace(playlist.endpoint.browse_id);
        auto& entry = destination->second;
        if (inserted) entry.media = playlist;
        if (entry.deletion == ItemActionState::Pending) continue;

        const auto status = track_addition_status(entry, video_id);

        destinations.push_back(
            menuFeedbackAction(playlist.title, check, status, [this, id = playlist.endpoint.browse_id, track, status] {
                add_track(id, *track, status);
            })
        );
    }

    if (!destinations.empty()) {
        items.push_back(ContextMenuItem::submenu("Save to playlist", std::move(destinations)));
    }

    if (!context.playlist_id.empty() && !track->playlist_set_video_id.empty()) {
        MusicPlaylistRemoveRequest::Entry entry{.video_id = video_id, .set_video_id = track->playlist_set_video_id};
        items.push_back(
            menuAction("Remove from playlist", [this, id = std::string(context.playlist_id), entry = std::move(entry)] {
                remove_track(id, entry);
            })
        );
    }
}

void PlaylistActions::add_recommended_track(const std::string& playlist_id, const MusicItem& track) {
    const auto entry = m_playlists.find(playlist_id);
    if (entry == m_playlists.end() || !entry->second.view || !entry->second.view->editable() || !m_app.youtube_session().user() ||
        !is_playable(track)) {
        return;
    }

    add_track(playlist_id, track, track_addition_status(entry->second, track.endpoint.video_id));
}

void PlaylistActions::add_track(std::string playlist_id, MusicItem track, std::shared_ptr<itemActionStatus> status) {
    const auto entry = m_playlists.find(playlist_id);
    if (entry == m_playlists.end() || entry->second.deletion == ItemActionState::Pending ||
        status->state() == ItemActionState::Pending) {
        return;
    }

    MusicPlaylistAddRequest request{.playlist_id = playlist_id, .video_ids = {track.endpoint.video_id}};
    status->set_state(ItemActionState::Pending);
    TaskQueue::instance().enqueue(
        m_writes,
        [session = m_app.youtube_session(), request = std::move(request)] {
            const YoutubeMusicClient client(session);
            return YoutubeMusicPlaylists(client).add(request);
        },
        [this, status = std::move(status), playlist_id = std::move(playlist_id), track = std::move(track),
         identity = m_app.youtube_session().identity()](TaskOutcome<YoutubeResult<MusicPlaylistEditResult>> outcome) mutable {
            const auto result = youtube_result(std::move(outcome));
            if (!result) {
                status->set_state(ItemActionState::Idle);
                LOG_WARN("[playlist] add failed for {}: {}", playlist_id, result.error().message);
                return;
            }

            status->set_state(ItemActionState::Succeeded);
            const auto entry = m_playlists.find(playlist_id);
            if (identity != m_app.youtube_session().identity() || entry == m_playlists.end()) return;

            if (auto* view = entry->second.view) {
                const auto added = std::ranges::find(result->added, track.endpoint.video_id, &MusicPlaylistAddedEntry::video_id);
                track.playlist_set_video_id = added == result->added.end() ? std::string{} : added->set_video_id;
                if (track.playlist_set_video_id.empty() || !view->append_added_track(std::move(track))) {
                    view->load(m_app.youtube_session(), PlaylistLoad::Reload);
                    return;
                }
            }
            refresh_cover(playlist_id);
        }
    );
}

void PlaylistActions::remove_track(std::string playlist_id, MusicPlaylistRemoveRequest::Entry entry) {
    auto browse_id = playlist_browse_id(playlist_id);
    const auto playlist = m_playlists.find(browse_id);
    if (playlist == m_playlists.end() || playlist->second.deletion == ItemActionState::Pending || entry.set_video_id.empty()) {
        return;
    }

    auto occurrence_id = entry.set_video_id;
    if (!playlist->second.track_removals.insert(occurrence_id).second) return;
    if (auto* view = playlist->second.view) {
        view->set_track_pending(entry.set_video_id, true);
    }

    MusicPlaylistRemoveRequest request{.playlist_id = std::move(playlist_id), .entries = {}};
    request.entries.push_back(std::move(entry));
    TaskQueue::instance().enqueue(
        m_writes,
        [session = m_app.youtube_session(), request = std::move(request)] {
            const YoutubeMusicClient client(session);
            return YoutubeMusicPlaylists(client).remove(request);
        },
        [this, browse_id = std::move(browse_id),
         occurrence_id = std::move(occurrence_id)](TaskOutcome<YoutubeResult<MusicPlaylistEditResult>> outcome) {
            const auto playlist = m_playlists.find(browse_id);
            if (playlist == m_playlists.end()) {
                return;
            }

            playlist->second.track_removals.erase(occurrence_id);

            auto* view = playlist->second.view;
            if (view) view->set_track_pending(occurrence_id, false);

            const auto result = youtube_result(std::move(outcome));
            if (!result) {
                if (view) {
                    view->show_action_error(result.error().message);
                }

                return;
            }

            if (view) {
                view->remove_track(occurrence_id);
            }

            refresh_cover(browse_id);
        }
    );
}

void PlaylistActions::refresh_cover(std::string browse_id) {
    TaskQueue::instance().enqueue(
        [session = m_app.youtube_session(), browse_id] {
            const YoutubeMusicClient client(session);
            return YoutubeMusicPlaylists(client).get(browse_id);
        },
        [this, browse_id, identity = m_app.youtube_session().identity()](TaskOutcome<YoutubeResult<MusicPlaylist>> outcome) {
            if (identity != m_app.youtube_session().identity()) return;
            const auto result = youtube_result(std::move(outcome));
            if (result) update_cover(browse_id, result->thumbnails);
        }
    );
}

void PlaylistActions::update_cover(const std::string& browse_id, const std::vector<MusicThumbnail>& thumbnails) {
    if (auto* view = m_app.find_playlist_view(browse_id)) {
        view->update_cover(thumbnails);
    }
    m_app.catalog().update_playlist_cover(browse_id, thumbnails);
    m_app.playlist_editor().update_cover(browse_id, thumbnails);
}

void PlaylistActions::page_changed(PlaylistPage& page, PlaylistChange change) {
    const auto& browse_id = page.browse_id();
    if (change == PlaylistChange::Loaded) {
        update_cover(browse_id, page.playlist().thumbnails);
    } else if (change == PlaylistChange::Missing) {
        m_app.catalog().remove_playlist(browse_id);
        m_refresh_library = true;
    }

    if (browse_id == m_to_open && (change == PlaylistChange::Loaded || change == PlaylistChange::Failed)) {
        m_app.playlist_editor().finish();
        m_to_open.clear();
        if (change == PlaylistChange::Loaded) {
            m_app.open_page(page);
        } else {
            page.invalidate();
        }
    }
}

void PlaylistActions::update() {
    if (std::exchange(m_refresh_library, false)) m_app.catalog().refresh_library();
    if (m_to_open.empty()) return;
    if (auto* view = m_app.find_playlist_view(m_to_open)) view->retry_load();
}

bool PlaylistActions::track_pending(const std::string& playlist_id, const std::string& occurrence_id) const {
    return m_playlists.at(playlist_id).track_removals.contains(occurrence_id);
}

void PlaylistActions::refresh(const std::string& playlist_id) {
    const auto browse_id = playlist_browse_id(playlist_id);
    auto* view = m_app.find_playlist_view(browse_id);

    if (!view) {
        return;
    }

    if (m_app.is_current_page(*view)) {
        view->load(m_app.youtube_session(), PlaylistLoad::Reload);
    } else {
        view->invalidate();
    }
}
