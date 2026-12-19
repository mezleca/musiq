#include "catalog.hpp"

#include <stdexcept>
#include <utility>
#include <type_traits>

void MusicPage::append(MusicPage page) {
    static_assert(std::is_nothrow_move_constructible_v<MusicShelf>);
    if (continuation && page.continuation && continuation->token == page.continuation->token) {
        page.continuation.reset();
    }

    // moving a shelf preserves its item buffer, including pointers held by existing card callbacks
    for (auto& shelf : page.shelves)
        shelves.push_back(std::move(shelf));
    continuation = std::move(page.continuation);
}

void MusicPage::set_scope(MusicRoute route, const MusicRequestOptions& options, std::string_view identity) {
    if (continuation) continuation->set_scope(route, options, identity);
    for (auto& shelf : shelves) {
        if (shelf.continuation) shelf.continuation->set_scope(route, options, identity);
    }
}

std::string_view search_filter_params(MusicSearchFilter filter) {
    switch (filter) {
        case MusicSearchFilter::All:
            return {};
        case MusicSearchFilter::Songs:
            return "EgWKAQIIAWoMEA4QChADEAQQCRAF";
        case MusicSearchFilter::Videos:
            return "EgWKAQIQAWoMEA4QChADEAQQCRAF";
        case MusicSearchFilter::Albums:
            return "EgWKAQIYAWoMEA4QChADEAQQCRAF";
        case MusicSearchFilter::Artists:
            return "EgWKAQIgAWoMEA4QChADEAQQCRAF";
        case MusicSearchFilter::Playlists:
            return "Eg-KAQwIABAAGAAgACgBMABqChAEEAMQCRAFEAo%3D";
        case MusicSearchFilter::Profiles:
            return "EgWKAQJYAWoMEA4QChADEAQQCRAF";
    }
    return {};
}

void to_json(json& data, const MusicSearchRequest& value) {
    data = {{"query", value.query}};
    if (const auto params = search_filter_params(value.filter); !params.empty()) data["params"] = params;
}

void to_json(json& data, const MusicBrowseRequest& value) {
    data = {{"browseId", value.browse_id}};
    if (!value.params.empty()) data["params"] = value.params;
}

static void append_catalog_item(const json& entry, std::vector<MusicItem>& items) {
    for (const auto key : {"musicResponsiveListItemRenderer", "musicTwoRowItemRenderer"}) {
        const auto item = entry.find(key);
        if (item != entry.end()) {
            items.push_back(item->get<MusicItem>());
            return;
        }
    }
}

static std::vector<MusicItem> catalog_items(const json& contents) {
    std::vector<MusicItem> items;
    items.reserve(contents.size());
    for (const auto& entry : contents) {
        append_catalog_item(entry, items);
    }
    return items;
}

static std::optional<MusicBrowseRequest> shelf_browse(const json& renderer) {
    static const auto paths = {
        json::json_pointer(
            "/header/musicCarouselShelfBasicHeaderRenderer/moreContentButton/buttonRenderer/navigationEndpoint/browseEndpoint"
        ),
        json::json_pointer("/header/musicCarouselShelfBasicHeaderRenderer/title/runs/0/navigationEndpoint/browseEndpoint"),
        json::json_pointer("/title/runs/0/navigationEndpoint/browseEndpoint"),
    };
    for (const auto& path : paths) {
        if (!renderer.contains(path)) continue;
        const auto& endpoint = renderer.at(path);
        auto id = endpoint.value("browseId", std::string{});
        if (!id.empty()) return MusicBrowseRequest{std::move(id), endpoint.value("params", std::string{})};
    }
    return std::nullopt;
}

static std::vector<MusicThumbnail> artist_avatar(const std::vector<MusicThumbnail>& thumbnails) {
    for (const auto& image : thumbnails) {
        const auto& url = image.url;
        if (!url.starts_with("https://yt3.googleusercontent.com/") && !url.starts_with("https://lh3.googleusercontent.com/")) {
            continue;
        }
        const auto suffix = "=w" + std::to_string(image.width) + "-h" + std::to_string(image.height) + "-p-l90-rj";
        // request the same square crop as artist cards from the shared image source
        if (image.width > image.height && image.height > 0 && url.ends_with(suffix)) {
            return {{url.substr(0, url.size() - suffix.size()) + "=w512-h512-p-l90-rj", 512, 512}};
        }
    }
    return {};
}

static std::optional<MusicChannelHeader> channel_header(const json& data) {
    static const json::json_pointer immersive("/header/musicImmersiveHeaderRenderer");
    static const auto paths = {
        immersive,
        json::json_pointer("/header/musicVisualHeaderRenderer"),
    };
    static const json::json_pointer subscribers("/subscriptionButton/subscribeButtonRenderer/subscriberCountText");
    static const json::json_pointer long_subscribers("/subscriptionButton/subscribeButtonRenderer/longSubscriberCountText");
    static const json::json_pointer thumbnails("/thumbnail/musicThumbnailRenderer/thumbnail/thumbnails");
    static const json::json_pointer foreground("/foregroundThumbnail/musicThumbnailRenderer/thumbnail/thumbnails");
    for (const auto& path : paths) {
        if (!data.contains(path)) continue;
        const auto& renderer = data.at(path);
        MusicChannelHeader header;
        if (renderer.contains("title")) header.title = music_text(renderer.at("title"));
        if (renderer.contains(long_subscribers)) {
            header.subscribers = music_text(renderer.at(long_subscribers));
        } else if (renderer.contains(subscribers)) {
            header.subscribers = music_text(renderer.at(subscribers));
        }
        if (renderer.contains("monthlyListenerCount")) {
            header.monthly_listeners = music_text(renderer.at("monthlyListenerCount"));
        }
        if (renderer.contains(foreground)) renderer.at(foreground).get_to(header.avatar_thumbnails);
        if (header.avatar_thumbnails.empty() && renderer.contains(thumbnails)) {
            auto artwork = renderer.at(thumbnails).get<std::vector<MusicThumbnail>>();
            if (path == immersive) header.avatar_thumbnails = artist_avatar(artwork);
            // exclude banners from the header's shared thumbnail field
            std::erase_if(artwork, [](const auto& image) { return image.width <= 0 || image.width != image.height; });
            if (!artwork.empty()) header.avatar_thumbnails = std::move(artwork);
        }
        return header;
    }
    return std::nullopt;
}

static void append_shelf(const json& entry, std::vector<MusicShelf>& shelves) {
    const auto section = entry.find("itemSectionRenderer");
    if (section != entry.end()) {
        MusicShelf shelf;
        const auto& items = section->at("contents");
        shelf.items = catalog_items(items);
        shelf.continuation = music_continuation(*section);
        if (!shelf.continuation && !items.empty()) shelf.continuation = music_continuation_item(items.back());
        if (!shelf.items.empty() || shelf.continuation) shelves.push_back(std::move(shelf));
        return;
    }
    const auto card = entry.find("musicCardShelfRenderer");
    if (card != entry.end()) {
        MusicShelf shelf;
        const json::json_pointer title("/header/musicCardShelfHeaderBasicRenderer/title");
        shelf.title = card->contains(title) ? music_text(card->at(title)) : "Top result";
        shelf.items.push_back(card->get<MusicItem>());
        const auto contents = card->find("contents");
        if (contents != card->end()) {
            for (const auto& item : *contents) {
                append_catalog_item(item, shelf.items);
            }
        }
        shelves.push_back(std::move(shelf));
        return;
    }
    for (const auto key : {"musicShelfRenderer", "musicPlaylistShelfRenderer", "musicCarouselShelfRenderer", "gridRenderer"}) {
        const auto renderer = entry.find(key);
        if (renderer == entry.end()) continue;

        const auto items = renderer->find(std::string_view(key) == "gridRenderer" ? "items" : "contents");
        if (items == renderer->end()) return;

        static const json::json_pointer carousel_title("/header/musicCarouselShelfBasicHeaderRenderer/title");
        static const json::json_pointer grid_title("/header/gridHeaderRenderer/title");
        MusicShelf shelf;
        shelf.carousel = std::string_view(key) == "musicCarouselShelfRenderer";
        const auto title = renderer->find("title");
        if (title != renderer->end()) {
            shelf.title = music_text(*title);
        } else if (renderer->contains(carousel_title)) {
            shelf.title = music_text(renderer->at(carousel_title));
        } else if (renderer->contains(grid_title)) {
            shelf.title = music_text(renderer->at(grid_title));
        }
        shelf.items = catalog_items(*items);
        shelf.continuation = music_continuation(*renderer);
        if (!shelf.continuation && !items->empty()) shelf.continuation = music_continuation_item(items->back());
        shelf.browse = shelf_browse(*renderer);
        shelves.push_back(std::move(shelf));
        return;
    }
}

void from_json(const json& data, MusicPage& value) {
    MusicPage page;
    page.channel_header = channel_header(data);
    bool found = false;
    const auto append_sections = [&page](const json& entries) {
        for (const auto& entry : entries) {
            if (auto continuation = music_continuation_item(entry)) {
                page.continuation = std::move(continuation);
            } else {
                append_shelf(entry, page.shelves);
            }
        }
    };
    static const auto paths = {
        json::json_pointer("/contents/tabbedSearchResultsRenderer/tabs/0/tabRenderer/content/sectionListRenderer"),
        json::json_pointer("/contents/sectionListRenderer"),
        json::json_pointer("/contents/singleColumnBrowseResultsRenderer/tabs/0/tabRenderer/content/sectionListRenderer"),
        json::json_pointer("/contents/twoColumnBrowseResultsRenderer/tabs/0/tabRenderer/content/sectionListRenderer"),
        json::json_pointer("/contents/twoColumnBrowseResultsRenderer/secondaryContents/sectionListRenderer"),
        json::json_pointer("/continuationContents/sectionListContinuation")
    };
    for (const auto& pointer : paths) {
        if (!data.contains(pointer)) continue;
        found = true;
        const auto& section = data.at(pointer);
        if (const auto contents = section.find("contents"); contents != section.end()) append_sections(*contents);
        auto continuation = music_continuation(section);
        if (continuation && !page.continuation) page.continuation = std::move(continuation);
    }

    for (const auto key : {"onResponseReceivedActions", "onResponseReceivedCommands", "onResponseReceivedEndpoints"}) {
        const auto actions = data.find(key);
        if (actions == data.end()) continue;
        const json::json_pointer items("/appendContinuationItemsAction/continuationItems");
        for (const auto& action : *actions) {
            if (!action.contains(items)) continue;
            found = true;
            const auto& entries = action.at(items);
            append_sections(entries);
            auto tracks = catalog_items(entries);
            if (!tracks.empty()) page.shelves.push_back({.items = std::move(tracks)});
        }
    }

    static const auto continuation_paths = {
        json::json_pointer("/continuationContents/musicShelfContinuation"),
        json::json_pointer("/continuationContents/musicPlaylistShelfContinuation"),
        json::json_pointer("/continuationContents/gridContinuation")
    };
    for (const auto& pointer : continuation_paths) {
        if (!data.contains(pointer)) continue;
        found = true;
        const auto& section = data.at(pointer);
        MusicShelf shelf;
        const auto& items = section.at(pointer.back() == "gridContinuation" ? "items" : "contents");
        shelf.items = catalog_items(items);
        shelf.continuation = music_continuation(section);
        if (!shelf.continuation && !items.empty()) shelf.continuation = music_continuation_item(items.back());
        page.continuation = shelf.continuation;
        page.shelves.push_back(std::move(shelf));
    }

    if (!found) throw std::invalid_argument("unsupported catalog page layout");
    value = std::move(page);
}

void from_json(const json& data, MusicSuggestions& value) {
    MusicSuggestions suggestions;
    const auto contents = data.find("contents");
    if (contents == data.end() || contents->is_null()) {
        value = {};
        return;
    }
    for (const auto& entry : *contents) {
        const auto section = entry.find("searchSuggestionsSectionRenderer");
        if (section == entry.end()) continue;
        for (const auto& item : section->at("contents")) {
            const auto history = item.find("historySuggestionRenderer");
            const auto query = item.find("searchSuggestionRenderer");
            if (history != item.end() || query != item.end()) {
                const auto& suggestion = history != item.end() ? *history : *query;
                auto query_text = suggestion.at("navigationEndpoint").at("searchEndpoint").at("query").get<std::string>();
                suggestions.queries.push_back({std::move(query_text), history != item.end()});
            }
        }
    }
    value = std::move(suggestions);
}
