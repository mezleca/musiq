#include "media.hpp"
#include "app/app.hpp"
#include "utils/log.hpp"
#include "utils/media.hpp"
#include "utils/path.hpp"
#include "youtube/client.hpp"
#include "youtube/playlist/api.hpp"
#include "app/widgets/menu/feedback.hpp"

#include <algorithm>
#include <memory>
#include <set>
#include <utility>
#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_error.h>
#include <arbor/resources/texture-registry.hpp>

using namespace ui;
using namespace utils::media;

bool MediaActions::supports(const MusicEndpoint& endpoint) const {
    return !endpoint.browse_id.empty() && (is_playlist_destination(endpoint) || is_channel(endpoint));
}

void MediaActions::open(const MusicItem& item) {
    const auto& endpoint = item.endpoint;
    if (endpoint.browse_id.empty()) return;

    if (is_playlist_destination(endpoint)) {
        m_app.open_playlist(item);
    } else if (is_channel(endpoint)) {
        m_app.open_channel(item);
    }
}

bool MediaActions::open_media_menu(const MusicItem& item, MediaMenuContext context, ImVec2 position) {
    ContextMenuItems items;
    if (is_playlist_destination(item.endpoint)) {
        items.push_back(menuAction("Open", [this, item] { open(item); }));
        m_app.playlist_actions().append_playlist_actions(items, item, context);
    } else {
        items = track_menu(item, context);
    }

    return m_app.open_context_menu(std::move(items), position, context.active_track);
}

static void append_queue_actions(
    ContextMenuItems& items, PlaybackController& playback, const std::shared_ptr<const MusicItem>& track, std::uint64_t entry_id
) {
    if (entry_id != 0) {
        items.push_back(menuAction("Remove from queue", [&playback, entry_id] { playback.remove(entry_id); }));
        return;
    }

    auto& queue = playback.queue();
    if (std::ranges::any_of(queue.entries(), [&track](const QueueEntry& entry) {
            return entry.media.endpoint.video_id == track->endpoint.video_id;
        })) {
        return;
    }

    items.push_back(menuAction("Play next", [&queue, track] { queue.play_next(*track); }));
    items.push_back(menuAction("Add to queue", [&queue, track] { queue.append(*track); }));
}

static menuFeedbackAction copy_url_action(const std::string& video_id, TextureHandle check) {
    auto status = std::make_shared<itemActionStatus>();
    return menuFeedbackAction("Copy url", std::move(check), status, [video_id, status] {
        const auto url = "https://music.youtube.com/watch?v=" + video_id;
        if (SDL_SetClipboardText(url.c_str())) {
            status->set_state(ItemActionState::Succeeded);
        } else {
            LOG_WARN("[clipboard] could not copy track URL: {}", SDL_GetError());
        }
    });
}

ContextMenuItems MediaActions::track_menu(const MusicItem& item, MediaMenuContext context) {
    ContextMenuItems items;
    if (!is_playable(item)) return items;

    const auto track = std::make_shared<const MusicItem>(item);
    auto& playback = m_app.playback();
    append_queue_actions(items, playback, track, context.queue_entry_id);

    if (const auto* release = media_album(item)) {
        MusicItem album;
        album.title = release->text;
        album.endpoint = release->endpoint;
        items.push_back(menuAction("Go to album", [this, album = std::move(album)] { open(album); }));
    }

    const auto* current = context.active_track ? playback.queue().current() : nullptr;
    if (current && !current->playlist_source.empty()) {
        items.push_back(menuAction("Show on playlist", [this, source = current->playlist_source, track] {
            m_app.show_on_playlist(source, *track);
        }));
    }

    const auto check = m_app.textures().acquire("icons/check.svg", utils::path::from_resources("icons/check.svg"));
    const auto& video_id = item.endpoint.video_id;
    items.push_back(copy_url_action(video_id, check));

    auto download = m_downloads.find_feedback(video_id);
    if (!download) {
        download = std::make_shared<itemActionStatus>();
    }

    items.push_back(menuProgressAction("Download", check, download, [this, video_id, download] {
        m_downloads.enqueue(video_id, download);
    }));

    if (m_app.youtube_session().user()) {
        m_app.playlist_actions().append_track_actions(items, track, context, check);
    }

    return items;
}

bool MediaActions::track_liked(std::string_view video_id, bool liked) const {
    if (!m_app.youtube_session().user()) {
        return false;
    }

    const auto rating = m_track_likes.find(video_id);
    if (rating == m_track_likes.end()) {
        return liked;
    }

    return rating->second.pending.value_or(rating->second.confirmed.value_or(liked));
}

void MediaActions::toggle_track_like(std::string_view video_id, bool liked) {
    const auto& session = m_app.youtube_session();
    if (!session.user() || video_id.empty()) {
        return;
    }

    const std::string id(video_id);
    auto& rating = m_track_likes[id];
    if (rating.pending.has_value()) {
        return;
    }

    const bool next_liked = !rating.confirmed.value_or(liked);
    rating.pending = next_liked;
    TaskQueue::instance().enqueue(
        m_track_like_tasks,
        [session, id, next_liked, stop = m_track_like_tasks.token()] {
            return YoutubeMusicClient(session).set_track_liked(id, next_liked, stop);
        },
        [this, id, next_liked](TaskOutcome<YoutubeResult<void>> outcome) {
            auto& rating = m_track_likes.at(id);
            rating.pending.reset();

            const auto result = youtube_result(std::move(outcome));
            if (!result) {
                if (!rating.confirmed.has_value()) {
                    m_track_likes.erase(id);
                }

                LOG_WARN("[track] could not update like for {}: {}", id, result.error().message);
                return;
            }

            rating.confirmed = next_liked;
            m_app.playlist_actions().refresh("LM");
        }
    );
}

void MediaActions::reload_track_likes() {
    m_track_like_tasks.clear();
    m_track_likes.clear();

    const auto& session = m_app.youtube_session();
    if (!session.user()) {
        return;
    }

    TaskQueue::instance().enqueue(
        m_track_like_tasks,
        [session, stop = m_track_like_tasks.token()] -> YoutubeResult<std::vector<std::string>> {
            const YoutubeMusicClient client(session);
            const YoutubeMusicPlaylists playlists(client);
            auto playlist = playlists.get("LM", {.auth = MusicAuth::Required});
            if (!playlist) {
                return std::unexpected(std::move(playlist.error()));
            }

            std::vector<std::string> ids;
            std::set<std::string> seen_tokens;
            MusicPlaylistPage page{std::move(playlist->tracks), std::move(playlist->continuation)};
            for (;;) {
                for (auto& track : page.tracks) {
                    if (!track.endpoint.video_id.empty()) {
                        ids.push_back(std::move(track.endpoint.video_id));
                    }
                }

                if (!page.continuation || stop.stop_requested() || !seen_tokens.insert(page.continuation->token).second) {
                    break;
                }

                auto next = playlists.more(*page.continuation);
                if (!next) {
                    LOG_WARN("[track] could not finish loading liked tracks: {}", next.error().message);
                    break;
                }
                page = std::move(*next);
            }
            return ids;
        },
        [this](TaskOutcome<YoutubeResult<std::vector<std::string>>> outcome) {
            auto result = youtube_result(std::move(outcome));
            if (!result) {
                LOG_WARN("[track] could not load liked tracks: {}", result.error().message);
                return;
            }

            // keep confirmed local likes and unlikes
            for (auto& id : *result) {
                auto& rating = m_track_likes[std::move(id)];
                if (!rating.confirmed.has_value()) {
                    rating.confirmed = true;
                }
            }
        },
        TaskPriority::Background
    );
}
