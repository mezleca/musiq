#include "browser.hpp"
#include "api.hpp"
#include "youtube/client.hpp"
#include "youtube/playlist/api.hpp"
#include "utils/log.hpp"

#include <format>
#include <algorithm>
#include <utility>

CatalogBrowser::CatalogBrowser(YoutubeMusicConfig config) : m_config(std::move(config)) {}

void CatalogBrowser::set_session(const YoutubeMusicSession& session) {
    m_pages.clear();
    m_channel_tasks.clear();
    m_channel_section_tasks.clear();
    m_channel_sections.clear();

    m_changes = {};
    m_session = session;
    m_home = {};
    m_channel = {};
    m_channel_request = {};
    m_searches.clear();
    m_library.clear();
    m_added_playlist_ids.clear();
    refresh_library();

    suggest({});
}

void CatalogBrowser::refresh_library() {
    m_library_tasks.clear();
    m_pending_library.clear();
    m_library_ids.clear();
    m_library_tokens.clear();

    if (!m_session.user()) {
        m_library.clear();
        m_changes.library = true;
        return;
    }

    load_library_page();
}

void CatalogBrowser::load_library_page(std::optional<MusicContinuation> continuation) {
    TaskQueue::instance().enqueue(
        m_library_tasks,
        [session = m_session, config = m_config, continuation = std::move(continuation)] {
            const YoutubeMusicClient client(session, config);
            return continuation ? YoutubeMusicCatalog(client).more(*continuation) : YoutubeMusicPlaylists(client).library();
        },
        [this](auto result) { accept_library(youtube_result(std::move(result))); }
    );
}

void CatalogBrowser::add_library_playlist(MusicItem item) {
    const auto& id = item.endpoint.browse_id;
    if (std::ranges::none_of(m_library, [&id](const MusicItem& playlist) { return playlist.endpoint.browse_id == id; })) {
        m_added_playlist_ids.insert(id);
        m_library.insert(m_library.begin(), std::move(item));
        m_changes.library = true;
    }

    if (m_session.user()) {
        refresh_library();
    }
}

void CatalogBrowser::update_playlist_cover(std::string_view browse_id, const std::vector<MusicThumbnail>& thumbnails) {
    if (thumbnails.empty()) return;

    const auto matches = [browse_id](const MusicItem& item) { return item.endpoint.browse_id == browse_id; };
    if (const auto item = std::ranges::find_if(m_library, matches); item != m_library.end()) {
        const bool unchanged = std::ranges::equal(item->thumbnails, thumbnails, [](const auto& old, const auto& updated) {
            return old.url == updated.url && old.width == updated.width && old.height == updated.height;
        });
        if (!unchanged) {
            item->thumbnails = thumbnails;
            m_changes.library = true;
        }
    }
    if (const auto item = std::ranges::find_if(m_pending_library, matches); item != m_pending_library.end()) {
        item->thumbnails = thumbnails;
    }
}

void CatalogBrowser::remove_playlist(std::string_view browse_id) {
    const auto id = playlist_browse_id(browse_id);
    const auto matches = [&id](const MusicItem& item) { return item.endpoint.browse_id == id; };
    std::erase_if(m_library, matches);
    std::erase_if(m_pending_library, matches);
    m_added_playlist_ids.erase(id);
    m_library_ids.insert(id);
    m_changes.library = true;
}

CatalogSearch* CatalogBrowser::find_search(const MusicSearchRequest& request) {
    const auto match = [&](const CatalogSearch& search) {
        return search.request.query == request.query && search.request.filter == request.filter;
    };
    const auto entry = std::ranges::find_if(m_searches, match);
    return entry == m_searches.end() ? nullptr : &*entry;
}

const CatalogSearch* CatalogBrowser::find_search(const MusicSearchRequest& request) const {
    const auto match = [&](const CatalogSearch& search) {
        return search.request.query == request.query && search.request.filter == request.filter;
    };
    const auto entry = std::ranges::find_if(m_searches, match);
    return entry == m_searches.end() ? nullptr : &*entry;
}

const CatalogPageState& CatalogBrowser::search_state(const MusicSearchRequest& request) const {
    static const CatalogPageState empty;
    const auto* search = find_search(request);
    return search ? search->state : empty;
}

void CatalogBrowser::queue_home() {
    m_home.loading = true;
    m_home.error.clear();

    LOG_INFO("[catalog] loading home");

    TaskQueue::instance().enqueue(
        m_pages,
        [session = m_session, config = m_config] {
            const YoutubeMusicClient client(session, config);
            return YoutubeMusicCatalog(client).browse({.browse_id = "FEmusic_home"});
        },
        [this](auto result) { accept_home(false, youtube_result(std::move(result))); }
    );
}

void CatalogBrowser::queue_search(CatalogSearch& search, std::optional<MusicContinuation> continuation) {
    search.state.loading = true;
    search.state.error.clear();

    LOG_INFO("[catalog] loading search");

    auto& tasks = TaskQueue::instance();
    if (continuation) {
        tasks.enqueue(
            m_pages,
            [session = m_session, config = m_config, continuation = std::move(*continuation)] {
                const YoutubeMusicClient client(session, config);
                return YoutubeMusicCatalog(client).more(continuation);
            },
            [this, request = search.request](auto result) { accept_search(request, true, youtube_result(std::move(result))); }
        );
        return;
    }

    tasks.enqueue(
        m_pages,
        [session = m_session, config = m_config, request = search.request] {
            const YoutubeMusicClient client(session, config);
            return YoutubeMusicCatalog(client).search(request);
        },
        [this, request = search.request](auto result) { accept_search(request, false, youtube_result(std::move(result))); }
    );
}

void CatalogBrowser::home(bool refresh) {
    if (!m_home.loading && (refresh || !m_home.page)) queue_home();
}

bool CatalogBrowser::more_home() {
    if (m_home.loading || !m_home.error.empty() || !m_home.page || !m_home.page->continuation) return false;

    m_home.loading = true;

    TaskQueue::instance().enqueue(
        m_pages,
        [session = m_session, config = m_config, continuation = *m_home.page->continuation] {
            const YoutubeMusicClient client(session, config);
            return YoutubeMusicCatalog(client).more(continuation);
        },
        [this](auto result) { accept_home(true, youtube_result(std::move(result))); }
    );

    return true;
}

void CatalogBrowser::search(MusicSearchRequest request, bool refresh) {
    if (request.query.empty()) {
        return;
    }

    auto entry = find_search(request);
    if (entry == nullptr) {
        m_searches.push_back({std::move(request), {}});
        entry = &m_searches.back();
    } else {
        const auto index = static_cast<std::size_t>(entry - m_searches.data());
        if (index != m_searches.size() - 1) {
            auto search = std::move(*entry);
            m_searches.erase(m_searches.begin() + index);
            m_searches.push_back(std::move(search));
            entry = &m_searches.back();
        }
    }

    if (!entry->state.loading && (refresh || !entry->state.page)) {
        queue_search(*entry);
    }
}

bool CatalogBrowser::more_search(const MusicSearchRequest& request) {
    auto* search = find_search(request);
    if (!search || search->state.loading || !search->state.error.empty() || !search->state.page ||
        !search->state.page->continuation) {
        return false;
    }

    const auto continuation = *search->state.page->continuation;
    queue_search(*search, continuation);
    return true;
}

void CatalogBrowser::channel(MusicBrowseRequest request, bool refresh) {
    if (request != m_channel_request) {
        m_channel_tasks.clear();
        m_channel = {};
        m_channel_request = request;
    }
    if (m_channel.loading || (!refresh && m_channel.page)) return;

    m_channel_section_tasks.clear();
    m_channel_sections.clear();
    m_channel.loading = true;
    m_channel.error.clear();
    TaskQueue::instance().enqueue(
        m_channel_tasks,
        [session = m_session, config = m_config, request = std::move(request)] {
            const YoutubeMusicClient client(session, config);
            return YoutubeMusicCatalog(client).browse(request);
        },
        [this](auto result) {
            publish_page(m_channel, "channel", false, youtube_result(std::move(result)));
            m_changes.channel = true;
        }
    );
}

const CatalogPageState& CatalogBrowser::channel_section_state(const MusicBrowseRequest& request) const {
    static const CatalogPageState empty;
    // compare the full request because multiple sections can share a browse ID
    const auto section = std::ranges::find(m_channel_sections, request, &decltype(m_channel_sections)::value_type::first);
    return section == m_channel_sections.end() ? empty : section->second;
}

void CatalogBrowser::channel_section(const MusicBrowseRequest& request) {
    const auto& state = channel_section_state(request);
    if (!state.loading && !state.page) {
        load_channel_section(request);
    }
}

bool CatalogBrowser::more_channel_section(const MusicBrowseRequest& request) {
    const auto& state = channel_section_state(request);
    if (state.loading || !state.error.empty() || !state.page || !state.page->continuation) return false;

    load_channel_section(request, state.page->continuation);
    return true;
}

void CatalogBrowser::load_channel_section(const MusicBrowseRequest& request, std::optional<MusicContinuation> continuation) {
    auto section = std::ranges::find(m_channel_sections, request, &decltype(m_channel_sections)::value_type::first);
    auto& state = section == m_channel_sections.end() ? m_channel_sections.emplace_back(request, CatalogPageState{}).second
                                                      : section->second;
    state.loading = true;
    state.error.clear();
    const bool append = continuation.has_value();
    const bool playlist = !append && request.browse_id.starts_with("VL");

    TaskQueue::instance().enqueue(
        m_channel_section_tasks,
        [session = m_session, config = m_config, request, continuation = std::move(continuation)] {
            const YoutubeMusicClient client(session, config);
            const YoutubeMusicCatalog catalog(client);
            return continuation ? catalog.more(*continuation) : catalog.browse(request);
        },
        [this, request, append, playlist](auto outcome) {
            auto result = youtube_result(std::move(outcome));

            // the initial playlist's page token is for recommendations even when the track shelf has no token
            if (result && (playlist || !result->continuation)) {
                const auto shelf =
                    std::ranges::find_if(result->shelves, [](const MusicShelf& entry) { return entry.continuation.has_value(); });
                result->continuation = shelf == result->shelves.end() ? std::nullopt : shelf->continuation;
            }

            const auto section = std::ranges::find(m_channel_sections, request, &decltype(m_channel_sections)::value_type::first);
            publish_page(section->second, "channel section", append, std::move(result));
            m_changes.channel = true;
        }
    );
}

void CatalogBrowser::prune_searches() {
    for (auto entry = m_searches.begin(); m_searches.size() > 12 && entry != m_searches.end();) {
        if (!entry->state.loading) {
            entry = m_searches.erase(entry);
        } else {
            ++entry;
        }
    }
}

void CatalogBrowser::accept_library(YoutubeResult<MusicPage> result) {
    if (!result) {
        m_pending_library.clear();
        LOG_WARN("[catalog] library playlists failed: {}", result.error().message);
        return;
    }

    auto continuation = std::move(result->continuation);
    for (auto& shelf : result->shelves) {
        for (auto& item : shelf.items) {
            const auto& id = item.endpoint.browse_id;
            if (id.starts_with("VL") && m_library_ids.insert(id).second) {
                if (item.thumbnails.empty()) {
                    const auto cached =
                        std::ranges::find_if(m_library, [&id](const MusicItem& entry) { return entry.endpoint.browse_id == id; });
                    if (cached != m_library.end()) item.thumbnails = cached->thumbnails;
                }
                m_pending_library.push_back(std::move(item));
            }
        }
        if (!continuation && shelf.continuation) {
            continuation = std::move(shelf.continuation);
        }
    }

    if (continuation) {
        if (m_library_tokens.insert(continuation->token).second) {
            load_library_page(std::move(continuation));
            return;
        }
        LOG_WARN("[catalog] repeated library continuation");
    }

    // keep confirmed additions visible until the library response includes them
    std::erase_if(m_added_playlist_ids, [this](const auto& id) { return m_library_ids.contains(id); });
    for (auto item = m_library.rbegin(); !m_added_playlist_ids.empty() && item != m_library.rend(); ++item) {
        if (m_added_playlist_ids.contains(item->endpoint.browse_id)) {
            m_pending_library.insert(m_pending_library.begin(), std::move(*item));
        }
    }

    // publishing partial pages would temporarily remove unchanged sidebar entries
    m_library = std::move(m_pending_library);
    m_changes.library = true;
}

void CatalogBrowser::accept_home(bool append, YoutubeResult<MusicPage> result) {
    publish_page(m_home, "home", append, std::move(result));
    m_changes.home = true;
}

void CatalogBrowser::accept_search(const MusicSearchRequest& request, bool append, YoutubeResult<MusicPage> result) {
    auto* search = find_search(request);
    if (!search) {
        return;
    }

    publish_page(search->state, "search", append, std::move(result));
    m_changes.search = true;
}

void CatalogBrowser::publish_page(CatalogPageState& state, std::string_view name, bool append, YoutubeResult<MusicPage> result) {
    state.loading = false;

    if (result) {
        if (append) {
            state.page->append(std::move(*result));
        } else {
            state.page = std::make_shared<MusicPage>(std::move(*result));
        }
        LOG_INFO("[catalog] {} loaded (shelves={})", name, state.page->shelves.size());
    } else {
        state.error = result.error().message;
        if (result.error().status != 0) {
            state.error += std::format(" (HTTP {})", result.error().status);
        }
        LOG_ERROR(
            "[catalog] {} failed: {} (status={}, transport={})", name, result.error().message, result.error().status,
            result.error().transport_code
        );
    }
}

void CatalogBrowser::suggest(std::string query) {
    m_suggestion_tasks.clear();
    m_suggestion_query = std::move(query);
    m_suggestions = {};

    if (m_suggestion_query.empty()) {
        m_suggestions_debounce.cancel();
    } else {
        m_suggestions_debounce.restart();
    }
}

CatalogChanges CatalogBrowser::update(std::chrono::steady_clock::time_point now) {
    auto changed = std::exchange(m_changes, {});

    if (m_suggestions_debounce.poll(now)) {
        const auto query = m_suggestion_query;

        TaskQueue::instance().enqueue(
            m_suggestion_tasks,
            [session = m_session, config = m_config, query, stop = m_suggestion_tasks.token()] {
                const YoutubeMusicClient client(session, config);
                return YoutubeMusicCatalog(client).suggestions(query, {.auth = MusicAuth::Anonymous}, stop);
            },
            [this](auto outcome) {
                auto result = youtube_result(std::move(outcome));
                if (result) {
                    m_suggestions = std::move(*result);
                } else {
                    LOG_ERROR("[catalog] suggestions failed: {}", result.error().message);
                }
                m_changes.suggestions = true;
            }
        );
    }

    prune_searches();
    return changed;
}
