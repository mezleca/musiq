#include "catalog-browser.hpp"
#include "catalog.hpp"
#include "client.hpp"
#include "playlists.hpp"
#include "../utils/log.hpp"

#include <format>
#include <algorithm>
#include <utility>

CatalogBrowser::CatalogBrowser(YoutubeMusicConfig config) : m_config(std::move(config)) {}

void CatalogBrowser::set_session(const YoutubeMusicSession& session) {
    m_pages.clear();
    m_channel_tasks.clear();
    select_channel_section(std::nullopt);
    m_channel_sections.clear();

    m_changes = {};
    m_session = session;
    m_home = {};
    m_channel = {};
    m_channel_request = {};
    m_searches.clear();
    m_query.clear();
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
    m_tasks.enqueue(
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

const CatalogPageState& CatalogBrowser::search_state() const {
    static const CatalogPageState empty;
    const auto entry = std::ranges::find(m_searches, m_query, &CatalogSearch::query);
    return entry == m_searches.end() ? empty : entry->state;
}

void CatalogBrowser::queue_page(std::string query, CatalogPageState& state) {
    state.loading = true;
    state.error.clear();

    LOG_INFO("[catalog] loading {}", query.empty() ? "home" : "search");

    m_tasks.enqueue(
        m_pages,
        [session = m_session, config = m_config, query] {
            const YoutubeMusicClient client(session, config);
            const YoutubeMusicCatalog catalog(client);
            return query.empty() ? catalog.browse({.browse_id = "FEmusic_home"}) : catalog.search({.query = query});
        },
        [this, query](auto result) { accept_page(query, false, youtube_result(std::move(result))); }
    );
}

void CatalogBrowser::home(bool refresh) {
    if (!m_home.loading && (refresh || !m_home.page)) queue_page({}, m_home);
}

bool CatalogBrowser::more_home() {
    if (m_home.loading || !m_home.error.empty() || !m_home.page || !m_home.page->continuation) return false;

    m_home.loading = true;

    m_tasks.enqueue(
        m_pages,
        [session = m_session, config = m_config, continuation = *m_home.page->continuation] {
            const YoutubeMusicClient client(session, config);
            return YoutubeMusicCatalog(client).more(continuation);
        },
        [this](auto result) { accept_page({}, true, youtube_result(std::move(result))); }
    );

    return true;
}

void CatalogBrowser::search(std::string query, bool refresh) {
    m_query = std::move(query);
    if (m_query.empty()) {
        return;
    }

    const auto entry = std::ranges::find(m_searches, m_query, &CatalogSearch::query);
    if (entry == m_searches.end()) {
        m_searches.push_back({m_query, {}});
    } else if (entry != m_searches.end() - 1) {
        auto search = std::move(*entry);
        m_searches.erase(entry);
        m_searches.push_back(std::move(search));
    }

    auto& state = m_searches.back().state;
    if (!state.loading && (refresh || !state.page)) {
        queue_page(m_query, state);
    }
}

void CatalogBrowser::channel(MusicBrowseRequest request, bool refresh) {
    if (request != m_channel_request) {
        m_channel_tasks.clear();
        m_channel = {};
        m_channel_request = request;
    }
    if (m_channel.loading || (!refresh && m_channel.page)) return;

    select_channel_section(std::nullopt);
    m_channel_sections.clear();
    m_channel.loading = true;
    m_channel.error.clear();
    m_tasks.enqueue(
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

bool CatalogBrowser::select_channel_section(const std::optional<MusicBrowseRequest>& request) {
    if (request == m_channel_section_request) return false;

    // cancel the old request before switching the state its callback would update
    m_channel_section_tasks.clear();
    // keep completed rows so a canceled continuation can resume from the same token
    if (m_channel_section_request && m_channel_section.page) {
        m_channel_section.loading = false;
        m_channel_sections.emplace_back(std::move(*m_channel_section_request), std::move(m_channel_section));
    }

    m_channel_section = {};
    m_channel_section_request = request;
    m_changes.channel = true;
    if (request) {
        const auto cached = std::ranges::find_if(m_channel_sections, [&](const auto& entry) { return entry.first == *request; });
        if (cached != m_channel_sections.end()) {
            m_channel_section = std::move(cached->second);
            m_channel_sections.erase(cached);
        } else {
            load_channel_section();
        }
    }
    return true;
}

bool CatalogBrowser::more_channel_section() {
    const auto& state = m_channel_section;
    if (state.loading || !state.error.empty() || !state.page || !state.page->continuation) return false;

    load_channel_section(state.page->continuation);
    return true;
}

void CatalogBrowser::load_channel_section(std::optional<MusicContinuation> continuation) {
    m_channel_section.loading = true;
    const bool append = continuation.has_value();
    const bool playlist = !append && m_channel_section_request->browse_id.starts_with("VL");

    m_tasks.enqueue(
        m_channel_section_tasks,
        [session = m_session, config = m_config, request = append ? std::nullopt : m_channel_section_request,
         continuation = std::move(continuation)] {
            const YoutubeMusicClient client(session, config);
            const YoutubeMusicCatalog catalog(client);
            return continuation ? catalog.more(*continuation) : catalog.browse(*request);
        },
        [this, append, playlist](auto outcome) {
            auto result = youtube_result(std::move(outcome));

            // the initial playlist's page token is for recommendations even when the track shelf has no token
            if (result && (playlist || !result->continuation)) {
                const auto shelf =
                    std::ranges::find_if(result->shelves, [](const MusicShelf& entry) { return entry.continuation.has_value(); });
                result->continuation = shelf == result->shelves.end() ? std::nullopt : shelf->continuation;
            }

            publish_page(m_channel_section, "channel section", append, std::move(result));
            m_changes.channel = true;
        }
    );
}

void CatalogBrowser::prune_searches() {
    for (auto entry = m_searches.begin(); m_searches.size() > 12 && entry != m_searches.end();) {
        if (entry->query != m_query && !entry->state.loading) {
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

void CatalogBrowser::accept_page(std::string query, bool append, YoutubeResult<MusicPage> result) {
    const bool home = query.empty();
    auto& state = home ? m_home : std::ranges::find(m_searches, query, &CatalogSearch::query)->state;
    publish_page(state, home ? "home" : "search", append, std::move(result));
    m_changes.home |= home;
    m_changes.search |= !home && query == m_query;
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

        m_tasks.enqueue(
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
