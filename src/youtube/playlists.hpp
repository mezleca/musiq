#pragma once

#include "error.hpp"
#include "schema/playlist.hpp"
#include "schema/catalog.hpp"

class YoutubeMusicClient;

class YoutubeMusicPlaylists {
public:
    explicit YoutubeMusicPlaylists(const YoutubeMusicClient& client);

    YoutubeResult<MusicPage> library(const MusicRequestOptions& options = {}) const;

    // returns details and one track page, further pages are fetched explicitly through more()
    YoutubeResult<MusicPlaylist> get(std::string_view playlist_id, const MusicRequestOptions& options = {}) const;
    YoutubeResult<MusicPlaylist> get_album(const MusicBrowseRequest& request, const MusicRequestOptions& options = {}) const;
    YoutubeResult<MusicPlaylistPage> more(const MusicContinuation& continuation) const;
    YoutubeResult<MusicPlaylistRecommendations>
    recommendations(std::string_view playlist_id, const MusicContinuation& continuation) const;

    // writes require an authenticated session and return the server status
    YoutubeResult<MusicPlaylistCreated>
    create(const MusicPlaylistCreateRequest& request, const MusicRequestOptions& options = {}) const;
    YoutubeResult<void> erase(std::string_view playlist_id, const MusicRequestOptions& options = {}) const;
    YoutubeResult<void> save(std::string_view playlist_id, const MusicRequestOptions& options = {}) const;
    YoutubeResult<void> unsave(std::string_view playlist_id, const MusicRequestOptions& options = {}) const;
    YoutubeResult<MusicPlaylistEditResult>
    add(const MusicPlaylistAddRequest& request, const MusicRequestOptions& options = {}) const;
    YoutubeResult<MusicPlaylistEditResult>
    remove(const MusicPlaylistRemoveRequest& request, const MusicRequestOptions& options = {}) const;
    YoutubeResult<MusicPlaylistEditResult>
    update(const MusicPlaylistUpdateRequest& request, const MusicRequestOptions& options = {}) const;

private:
    YoutubeResult<MusicPlaylist>
    read(std::string_view kind, std::string_view id, json body, const MusicRequestOptions& options) const;
    const YoutubeMusicClient& m_client;
};
