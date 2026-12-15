#include "media.hpp"
#include "../youtube/schema/common.hpp"
#include "../http/http-client.hpp"
#include "log.hpp"

#include <cpr/session.h>
#include <algorithm>
#include <chrono>
#include <utility>

using namespace utils::media;

bool utils::media::is_playlist_destination(const MusicEndpoint& endpoint) {
    return endpoint.video_id.empty() &&
           (is_album(endpoint) || endpoint.page_type == "MUSIC_PAGE_TYPE_PLAYLIST" || endpoint.browse_id.starts_with("VL"));
}

std::string utils::media::subtitle_part(const MusicItem& item, int index) {
    std::string text;
    for (const auto& run : item.subtitle) {
        if (run.text == " • " || run.text == " · ") {
            if (index == 0) break;
            --index;
        } else if (index == 0) {
            text += run.text;
        }
    }

    return text;
}

std::string utils::media::media_type(const MusicItem& item) {
    if (!item.type.empty()) return item.type;
    if (!is_playlist_destination(item.endpoint)) return {};
    return is_album(item.endpoint) ? "Album" : "Playlist";
}

std::string utils::media::media_artist(const MusicItem& item) {
    // prefer linked creators, falling back to the artist segment when the response has no channel link
    std::string artist;
    for (const auto& run : item.subtitle) {
        if (!run.endpoint.browse_id.starts_with("UC")) continue;
        if (!artist.empty()) artist += ", ";
        artist += run.text;
    }

    if (!artist.empty()) return artist;

    auto first = subtitle_part(item);
    if (!item.type.empty()) {
        first = subtitle_part(item, 1);
    }

    if (first.size() == 4 && first.find_first_not_of("0123456789") == std::string::npos) return {};
    if (const auto* album = media_album(item); album && first == album->text) return {};

    return first;
}

const MusicTextRun* utils::media::media_album(const MusicItem& item) {
    const auto album_link = [](const MusicTextRun& run) {
        return !run.text.empty() && !run.endpoint.browse_id.empty() && is_album(run.endpoint);
    };
    if (album_link(item.album)) return &item.album;

    const auto album = std::ranges::find_if(item.subtitle, album_link);
    return album == item.subtitle.end() ? nullptr : &*album;
}

const MusicThumbnail* utils::media::select_thumbnail(std::span<const MusicThumbnail> thumbnails, float pixel_size) {
    const MusicThumbnail* selected = nullptr;
    int selected_extent = 0;

    for (const auto& candidate : thumbnails) {
        if (candidate.url.empty()) continue;

        const int extent = std::min(candidate.width, candidate.height);
        if (!selected) {
            selected = &candidate;
            selected_extent = extent;
            continue;
        }

        const bool closer =
            selected_extent < pixel_size ? extent > selected_extent : extent >= pixel_size && extent < selected_extent;
        if (closer) {
            selected = &candidate;
            selected_extent = extent;
        }
    }

    return selected;
}

std::string utils::media::fetch_thumbnail(const std::string& url, std::stop_token stop) {
    if (stop.stop_requested()) {
        return {};
    }

    // keep libcurl's connection pool alive across downloads on the same worker
    thread_local cpr::Session session;
    auto* handle = session.GetCurlHolder()->handle;

#if defined(__linux__)
    static const bool can_cache_certificates = [] {
        const auto* version = curl_version_info(CURLVERSION_NOW);
        return version->version_num >= 0x075700 && version->ssl_version &&
               std::string_view(version->ssl_version).starts_with("OpenSSL/");
    }();
    if (can_cache_certificates) {
        // openssl skips its certificate cache when native ca loading is requested
        curl_easy_setopt(handle, CURLOPT_SSL_OPTIONS, 0L);
    }
#endif

    // allow cookies during redirects without passing them to the next download
    const auto result = curl_easy_setopt(handle, CURLOPT_COOKIELIST, "ALL");
    if (result != CURLE_OK) {
        LOG_ERROR("[artwork] could not clear thumbnail session cookies: {}", curl_easy_strerror(result));
        return {};
    }

    session.SetUrl(cpr::Url{url});
    session.SetTimeout(cpr::Timeout{std::chrono::seconds(10)});
    session.SetConnectTimeout(cpr::ConnectTimeout{std::chrono::seconds(5)});
    session.SetRedirect(cpr::Redirect{true});
    session.SetProgressCallback(cpr::ProgressCallback{[stop](auto, auto, auto, auto, intptr_t) {
        return !stop.stop_requested();
    }});

    auto response = session.Get();
    if (stop.stop_requested()) {
        return {};
    }
    if (!http::successful(response)) {
        LOG_ERROR(
            "[artwork] thumbnail download failed (status={}, transport={}): {}", response.status_code,
            static_cast<int>(response.error.code), url
        );
        return {};
    }

    return std::move(response.text);
}
