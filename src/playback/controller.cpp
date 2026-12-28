#include "controller.hpp"
#include "playback/mpv/player.hpp"
#include "youtube/stream.hpp"
#include "youtube/client.hpp"
#include "youtube/queue.hpp"
#include "youtube/playlist/api.hpp"
#include "youtube/playlist/browser.hpp"
#include "youtube/catalog/api.hpp"
#include "utils/log.hpp"
#include "utils/media.hpp"

#include <utility>
#include <memory>
#include <algorithm>
#include <cmath>

static PlaybackPage catalog_tracks(MusicPage page) {
    PlaybackPage result;
    result.continuation = std::move(page.continuation);
    for (auto& shelf : page.shelves) {
        if (!result.continuation && shelf.continuation) result.continuation = std::move(shelf.continuation);
        for (auto& item : shelf.items) {
            result.tracks.push_back(std::move(item));
        }
    }
    return result;
}

static YoutubeResult<PlaybackPage> read_more(const YoutubeMusicSession& session, const MusicContinuation& continuation) {
    const YoutubeMusicClient client(session);

    if (continuation.route == MusicRoute::Next) {
        auto page = YoutubeMusicQueue(client).more(continuation);
        if (!page) return std::unexpected(std::move(page.error()));
        return PlaybackPage{std::move(page->items), std::move(page->continuation)};
    }

    if (continuation.route == MusicRoute::Playlist) {
        auto page = YoutubeMusicPlaylists(client).more(continuation);
        if (!page) return std::unexpected(std::move(page.error()));
        return PlaybackPage{std::move(page->tracks), std::move(page->continuation)};
    }

    auto page = YoutubeMusicCatalog(client).more(continuation);
    if (!page) {
        return std::unexpected(std::move(page.error()));
    }

    return catalog_tracks(std::move(*page));
}

PlaybackController::PlaybackController(MpvPlayer& player, std::shared_ptr<YtDlp> dlp)
    : m_player(player), m_media_stream(std::make_shared<YoutubeMediaStream>(YoutubeMusicConfig{}, std::move(dlp))) {
    m_queue.on_change([this] {
        m_changed = true;
        if (m_on_queue_change) {
            m_on_queue_change();
        }
    });
    m_media_session.on_play([this] {
        if (m_queue.current() && !resolving() && (paused() || !m_player.state().loaded)) {
            toggle_pause();
        }
    });

    m_media_session.on_pause([this] {
        if (m_player.state().loaded && !m_player.state().paused) {
            m_player.pause(true);
            m_changed = true;
        }
    });

    m_media_session.on_next([this] { m_queue.advance(); });
    m_media_session.on_previous([this] { m_queue.previous(); });
    m_media_session.on_seek([this](double seconds) { seek(seconds); });

    m_media_session.on_shuffle([this](bool enabled) {
        m_queue.set_random(enabled);
        m_media_session.set_shuffle(m_queue.random());
    });

    m_media_session.on_loop([this](const std::string& status) {
        m_queue.set_loop(status == "Track" ? LoopMode::Track : status == "Playlist" ? LoopMode::Playlist : LoopMode::None);
        m_media_session.set_loop(status);
    });
}

void PlaybackController::set_volume(int volume) {
    m_player.set_volume(volume);
}

const PlayerState& PlaybackController::player_state() const {
    return m_player.state();
}

void PlaybackController::on_volume(std::function<void(int)> callback) {
    m_media_session.on_volume([this, callback = std::move(callback)](double volume) {
        callback(static_cast<int>(std::lround(std::clamp(volume, 0.0, 1.0) * 100)));
        m_media_session.set_volume(m_player.state().volume / 100.0);
        m_changed = true;
    });
}

void PlaybackController::on_queue_change(std::function<void()> callback) {
    m_on_queue_change = std::move(callback);
}

void PlaybackController::reset_source() {
    m_page_tasks.clear();
    m_page_loading = false;
    m_continuation.reset();
    m_playlist_source.clear();
    m_error.clear();
    m_playlist_queue_state = PlaylistQueueState::Idle;
    m_changed = true;
}

void PlaybackController::set_session(const YoutubeMusicSession& session) {
    if (!(m_resolving && m_prepared.id == m_track_id)) clear_prepared();
    m_session = session;
}

void PlaybackController::warm_up() {
    TaskQueue::instance().enqueue(
        [stream = m_media_stream] { stream->warm_up(); }, [](TaskOutcome<void>) {}, TaskPriority::Background
    );
}

void PlaybackController::remove(std::uint64_t id) {
    m_queue.remove(id);
    if (!m_queue.current()) reset_source();
}

void PlaybackController::radio(std::string video_id) {
    m_playlist_source.clear();
    m_page_tasks.clear();
    m_page_loading = true;

    TaskQueue::instance().enqueue(
        m_page_tasks,
        [session = m_session, video_id = std::move(video_id)]() -> YoutubeResult<PlaybackPage> {
            const YoutubeMusicClient client(session);
            auto page = YoutubeMusicQueue(client).next({video_id, {}});
            if (!page) {
                return std::unexpected(std::move(page.error()));
            }

            auto& tracks = page->items;
            // next repeats the seed track already present in the local queue
            if (!tracks.empty() && tracks.front().endpoint.video_id == video_id) {
                tracks.erase(tracks.begin());
            }
            return PlaybackPage{std::move(tracks), std::move(page->continuation)};
        },
        [this](auto result) { append_page(youtube_result(std::move(result))); }
    );
    m_changed = true;
}

void PlaybackController::play(MusicItem item) {
    const auto* current = m_queue.current();
    if (current && !item.endpoint.video_id.empty() && current->media.endpoint.video_id == item.endpoint.video_id) return;

    auto video_id = item.endpoint.video_id;
    reset_source();

    std::vector<MusicItem> tracks;
    tracks.push_back(std::move(item));
    m_queue.replace(std::move(tracks));

    radio(std::move(video_id));
}

void PlaybackController::play_playlist(MusicItem item, std::size_t start) {
    m_page_tasks.clear();
    m_error.clear();
    m_page_loading = true;
    m_playlist_queue_state = PlaylistQueueState::LoadingInitialPage;
    m_changed = true;

    const auto source = item.endpoint.browse_id;
    const bool load_remaining = !is_album(item.endpoint);
    TaskQueue::instance().enqueue(
        m_page_tasks,
        [session = m_session, item = std::move(item)] {
            const YoutubeMusicClient client(session);
            return read_playlist(client, item);
        },
        [this, source, start, load_remaining](auto outcome) {
            auto playlist = youtube_result(std::move(outcome));

            m_page_loading = false;
            m_changed = true;
            if (!playlist) {
                m_playlist_queue_state = PlaylistQueueState::Idle;
                m_error = playlist.error().message;
                LOG_ERROR("[player] playlist load failed: {}", m_error);
                return;
            }

            std::erase_if(playlist->tracks, [](const MusicItem& track) { return !is_playable(track); });
            if (playlist->tracks.empty()) {
                m_playlist_queue_state = PlaylistQueueState::Idle;
                m_error = "No playable tracks in this playlist.";
                return;
            }

            play_playlist(
                PlaybackPage{std::move(playlist->tracks), std::move(playlist->continuation)}, start, source, load_remaining
            );
        }
    );
}

void PlaybackController::play_playlist(PlaybackPage page, std::size_t start, std::string source, bool load_remaining) {
    if (m_queue.matches_prefix(page.tracks, source)) {
        return;
    }

    reset_source();
    m_continuation = std::move(page.continuation);
    m_playlist_source = source;
    const bool mix = playlist_write_id(source).starts_with("RD");
    m_queue.replace(std::move(page.tracks), start, std::move(source), true);

    if (load_remaining && m_continuation && !mix) {
        m_playlist_queue_state = PlaylistQueueState::LoadingRemainingPages;
        load_more();
    }
}

void PlaybackController::play(PlaybackPage page, std::size_t start, std::string source) {
    if (m_queue.matches(page.tracks, source)) {
        return;
    }

    reset_source();
    m_continuation = std::move(page.continuation);
    m_queue.replace(std::move(page.tracks), start, std::move(source));
}

void PlaybackController::load_more() {
    if (loading() || !m_queue.current()) {
        return;
    }

    m_error.clear();
    if (!m_continuation) {
        radio(m_queue.entries().back().media.endpoint.video_id);
        return;
    }

    m_page_tasks.clear();
    m_page_loading = true;

    TaskQueue::instance().enqueue(
        m_page_tasks, [session = m_session, continuation = *m_continuation] { return read_more(session, continuation); },
        [this](auto result) { append_page(youtube_result(std::move(result))); }
    );
    m_changed = true;
}

void PlaybackController::append_page(YoutubeResult<PlaybackPage> page) {
    m_page_loading = false;
    m_changed = true;

    if (!page) {
        m_playlist_queue_state = PlaylistQueueState::Idle;
        m_error = page.error().message;
        LOG_ERROR("[queue] load failed: {} (status={})", m_error, page.error().status);
        return;
    }

    std::erase_if(page->tracks, [](const MusicItem& track) { return !is_playable(track); });
    m_queue.extend(std::move(page->tracks), m_playlist_source);
    m_continuation = std::move(page->continuation);
    LOG_INFO("[queue] loaded page (entries={})", m_queue.entries().size());

    if (m_playlist_queue_state == PlaylistQueueState::LoadingRemainingPages) {
        if (m_continuation) {
            load_more();
        } else {
            m_playlist_queue_state = PlaylistQueueState::Idle;
        }
    }
}

bool PlaybackController::update() {
    m_media_session.update();

    update_player();
    update_media_session();

    return std::exchange(m_changed, false);
}

void PlaybackController::update_media_session() {
#ifndef _WIN32
    const auto* track = m_queue.current();
    const auto id = track ? track->id : 0;
    const auto& state = m_player.state();

    if (id != m_media_track_id || state.duration != m_media_duration) {
        MediaMetadata metadata;
        if (track) {
            metadata.id = id;
            metadata.title = track->media.title;
            metadata.artist = utils::media::media_artist(track->media);
            metadata.album = track->media.album.text;
            if (!track->media.thumbnails.empty()) metadata.artwork = track->media.thumbnails.back().url;
            metadata.duration = state.duration;
        }
        m_media_session.set_metadata(metadata);
        m_media_track_id = id;
        m_media_duration = state.duration;
    }

    m_media_session.set_playing(track && state.loaded && !paused());
    m_media_session.set_position(state.position);
    m_media_session.set_shuffle(m_queue.random());
    m_media_session.set_loop(
        m_queue.loop() == LoopMode::Track      ? "Track"
        : m_queue.loop() == LoopMode::Playlist ? "Playlist"
                                               : "None"
    );
    m_media_session.set_volume(state.volume / 100.0);
    m_media_session.set_controls(
        track != nullptr, m_queue.can_advance(), m_queue.can_go_previous(),
        track && track->id == m_track_id && state.loaded && state.duration > 0 && !resolving()
    );
#endif
}

void PlaybackController::seek(double seconds) {
    const auto* track = m_queue.current();
    const auto& state = m_player.state();
    if (!track || track->id != m_track_id || !state.loaded || state.duration <= 0 || resolving()) {
        return;
    }

    seconds = std::clamp(seconds, 0.0, state.duration);
    m_player.seek(seconds);
    m_media_session.seeked(seconds);
    m_changed = true;
}

void PlaybackController::resolve_current() {
    const auto& track = *m_queue.current();

    m_audio_error.clear();
    LOG_INFO("[player] resolving {}", track.media.endpoint.video_id);
    m_stream_tasks.clear();
    m_resolving = true;

    TaskQueue::instance().enqueue(
        m_stream_tasks,
        [stream = m_media_stream, session = m_session, video = track.media.endpoint.video_id,
         stop = m_stream_tasks.token()]() -> YoutubeResult<AudioSource> {
            for (unsigned attempt = 0;; ++attempt) {
                if (stop.stop_requested()) {
                    return youtube_error(YoutubeErrorKind::Transport, "audio resolution cancelled");
                }

                auto source = stream->resolve(session, video);
                if (source || attempt == 3 || stop.stop_requested()) {
                    return source;
                }

                // only transient request failures can succeed on another attempt
                if (source.error().kind != YoutubeErrorKind::Transport && source.error().kind != YoutubeErrorKind::Http) {
                    return source;
                }

                LOG_WARN("[player] audio resolution retry {}/3: {}", attempt + 1, source.error().message);
            }
        },
        [this](auto result) { load_stream(youtube_result(std::move(result))); }
    );

    m_changed = true;
}

void PlaybackController::toggle_pause() {
    const auto& state = m_player.state();

    if (!resolving() && (!state.error.empty() || !m_audio_error.empty())) {
        m_resume = state.position;
        m_at_end = false;
        m_player.stop();
        resolve_current();
    } else if (state.loaded || state.buffering) {
        m_player.pause(!state.paused);
    } else if (!resolving()) {
        m_track_id = 0;
    }

    m_changed = true;
}

bool PlaybackController::paused() const {
    return m_player.state().paused || m_at_end || !m_audio_error.empty() || !m_player.state().error.empty();
}

void PlaybackController::switch_track(const QueueEntry* track) {
    const bool prepared = track && track->id == m_prepared.id;
    const bool ready = prepared && m_prepared.result && m_prepared.result->has_value();
    if (!ready) m_player.stop();

    m_stream_tasks.clear();
    m_resolving = false;

    m_track_id = track ? track->id : 0;
    m_at_end = false;
    m_resume = 0;
    m_audio_error.clear();

    if (prepared && !m_prepared.result) {
        m_resolving = true;
    } else if (ready) {
        auto source = std::move(*m_prepared.result);
        clear_prepared();
        load_stream(std::move(source));
    } else {
        clear_prepared();
        if (!track) return;

        resolve_current();
    }
}

void PlaybackController::clear_prepared() {
    m_next_tasks.clear();
    m_prepared = {};
}

void PlaybackController::prepare_next() {
    if (m_resolving && m_prepared.id == m_track_id) return;

    const auto* next = m_queue.next();
    const auto loop = m_queue.loop();
    const bool repeats = loop == LoopMode::Once || loop == LoopMode::Track;
    const auto id = next && next->id != m_track_id && !repeats ? next->id : 0;
    if (id == m_prepared.id) {
        return;
    }

    clear_prepared();

    if (!id) {
        return;
    }

    // resolve and buffer the next track without opening it in mpv
    m_prepared.id = id;
    TaskQueue::instance().enqueue(
        m_next_tasks,
        [stream = m_media_stream, session = m_session, video = next->media.endpoint.video_id, stop = m_next_tasks.token()] {
            auto source = stream->resolve(session, video);
            if (source) AudioStream::prefetch(*source, stop);
            return source;
        },
        [this, id](auto outcome) {
            auto source = youtube_result(std::move(outcome));
            const auto* current = m_queue.current();
            if (id != m_track_id || !current || current->id != id) {
                m_prepared.result = std::move(source);
                return;
            }

            clear_prepared();
            if (source)
                load_stream(std::move(source));
            else
                resolve_current();
        },
        TaskPriority::Background
    );
}

void PlaybackController::load_stream(YoutubeResult<AudioSource> source) {
    m_resolving = false;

    // the queue may change before the next player update invalidates the old resolver
    const auto* current = m_queue.current();
    if (!current || current->id != m_track_id) {
        return;
    }

    if (source) {
        m_player.load(std::move(*source));
    } else {
        m_audio_error = source.error().message;
        LOG_ERROR("[player] resolve failed: {}", m_audio_error);
    }

    m_changed = true;
}

void PlaybackController::update_player() {
    const auto* current = m_queue.current();
    const bool switched = (current ? current->id : 0) != m_track_id;
    if (switched) {
        switch_track(current);
    }

    m_changed |= m_player.update();

    // ignore end events while replacing a track or resolving its audio
    if (!switched && !resolving() && m_player.state().ended && m_player.state().error.empty()) {
        m_at_end = true;
    }

    // take_repeat consumes the flag so advancing happens once per end event
    if (m_at_end && m_player.state().error.empty()) {
        const bool repeat = m_queue.take_repeat();
        if (repeat || m_queue.advance()) {
            if (repeat) {
                m_player.restart();
            } else {
                switch_track(m_queue.current());
            }
            m_at_end = false;
            m_changed = true;
            return;
        }
    }

    const auto& state = m_player.state();

    // a manual retry restores the position after the new stream has loaded
    if (state.loaded && m_resume > 0) {
        seek(std::exchange(m_resume, 0));
    }

    prepare_next();
}
