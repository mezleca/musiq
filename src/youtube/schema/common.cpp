#include "common.hpp"

#include <algorithm>
#include <charconv>
#include <stdexcept>
#include <utility>

std::string music_text(const json& data) {
    if (data.empty()) return {};
    const auto simple = data.find("simpleText");
    if (simple != data.end()) return simple->get<std::string>();
    const auto runs = data.find("runs");
    if (runs == data.end()) return {};
    std::string text;
    for (const auto& run : *runs) {
        text += run.at("text").get_ref<const std::string&>();
    }
    return text;
}

std::vector<MusicTextRun> music_text_runs(const json& data) {
    const auto runs = data.find("runs");
    if (runs != data.end()) return runs->get<std::vector<MusicTextRun>>();
    auto text = music_text(data);
    if (text.empty()) return {};
    return {{std::move(text), {}}};
}

std::int64_t music_number(const json& data) {
    if (data.is_number_integer()) return data.get<std::int64_t>();
    const auto& text = data.get_ref<const std::string&>();
    std::int64_t number;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
    if (error != std::errc{} || end != text.data() + text.size()) throw std::invalid_argument("invalid numeric field");
    return number;
}

std::optional<std::int64_t> music_optional_number(const json& data, std::string_view key) {
    const auto field = data.find(key);
    if (field == data.end() || field->is_null()) return std::nullopt;
    return music_number(*field);
}

void from_json(const json& data, MusicThumbnail& value) {
    value = {data.at("url").get<std::string>(), data.value("width", 0), data.value("height", 0)};
}

void from_json(const json& data, MusicEndpoint& value) {
    MusicEndpoint endpoint;
    const auto watch = data.find("watchEndpoint");
    if (watch != data.end()) {
        endpoint.video_id = watch->value("videoId", std::string{});
        endpoint.playlist_id = watch->value("playlistId", std::string{});
        endpoint.params = watch->value("params", std::string{});
        const json::json_pointer video_type("/watchEndpointMusicSupportedConfigs/watchEndpointMusicConfig/musicVideoType");
        if (watch->contains(video_type)) {
            const auto& type = watch->at(video_type);
            endpoint.music_video = type == "MUSIC_VIDEO_TYPE_OMV" || type == "MUSIC_VIDEO_TYPE_UGC";
        }
    }
    const auto watch_playlist = data.find("watchPlaylistEndpoint");
    if (watch_playlist != data.end() && watch_playlist->contains("playlistId")) {
        endpoint.playlist_id = watch_playlist->at("playlistId").get<std::string>();
        if (!endpoint.playlist_id.empty()) endpoint.browse_id = "VL" + endpoint.playlist_id;
    }
    const auto browse = data.find("browseEndpoint");
    if (browse != data.end()) {
        endpoint.browse_id = browse->at("browseId").get<std::string>();
        endpoint.params = browse->value("params", std::string{});
        static const json::json_pointer page_type(
            "/browseEndpointContextSupportedConfigs/browseEndpointContextMusicConfig/pageType"
        );
        if (browse->contains(page_type)) endpoint.page_type = browse->at(page_type).get<std::string>();
    }
    value = std::move(endpoint);
}

void from_json(const json& data, MusicTextRun& value) {
    value.text = data.at("text").get<std::string>();
    value.endpoint = music_optional<MusicEndpoint>(data, "navigationEndpoint").value_or(MusicEndpoint{});
}

bool music_track_liked(const json& data) {
    if (data.value("likeStatus", std::string{}) == "LIKE") {
        return true;
    }

    const json::json_pointer buttons_path("/menu/menuRenderer/topLevelButtons");
    const json::json_pointer status_path("/likeButtonRenderer/likeStatus");
    if (!data.contains(buttons_path)) {
        return false;
    }

    for (const auto& button : data.at(buttons_path)) {
        if (button.contains(status_path) && button.at(status_path) == "LIKE") {
            return true;
        }
    }

    return false;
}

void from_json(const json& data, MusicItem& value) {
    MusicItem item;
    item.available = data.value("musicItemRendererDisplayPolicy", std::string{}) != "MUSIC_ITEM_RENDERER_DISPLAY_POLICY_GREY_OUT";
    const auto columns = data.find("flexColumns");

    if (columns != data.end()) {
        const auto& first = columns->at(0).at("musicResponsiveListItemFlexColumnRenderer").at("text");
        item.title = music_text(first);
        const auto title_runs = first.find("runs");
        if (title_runs != first.end() && !title_runs->empty()) {
            item.endpoint = music_optional<MusicEndpoint>(title_runs->front(), "navigationEndpoint").value_or(MusicEndpoint{});
        }
        if (columns->size() > 1) {
            const auto& text = columns->at(1).at("musicResponsiveListItemFlexColumnRenderer").at("text");
            item.subtitle = music_text_runs(text);
        }

        const auto fixed = data.find("fixedColumns");
        if (fixed != data.end() && !fixed->empty()) {
            item.duration = music_text(fixed->at(0).at("musicResponsiveListItemFixedColumnRenderer").at("text"));
        }

        // album and duration columns vary by shelf, identify them by endpoint and text
        for (std::size_t index = 2; index < columns->size(); ++index) {
            const auto& text = columns->at(index).at("musicResponsiveListItemFlexColumnRenderer").at("text");
            const auto runs = text.find("runs");
            if (runs == text.end() || runs->empty()) continue;

            auto run = runs->front().get<MusicTextRun>();
            if (is_album(run.endpoint)) {
                item.album = std::move(run);
            } else if (
                item.duration.empty() && run.text.contains(':') && run.text.find_first_not_of("0123456789:") == std::string::npos
            ) {
                item.duration = std::move(run.text);
            }
        }
    } else {
        // two-row cards for albums and playlists use title, subtitle and thumbnailRenderer
        item.title = music_text(data.at("title"));
        const auto subtitle = data.find("subtitle");
        if (subtitle != data.end()) {
            item.subtitle = music_text_runs(*subtitle);
        }
    }

    auto navigation = data.find("navigationEndpoint");
    if (navigation == data.end()) navigation = data.find("onTap");
    if (navigation != data.end()) item.endpoint = navigation->get<MusicEndpoint>();

    // library cards expose ownership through a matching playlist editor destination
    const json::json_pointer menu_path("/menu/menuRenderer/items");
    const json::json_pointer editor_path("/menuNavigationItemRenderer/navigationEndpoint/playlistEditorEndpoint/playlistId");
    if (item.endpoint.browse_id.starts_with("VL") && data.contains(menu_path)) {
        const auto id = std::string_view(item.endpoint.browse_id).substr(2);
        for (const auto& entry : data.at(menu_path)) {
            if (!entry.contains(editor_path)) continue;
            const auto* editor_id = entry.at(editor_path).get_ptr<const std::string*>();
            if (editor_id && *editor_id == id) {
                item.playlist_owned = true;
                break;
            }
        }
    }

    const auto playlist_item = data.find("playlistItemData");
    if (playlist_item != data.end()) {
        item.endpoint.video_id = playlist_item->value("videoId", item.endpoint.video_id);
        item.playlist_set_video_id = playlist_item->value("playlistSetVideoId", std::string{});
    }

    static const json::json_pointer thumbnail("/thumbnail/musicThumbnailRenderer/thumbnail/thumbnails");
    static const json::json_pointer thumbnail_renderer("/thumbnailRenderer/musicThumbnailRenderer/thumbnail/thumbnails");

    // keep the item even when YouTube uses a thumbnail renderer we do not support
    if (data.contains(thumbnail)) {
        item.thumbnails = data.at(thumbnail).get<std::vector<MusicThumbnail>>();
    } else if (data.contains(thumbnail_renderer)) {
        item.thumbnails = data.at(thumbnail_renderer).get<std::vector<MusicThumbnail>>();
    }

    static constexpr std::string_view types[] = {"Song", "Video", "Album", "EP", "Single", "Playlist"};
    if (!item.subtitle.empty() && std::ranges::contains(types, item.subtitle.front().text)) {
        item.type = item.subtitle.front().text;
    }
    const auto is_views = [](std::string_view text) {
        return text.ends_with(" view") || text.ends_with(" views") || text.ends_with(" play") || text.ends_with(" plays");
    };
    for (const auto& run : item.subtitle) {
        if (is_views(run.text)) {
            item.views = run.text;
            break;
        }
    }
    if (item.views.empty() && columns != data.end()) {
        for (const auto& column : *columns) {
            const auto& text = column.at("musicResponsiveListItemFlexColumnRenderer").at("text");
            const auto runs = text.find("runs");
            if (runs == text.end()) continue;
            const auto view =
                std::ranges::find_if(*runs, [&](const json& run) { return is_views(run.value("text", std::string{})); });
            if (view != runs->end()) {
                item.views = view->at("text").get<std::string>();
                break;
            }
        }
    }

    item.liked = !item.endpoint.video_id.empty() && music_track_liked(data);

    value = std::move(item);
}
