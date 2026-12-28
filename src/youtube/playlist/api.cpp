#include "api.hpp"
#include "youtube/client.hpp"
#include "youtube/catalog/api.hpp"
#include "utils/log.hpp"

#include <algorithm>
#include <utility>

YoutubeMusicPlaylists::YoutubeMusicPlaylists(const YoutubeMusicClient& client) : m_client(client) {}

static MusicRequestOptions write_options(MusicRequestOptions options) {
    options.auth = MusicAuth::Required;
    return options;
}

static YoutubeResult<MusicPlaylistEditResult>
edit_playlist(const YoutubeMusicClient& client, json request, const MusicRequestOptions& options, const char* failure) {
    auto result =
        youtube_parse<MusicPlaylistEditResult>(client.post("browse/edit_playlist", std::move(request), write_options(options)));
    if (result && result->status.find("SUCCEEDED") == std::string::npos) {
        return youtube_error(YoutubeErrorKind::Api, result->status.empty() ? failure : result->status);
    }
    return result;
}

YoutubeResult<MusicPage> YoutubeMusicPlaylists::library(const MusicRequestOptions& options) const {
    return YoutubeMusicCatalog(m_client).browse({.browse_id = "FEmusic_liked_playlists", .params = {}}, write_options(options));
}

YoutubeResult<MusicPlaylist> YoutubeMusicPlaylists::get(std::string_view playlist_id, const MusicRequestOptions& options) const {
    if (playlist_id.empty()) return youtube_error(YoutubeErrorKind::Api, "playlist id required");

    return read("playlist", playlist_write_id(playlist_id), MusicPlaylistRequest{std::string(playlist_id)}, options);
}

YoutubeResult<MusicPlaylist>
YoutubeMusicPlaylists::get_album(const MusicBrowseRequest& request, const MusicRequestOptions& options) const {
    if (request.browse_id.empty()) return youtube_error(YoutubeErrorKind::Api, "album id required");

    auto album = read("album", request.browse_id, request, options);
    if (!album || album->continuation) return album;

    // YouTube Music can show the studio duration but link to the music video.
    // fetch the playlist linked by that row to look up the studio recording.
    const auto video = std::ranges::find_if(album->tracks, [](const MusicItem& track) {
        return track.endpoint.music_video && !track.endpoint.playlist_id.empty();
    });
    if (video == album->tracks.end()) return album;

    const auto playlist_id = playlist_write_id(video->endpoint.playlist_id);
    auto audio = get(playlist_id, options);

    // positional matching requires two complete lists of the same size
    if (!audio || audio->continuation || audio->tracks.size() != album->tracks.size()) return album;

    for (std::size_t index = 0; index < album->tracks.size(); ++index) {
        auto& track = album->tracks[index];
        if (!track.endpoint.music_video || playlist_write_id(track.endpoint.playlist_id) != playlist_id) continue;

        auto& source = audio->tracks[index];
        if (track.title.empty() || track.title != source.title) continue;
        if (!source.available || source.endpoint.music_video || source.endpoint.video_id.empty() ||
            source.endpoint.video_id == track.endpoint.video_id) {
            continue;
        }

        // replace playback and like data while keeping the album metadata
        track.endpoint.video_id = std::move(source.endpoint.video_id);
        track.endpoint.params = std::move(source.endpoint.params);
        track.endpoint.music_video = false;
        track.liked = source.liked;
    }

    return album;
}

YoutubeResult<MusicPlaylist>
YoutubeMusicPlaylists::read(std::string_view kind, std::string_view id, json body, const MusicRequestOptions& options) const {
    LOG_INFO("[{}] loading {}", kind, id);
    const auto resolved = m_client.request_options(options);
    auto result = youtube_parse<MusicPlaylist>(m_client.post("browse", std::move(body), resolved));
    if (result) {
        if (result->id.empty()) result->id = id;
        if (result->continuation) result->continuation->set_scope(MusicRoute::Playlist, resolved, m_client.identity());
        if (result->recommendations_continuation) {
            result->recommendations_continuation->set_scope(MusicRoute::Playlist, resolved, m_client.identity());
        }
        LOG_INFO("[{}] loaded {} (tracks={})", kind, result->id, result->tracks.size());
    }

    return result;
}

YoutubeResult<MusicPlaylistRecommendations>
YoutubeMusicPlaylists::recommendations(std::string_view playlist_id, const MusicContinuation& continuation) const {
    if (playlist_id.empty() || continuation.route != MusicRoute::Playlist) {
        return youtube_error(YoutubeErrorKind::Api, "playlist recommendations require a playlist continuation");
    }

    if (!continuation.owned_by(m_client.identity())) {
        return youtube_error(YoutubeErrorKind::Authentication, "continuation belongs to another channel");
    }

    // send both initial and reload tokens with the original playlist browse body
    const auto options = continuation.request_options();
    auto result = youtube_parse<MusicPlaylistRecommendations>(m_client.post(
        "browse", MusicPlaylistRequest{std::string(playlist_id)}, options, {},
        {{"ctoken", continuation.token}, {"continuation", continuation.token}, {"type", "next"}}
    ));

    if (result && result->reload) {
        result->reload->set_scope(MusicRoute::Playlist, options, m_client.identity());
    }

    return result;
}

YoutubeResult<MusicPlaylistPage> YoutubeMusicPlaylists::more(const MusicContinuation& continuation) const {
    if (continuation.route != MusicRoute::Playlist) return youtube_error(YoutubeErrorKind::Api, "not a playlist continuation");
    if (!continuation.owned_by(m_client.identity())) {
        return youtube_error(YoutubeErrorKind::Authentication, "continuation belongs to another channel");
    }

    const auto options = continuation.request_options();
    auto response = continuation.in_body
                        ? m_client.post("browse", {{"continuation", continuation.token}}, options)
                        : m_client.post(
                              "browse", json::object(), options, {},
                              {{"ctoken", continuation.token}, {"continuation", continuation.token}, {"type", "next"}}
                          );
    auto result = youtube_parse<MusicPlaylistPage>(std::move(response));
    if (result && result->continuation) result->continuation->set_scope(MusicRoute::Playlist, options, m_client.identity());
    if (!result) LOG_ERROR("[playlist] pagination failed: {} (status={})", result.error().message, result.error().status);

    return result;
}

YoutubeResult<MusicPlaylistCreated>
YoutubeMusicPlaylists::create(const MusicPlaylistCreateRequest& request, const MusicRequestOptions& options) const {
    if (request.title.empty()) return youtube_error(YoutubeErrorKind::Api, "playlist title required");
    if (request.title.find_first_of("<>") != std::string::npos) {
        return youtube_error(YoutubeErrorKind::Api, "playlist title contains invalid characters");
    }

    auto result = youtube_parse<MusicPlaylistCreated>(m_client.post("playlist/create", request, write_options(options)));
    if (!result) return std::unexpected(std::move(result.error()));
    if (result->id.empty()) {
        return youtube_error(YoutubeErrorKind::Api, result->status.empty() ? "playlist creation failed" : result->status);
    }

    LOG_INFO("[playlist] created {}", result->id);
    return result;
}

YoutubeResult<void> YoutubeMusicPlaylists::erase(std::string_view playlist_id, const MusicRequestOptions& options) const {
    playlist_id = playlist_write_id(playlist_id);
    if (playlist_id.empty()) {
        return youtube_error(YoutubeErrorKind::Api, "playlist id required");
    }

    auto result = m_client.post("playlist/delete", {{"playlistId", playlist_id}}, write_options(options));
    if (!result) {
        return std::unexpected(std::move(result.error()));
    }

    const auto& data = result->data;
    if (!data.is_object()) {
        return youtube_error(YoutubeErrorKind::Parse, "invalid playlist deletion response", result->status);
    }

    if (const auto status = data.find("status"); status != data.end() && *status != "STATUS_SUCCEEDED") {
        return youtube_error(YoutubeErrorKind::Api, "playlist deletion failed", result->status);
    }

    LOG_INFO("[playlist] deleted {}", playlist_id);
    return {};
}

static YoutubeResult<void> set_playlist_saved(
    const YoutubeMusicClient& client, std::string_view playlist_id, bool saved, const MusicRequestOptions& options
) {
    playlist_id = playlist_write_id(playlist_id);
    if (playlist_id.empty()) return youtube_error(YoutubeErrorKind::Api, "playlist id required");

    const auto endpoint = saved ? "like/like" : "like/removelike";
    auto result = client.post(endpoint, {{"target", {{"playlistId", playlist_id}}}}, write_options(options));
    if (!result) return std::unexpected(std::move(result.error()));

    const auto& data = result->data;
    if (!data.is_object()) {
        return youtube_error(YoutubeErrorKind::Parse, "invalid playlist library response", result->status);
    }

    const auto actions = data.find("actions");
    if (actions != data.end() && actions->is_array()) {
        for (const auto& action : *actions) {
            if (action.contains("showEngagementPanelEndpoint")) {
                return youtube_error(
                    YoutubeErrorKind::Api,
                    saved ? "saving this playlist requires account interaction"
                          : "playlist library removal requires account interaction",
                    result->status
                );
            }
        }
    }

    if (const auto status = data.find("status"); status != data.end() && *status != "STATUS_SUCCEEDED") {
        return youtube_error(
            YoutubeErrorKind::Api, saved ? "could not save playlist to library" : "playlist library removal failed",
            result->status
        );
    }
    return {};
}

YoutubeResult<void> YoutubeMusicPlaylists::save(std::string_view playlist_id, const MusicRequestOptions& options) const {
    return set_playlist_saved(m_client, playlist_id, true, options);
}

YoutubeResult<void> YoutubeMusicPlaylists::unsave(std::string_view playlist_id, const MusicRequestOptions& options) const {
    return set_playlist_saved(m_client, playlist_id, false, options);
}

YoutubeResult<MusicPlaylistEditResult>
YoutubeMusicPlaylists::add(const MusicPlaylistAddRequest& request, const MusicRequestOptions& options) const {
    if (request.playlist_id.empty()) return youtube_error(YoutubeErrorKind::Api, "playlist id required");
    if (request.video_ids.empty()) return youtube_error(YoutubeErrorKind::Api, "no videos to add");

    auto result = edit_playlist(m_client, request, options, "playlist add failed");
    if (!result) return result;

    LOG_INFO("[playlist] added {} track(s)", request.video_ids.size());
    return result;
}

YoutubeResult<MusicPlaylistEditResult>
YoutubeMusicPlaylists::remove(const MusicPlaylistRemoveRequest& request, const MusicRequestOptions& options) const {
    if (request.playlist_id.empty()) {
        return youtube_error(YoutubeErrorKind::Api, "playlist id required");
    }

    if (request.entries.empty()) {
        return youtube_error(YoutubeErrorKind::Api, "no playlist entries to remove");
    }

    for (const auto& entry : request.entries) {
        if (entry.video_id.empty() || entry.set_video_id.empty()) {
            return youtube_error(YoutubeErrorKind::Api, "removal requires video and set video ids");
        }
    }

    auto result = edit_playlist(m_client, request, options, "playlist removal failed");
    if (!result) return result;

    LOG_INFO("[playlist] removed {} track(s)", request.entries.size());
    return result;
}

YoutubeResult<MusicPlaylistEditResult>
YoutubeMusicPlaylists::update(const MusicPlaylistUpdateRequest& request, const MusicRequestOptions& options) const {
    if (request.playlist_id.empty()) return youtube_error(YoutubeErrorKind::Api, "playlist id required");

    const bool sets_thumbnail = request.thumbnail_path || request.thumbnail_blob_id;
    if (request.remove_thumbnail && sets_thumbnail) {
        return youtube_error(YoutubeErrorKind::Api, "cannot set and remove the playlist cover together");
    }

    if (!request.title && !request.description && !request.privacy && !sets_thumbnail && !request.remove_thumbnail) {
        return youtube_error(YoutubeErrorKind::Api, "no playlist changes");
    }

    if (request.title && request.title->empty()) {
        return youtube_error(YoutubeErrorKind::Api, "playlist title required");
    }

    auto update = request;
    if (update.thumbnail_path) {
        auto uploaded = m_client.upload_playlist_thumbnail(*update.thumbnail_path);
        if (!uploaded) return std::unexpected(std::move(uploaded.error()));
        update.thumbnail_blob_id = std::move(*uploaded);
        update.thumbnail_path.reset();
    }

    auto result = edit_playlist(m_client, update, options, "playlist update failed");
    if (!result) return result;

    LOG_INFO("[playlist] updated {}", request.playlist_id);
    return result;
}
