#pragma once

#include "common.hpp"
#include "continuation.hpp"

// ref: https://ytmusicapi.readthedocs.io/en/stable/reference/browsing.html
struct MusicBrowseRequest {
    std::string browse_id;
    std::string params;

    bool operator==(const MusicBrowseRequest&) const = default;
};

struct MusicShelf {
    std::string title;
    std::vector<MusicItem> items;
    std::optional<MusicContinuation> continuation;
    bool carousel = false;
    // the section links can share an ID and differ only in params
    std::optional<MusicBrowseRequest> browse;
};

struct MusicChannelHeader {
    std::string title;
    std::string subscribers;
    std::string monthly_listeners;
    std::vector<MusicThumbnail> thumbnails;
};

struct MusicPage {
    void set_scope(MusicRoute route, const MusicRequestOptions& options, std::string_view identity);
    void append(MusicPage page);
    void group_search_results();

    std::vector<MusicShelf> shelves;
    std::optional<MusicContinuation> continuation;
    std::optional<MusicChannelHeader> channel_header;
};

// ref: https://ytmusicapi.readthedocs.io/en/stable/reference/search.html#ytmusicapi.YTMusic.search
enum class MusicSearchFilter : uint8_t {
    All,
    Songs,
    Videos,
    Albums,
    Artists,
    Playlists,
};

struct MusicSearchRequest {
    std::string query;
    MusicSearchFilter filter = MusicSearchFilter::All;
};

std::string_view search_filter_params(MusicSearchFilter filter);

struct MusicQuerySuggestion {
    std::string query;
    bool history = false;
};

// ref: https://ytmusicapi.readthedocs.io/en/stable/reference/search.html#ytmusicapi.YTMusic.get_search_suggestions
struct MusicSuggestions {
    std::vector<MusicQuerySuggestion> queries;
};

void to_json(json& data, const MusicSearchRequest& value);
void to_json(json& data, const MusicBrowseRequest& value);
void from_json(const json& data, MusicPage& value);
void from_json(const json& data, MusicSuggestions& value);
