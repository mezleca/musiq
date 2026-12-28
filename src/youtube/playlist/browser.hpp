#pragma once

#include "youtube/error.hpp"
#include "youtube/schema/playlist.hpp"
#include "youtube/session.hpp"
#include "utils/tasks/debounce.hpp"
#include "utils/tasks/queue.hpp"

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

class YoutubeMusicClient;

YoutubeResult<MusicPlaylist> read_playlist(const YoutubeMusicClient& client, const MusicItem& item);

enum class PlaylistState {
    Idle,
    Loading,
    NewlyCreated,
    Appending,
    Ready,
    Failed
};

enum class PlaylistChange {
    None,
    Loaded,
    Appended,
    Failed,
    Missing,
    Recommendations
};

enum class PlaylistLoad {
    Normal,
    Reload,
    NewlyCreated,
    NewlyCreatedWithCover
};

class PlaylistBrowser {
public:
    explicit PlaylistBrowser(YoutubeMusicConfig config = {});

    bool load(const YoutubeMusicSession& session, const MusicItem& item, PlaylistLoad mode = PlaylistLoad::Normal);
    void invalidate(bool keep_page = false);
    bool load_more();
    bool refresh_recommendations();
    bool append_added_track(MusicItem track);
    std::optional<std::size_t> remove_track(std::string_view set_video_id);
    void set_thumbnails(const std::vector<MusicThumbnail>& thumbnails);
    void on_change(std::function<void(PlaylistChange)> notify);
    void retry_load(const MusicItem& item);

    // includes outstanding rows while a continuation can still fill them
    std::size_t track_count() const;

    const MusicPlaylist& playlist() const {
        return m_playlist;
    }

    const std::vector<MusicItem>& recommendations() const {
        return m_recommendations;
    }

    bool can_refresh_recommendations() const {
        return m_recommendations_reload.has_value();
    }

    bool recommendations_loading() const {
        return m_recommendations_loading;
    }

    const std::string& recommendations_error() const {
        return m_recommendations_error;
    }

    const std::string& error() const {
        return m_error;
    }

    bool loading() const {
        return m_state == PlaylistState::Loading || newly_created() || appending();
    }

    bool has_page() const {
        return m_has_page;
    }

    bool newly_created() const {
        return m_state == PlaylistState::NewlyCreated;
    }

    bool appending() const {
        return m_state == PlaylistState::Appending;
    }

private:
    void queue_load(const MusicItem& item, std::size_t previous_track_count = 0);
    void accept(YoutubeResult<MusicPlaylist> result);
    void load_recommendations();
    void queue_recommendations(const MusicContinuation& continuation);
    void publish_change(PlaylistChange change);

    TaskQueue& m_tasks = TaskQueue::instance();
    YoutubeMusicConfig m_config;
    YoutubeMusicSession m_session;
    MusicPlaylist m_playlist;
    std::vector<MusicItem> m_recommendations;
    std::optional<MusicContinuation> m_recommendations_reload;
    std::string m_recommendations_error;
    std::string m_error;
    TaskScope m_scope;
    TaskScope m_recommendations_scope;
    PlaylistState m_state = PlaylistState::Idle;
    std::function<void(PlaylistChange)> m_notify;
    Debounce m_retry{std::chrono::seconds(1)};
    unsigned m_attempts_left = 0;
    bool m_wait_for_cover = false;
    bool m_recommendations_loading = false;
    bool m_has_page = false;
};
