#include "browser.hpp"
#include "youtube/client.hpp"
#include "api.hpp"
#include "utils/log.hpp"
#include "utils/media.hpp"

#include <algorithm>
#include <unordered_set>
#include <utility>

using namespace utils::media;

YoutubeResult<MusicPlaylist> read_playlist(const YoutubeMusicClient& client, const MusicItem& item) {
    if (item.endpoint.browse_id.starts_with("VL") || item.endpoint.page_type == "MUSIC_PAGE_TYPE_PLAYLIST") {
        return YoutubeMusicPlaylists(client).get(item.endpoint.browse_id);
    }

    auto album = YoutubeMusicPlaylists(client).get_album({item.endpoint.browse_id, item.endpoint.params});
    if (!album) return album;

    if (album->title.empty()) album->title = item.title;
    if (album->thumbnails.empty()) album->thumbnails = item.thumbnails;
    if (album->author.text.empty()) album->author.text = media_artist(item);
    for (auto& track : album->tracks) {
        // album shelves can omit artwork and release links because both belong to the page header
        if (track.thumbnails.empty()) track.thumbnails = album->thumbnails;
        if (track.album.endpoint.browse_id.empty()) track.album = {album->title, item.endpoint};
        if (!album->author.text.empty() && media_artist(track).empty()) track.subtitle = {album->author};
    }

    return album;
}

static YoutubeResult<MusicPlaylist>
read_playlist_range(const YoutubeMusicClient& client, const MusicItem& item, std::size_t previous_track_count) {
    auto page = read_playlist(client, item);
    if (!page || previous_track_count == 0) return page;

    const YoutubeMusicPlaylists playlists(client);
    std::erase_if(page->tracks, [](const MusicItem& track) { return !is_playable(track); });
    std::unordered_set<std::string> visited;
    while (page->tracks.size() < previous_track_count && page->continuation) {
        // stop if the server repeats a continuation already fetched during this reload
        if (!visited.insert(page->continuation->token).second) {
            page->continuation.reset();
            break;
        }

        auto next = playlists.more(*page->continuation);
        if (!next) return std::unexpected(std::move(next.error()));
        for (auto& track : next->tracks) {
            if (is_playable(track)) page->tracks.push_back(std::move(track));
        }
        page->continuation = std::move(next->continuation);
    }
    return page;
}

PlaylistBrowser::PlaylistBrowser(YoutubeMusicConfig config) : m_config(std::move(config)) {}

std::size_t PlaylistBrowser::track_count() const {
    const auto loaded = m_playlist.tracks.size();
    if (!m_playlist.continuation || m_state == PlaylistState::Failed) return loaded;

    // leave one row to request the next page when the server count is missing or too low
    const auto reported = m_playlist.track_count.value_or(0);
    return std::max(loaded + 1, std::in_range<std::size_t>(reported) ? static_cast<std::size_t>(reported) : 0);
}

bool PlaylistBrowser::load(const YoutubeMusicSession& session, const MusicItem& item, PlaylistLoad mode) {
    if (m_state != PlaylistState::Idle && mode == PlaylistLoad::Normal) {
        return false;
    }

    invalidate(mode == PlaylistLoad::Reload);
    m_error.clear();

    m_session = session;
    if (mode == PlaylistLoad::NewlyCreated || mode == PlaylistLoad::NewlyCreatedWithCover) {
        m_state = PlaylistState::NewlyCreated;
        m_attempts_left = 3;
        m_wait_for_cover = mode == PlaylistLoad::NewlyCreatedWithCover;
    } else {
        m_state = PlaylistState::Loading;
    }

    queue_load(item, m_playlist.tracks.size());
    return true;
}

void PlaylistBrowser::queue_load(const MusicItem& item, std::size_t previous_track_count) {
    TaskQueue::instance().enqueue(
        m_scope,
        [session = m_session, config = m_config, item, previous_track_count] {
            // refresh the loaded range before replacing the page
            return read_playlist_range(YoutubeMusicClient(session, config), item, previous_track_count);
        },
        [this](auto result) { accept(youtube_result(std::move(result))); }
    );
}

void PlaylistBrowser::invalidate(bool keep_page) {
    m_scope.clear();
    m_recommendations_scope.clear();
    m_retry.cancel();

    if (!keep_page) {
        m_playlist = {};
        m_recommendations.clear();
        m_has_page = false;
    }

    m_recommendations_reload.reset();
    m_recommendations_error.clear();
    m_recommendations_loading = false;
    m_state = PlaylistState::Idle;
}

bool PlaylistBrowser::append_added_track(MusicItem track) {
    if (m_state != PlaylistState::Ready || m_playlist.continuation) return false;

    std::erase_if(m_recommendations, [&track](const MusicItem& item) {
        return item.endpoint.video_id == track.endpoint.video_id;
    });

    if (std::ranges::find(m_playlist.tracks, track.playlist_set_video_id, &MusicItem::playlist_set_video_id) ==
        m_playlist.tracks.end()) {
        m_playlist.tracks.push_back(std::move(track));

        if (m_playlist.track_count) {
            ++*m_playlist.track_count;
        }
    }

    return true;
}

std::optional<std::size_t> PlaylistBrowser::remove_track(std::string_view set_video_id) {
    auto& tracks = m_playlist.tracks;
    const auto track = std::ranges::find(tracks, set_video_id, &MusicItem::playlist_set_video_id);
    if (track == tracks.end()) return std::nullopt;

    const auto index = static_cast<std::size_t>(track - tracks.begin());
    tracks.erase(track);
    if (m_playlist.track_count && *m_playlist.track_count > 0) --*m_playlist.track_count;
    return index;
}

void PlaylistBrowser::set_thumbnails(const std::vector<MusicThumbnail>& thumbnails) {
    m_playlist.thumbnails = thumbnails;
}

bool PlaylistBrowser::load_more() {
    if (m_state != PlaylistState::Ready || !m_playlist.continuation) return false;

    m_state = PlaylistState::Appending;
    m_error.clear();
    m_scope.clear();

    TaskQueue::instance().enqueue(
        m_scope,
        [session = m_session, config = m_config, continuation = *m_playlist.continuation]() -> YoutubeResult<MusicPlaylist> {
            const YoutubeMusicClient client(session, config);
            auto page = YoutubeMusicPlaylists(client).more(continuation);
            if (!page) {
                return std::unexpected(std::move(page.error()));
            }

            MusicPlaylist result;
            result.tracks = std::move(page->tracks);
            result.continuation = std::move(page->continuation);
            return result;
        },
        [this](auto result) { accept(youtube_result(std::move(result))); }
    );

    return true;
}

void PlaylistBrowser::retry_load(const MusicItem& item) {
    if (m_retry.poll()) queue_load(item);
}

void PlaylistBrowser::on_change(std::function<void(PlaylistChange)> notify) {
    m_notify = std::move(notify);
}

void PlaylistBrowser::publish_change(PlaylistChange change) {
    if (m_notify) m_notify(change);
}

void PlaylistBrowser::accept(YoutubeResult<MusicPlaylist> result) {
    const bool created = newly_created();
    const bool missing = !result && result.error().kind == YoutubeErrorKind::Parse &&
                         result.error().message == "missing playlist tracks and header";

    if (created) {
        // the playlist and uploaded cover may become visible at different times
        const bool incomplete = missing || (result && m_wait_for_cover && result->thumbnails.empty());
        if (incomplete && --m_attempts_left != 0) {
            if (result) {
                m_playlist = std::move(*result);
            }
            m_retry.restart();
            return;
        }

        if (!result && !m_playlist.id.empty()) {
            result = std::move(m_playlist);
        }
    }

    if (!result) {
        m_state = PlaylistState::Failed;
        m_error = missing && created ? "Playlist is not available yet." : result.error().message;
        LOG_ERROR("[playlist] page failed: {}", m_error);
        publish_change(missing && !created ? PlaylistChange::Missing : PlaylistChange::Failed);
        return;
    }

    auto page = std::move(*result);
    std::erase_if(page.tracks, [](const MusicItem& track) { return !is_playable(track); });

    const bool appending = m_state == PlaylistState::Appending;
    if (!appending) {
        m_playlist = std::move(page);
        m_has_page = true;
        load_recommendations();
    } else {
        for (auto& track : page.tracks) {
            m_playlist.tracks.push_back(std::move(track));
        }
        m_playlist.continuation = std::move(page.continuation);
    }

    m_state = PlaylistState::Ready;
    publish_change(appending ? PlaylistChange::Appended : PlaylistChange::Loaded);
}

void PlaylistBrowser::load_recommendations() {
    if (!m_session.has_credentials() || !m_playlist.owned || !m_playlist.recommendations_continuation) {
        m_recommendations.clear();
        m_recommendations_error.clear();
        return;
    }

    queue_recommendations(*m_playlist.recommendations_continuation);
}

bool PlaylistBrowser::refresh_recommendations() {
    if (!can_refresh_recommendations() || m_recommendations_loading) return false;

    queue_recommendations(*m_recommendations_reload);
    return true;
}

void PlaylistBrowser::queue_recommendations(const MusicContinuation& continuation) {
    m_recommendations_error.clear();
    m_recommendations_loading = true;
    TaskQueue::instance().enqueue(
        m_recommendations_scope,
        [session = m_session, config = m_config, id = m_playlist.id, continuation] {
            const YoutubeMusicClient client(session, config);
            return YoutubeMusicPlaylists(client).recommendations(id, continuation);
        },
        [this](auto outcome) {
            auto result = youtube_result(std::move(outcome));
            m_recommendations_loading = false;

            if (result) {
                std::erase_if(result->tracks, [](const MusicItem& track) { return !is_playable(track); });
                m_recommendations = std::move(result->tracks);
                m_recommendations_reload = std::move(result->reload);
            } else {
                m_recommendations_error = result.error().message;
            }

            publish_change(PlaylistChange::Recommendations);
        }
    );
}
