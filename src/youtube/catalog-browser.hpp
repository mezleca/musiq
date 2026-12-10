#pragma once

#include "config.hpp"
#include "session.hpp"
#include "schema/catalog.hpp"
#include "error.hpp"
#include "../utils/debounce.hpp"
#include "../utils/task-queue.hpp"

#include <chrono>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

struct CatalogPageState {
    std::shared_ptr<MusicPage> page;
    std::string error;
    bool loading = false;
};

struct CatalogSearch {
    std::string query;
    CatalogPageState state;
};

struct CatalogChanges {
    bool home = false;
    bool search = false;
    bool channel = false;
    bool suggestions = false;
    bool library = false;
};

class CatalogBrowser {
public:
    explicit CatalogBrowser(YoutubeMusicConfig config = {});
    void set_session(const YoutubeMusicSession& session);
    const std::vector<MusicItem>& library_playlists() const {
        return m_library;
    }
    void home(bool refresh = false);
    bool more_home();
    void search(std::string query, bool refresh = false);
    void channel(MusicBrowseRequest request, bool refresh = false);
    // returns whether the selection changed and starts loading a newly selected section
    bool select_channel_section(const std::optional<MusicBrowseRequest>& request);
    bool more_channel_section();
    void suggest(std::string query);

    // reloads the saved playlists for the current session, keeping home and search state
    void refresh_library();
    void add_library_playlist(MusicItem item);
    void update_playlist_cover(std::string_view browse_id, const std::vector<MusicThumbnail>& thumbnails);
    void remove_playlist(std::string_view browse_id);

    CatalogChanges update(std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now());

    const CatalogPageState& home_state() const {
        return m_home;
    }

    const std::string& search_query() const {
        return m_query;
    }

    const CatalogPageState& search_state() const;
    const CatalogPageState& channel_state() const {
        return m_channel;
    }

    const CatalogPageState& channel_content() const {
        return m_channel_section_request ? m_channel_section : m_channel;
    }

    const std::optional<MusicBrowseRequest>& channel_section() const {
        return m_channel_section_request;
    }

    const MusicSuggestions& suggestions() const {
        return m_suggestions;
    }

private:
    void queue_page(std::string query, CatalogPageState& state);
    void prune_searches();
    void load_library_page(std::optional<MusicContinuation> continuation = {});
    void accept_library(YoutubeResult<MusicPage> result);
    void accept_page(std::string query, bool append, YoutubeResult<MusicPage> result);
    void publish_page(CatalogPageState& state, std::string_view name, bool append, YoutubeResult<MusicPage> result);
    void load_channel_section(std::optional<MusicContinuation> continuation = {});

    YoutubeMusicConfig m_config;
    YoutubeMusicSession m_session;
    CatalogPageState m_home;
    CatalogPageState m_channel;
    MusicBrowseRequest m_channel_request;
    CatalogPageState m_channel_section;
    std::optional<MusicBrowseRequest> m_channel_section_request;
    std::vector<std::pair<MusicBrowseRequest, CatalogPageState>> m_channel_sections;

    std::vector<CatalogSearch> m_searches;
    std::string m_query;
    MusicSuggestions m_suggestions;

    std::vector<MusicItem> m_library;
    std::vector<MusicItem> m_pending_library;
    std::unordered_set<std::string> m_added_playlist_ids;
    std::unordered_set<std::string> m_library_ids;
    std::unordered_set<std::string> m_library_tokens;

    TaskQueue& m_tasks = TaskQueue::instance();
    TaskScope m_pages;
    TaskScope m_channel_tasks;
    TaskScope m_channel_section_tasks;
    TaskScope m_library_tasks;
    TaskScope m_suggestion_tasks;
    CatalogChanges m_changes;
    std::string m_suggestion_query;
    Debounce m_suggestions_debounce{std::chrono::milliseconds(300)};
};
