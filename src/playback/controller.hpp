#pragma once

#include "queue.hpp"
#include "youtube/session.hpp"
#include "youtube/schema/continuation.hpp"
#include "youtube/error.hpp"
#include "source.hpp"
#include "media/session.hpp"
#include "utils/tasks/queue.hpp"

#include <cstdint>
#include <memory>
#include <stop_token>

class MpvPlayer;
class YoutubeMediaStream;
class YtDlp;
struct PlayerState;

struct PlaybackPage {
    std::vector<MusicItem> tracks;
    std::optional<MusicContinuation> continuation;
};

enum class PlaylistQueueState {
    Idle,
    LoadingInitialPage,
    LoadingRemainingPages
};

struct PreparedTrack {
    std::uint64_t id = 0;
    std::optional<YoutubeResult<AudioSource>> result;
};

class PlaybackController {
public:
    PlaybackController(MpvPlayer& player, std::shared_ptr<YtDlp> dlp);

    PlaybackController(const PlaybackController&) = delete;
    PlaybackController& operator=(const PlaybackController&) = delete;
    PlaybackController(PlaybackController&&) = delete;
    PlaybackController& operator=(PlaybackController&&) = delete;

    void set_session(const YoutubeMusicSession& session);
    void warm_up();
    void play(MusicItem item);
    void play_playlist(MusicItem item, std::size_t start = 0);
    void play_playlist(PlaybackPage page, std::size_t start, std::string source, bool load_remaining);
    void play(PlaybackPage page, std::size_t start = 0, std::string source = {});
    void load_more();
    void remove(std::uint64_t id);
    bool update();
    void toggle_pause();
    void seek(double seconds);
    void set_volume(int volume);
    const PlayerState& player_state() const;
    void on_volume(std::function<void(int)> callback);
    void on_queue_change(std::function<void()> callback);
    bool paused() const;
    bool resolving() const {
        return m_resolving;
    }

    const std::string& playback_error() const {
        return m_audio_error;
    }

    PlaybackQueue& queue() {
        return m_queue;
    }

    bool loading() const {
        return m_page_loading && m_playlist_queue_state != PlaylistQueueState::LoadingRemainingPages;
    }

    bool page_loading() const {
        return m_page_loading;
    }

    const std::string& error() const {
        return m_error;
    }

private:
    void radio(std::string video_id);
    void reset_source();
    void update_player();
    void switch_track(const QueueEntry* track);
    void resolve_current();
    void append_page(YoutubeResult<PlaybackPage> page);
    void load_stream(YoutubeResult<AudioSource> source);
    void prepare_next();
    void clear_prepared();
    void update_media_session();

    MpvPlayer& m_player;
    YoutubeMusicSession m_session;
    std::shared_ptr<YoutubeMediaStream> m_media_stream;

    PlaybackQueue m_queue;
    std::function<void()> m_on_queue_change;
    std::optional<MusicContinuation> m_continuation;
    std::string m_playlist_source;
    std::string m_error;
    PlaylistQueueState m_playlist_queue_state = PlaylistQueueState::Idle;
    bool m_page_loading = false;

    PreparedTrack m_prepared;
    std::string m_audio_error;
    std::uint64_t m_track_id = 0;
    double m_resume = 0;
    bool m_changed = false;
    bool m_resolving = false;
    bool m_at_end = false;

    MediaSession m_media_session{"musiq"};
    std::uint64_t m_media_track_id = 0;
    double m_media_duration = 0;

    TaskScope m_page_tasks;
    TaskScope m_stream_tasks;
    TaskScope m_next_tasks;
};
