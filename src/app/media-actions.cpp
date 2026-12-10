#include "media-actions.hpp"
#include "app.hpp"
#include "../utils/log.hpp"
#include "../utils/media.hpp"
#include "../youtube/client.hpp"
#include "../youtube/playlists.hpp"

#include <set>
#include <utility>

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
        m_app.open_catalog(MusicBrowseRequest{endpoint.browse_id, endpoint.params});
    }
}

bool MediaActions::open_media_menu(const MusicItem& item, MediaMenuContext context, ImVec2 position) {
    auto items = m_app.media_menu(item, context);
    if (items.empty()) return false;

    m_app.m_context_menu->set_items(std::move(items));
    m_app.m_context_menu->open_at(position, context.active_track);
    return true;
}

bool MediaActions::track_liked(std::string_view video_id, bool liked) const {
    if (!m_app.m_session.youtube().user()) {
        return false;
    }

    const auto rating = m_track_likes.find(video_id);
    if (rating == m_track_likes.end()) {
        return liked;
    }

    return rating->second.pending.value_or(rating->second.confirmed.value_or(liked));
}

void MediaActions::toggle_track_like(std::string_view video_id, bool liked) {
    const auto& session = m_app.m_session.youtube();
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
    m_app.m_tasks.enqueue(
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
            m_app.refresh_playlist("LM");
        }
    );
}

void MediaActions::reload_track_likes() {
    m_track_like_tasks.clear();
    m_track_likes.clear();

    const auto& session = m_app.m_session.youtube();
    if (!session.user()) {
        return;
    }

    m_app.m_tasks.enqueue(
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
