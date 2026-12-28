#pragma once

#include "youtube/error.hpp"
#include "youtube/schema/catalog.hpp"

#include <cpr/parameters.h>
#include <stop_token>

class YoutubeMusicClient;

class YoutubeMusicCatalog {
public:
    explicit YoutubeMusicCatalog(const YoutubeMusicClient& client);
    YoutubeResult<MusicPage> search(const MusicSearchRequest& request, const MusicRequestOptions& options = {}) const;
    YoutubeResult<MusicSuggestions>
    suggestions(std::string_view input, const MusicRequestOptions& options = {}, std::stop_token stop = {}) const;
    // pass the channel's browse ID for its overview or the shelf's request for its full listing
    YoutubeResult<MusicPage> browse(const MusicBrowseRequest& request, const MusicRequestOptions& options = {}) const;
    YoutubeResult<MusicPage> more(const MusicContinuation& continuation) const;

private:
    YoutubeResult<MusicPage> page(
        MusicRoute route, std::string_view endpoint, json body, const MusicRequestOptions& options,
        cpr::Parameters parameters = {}
    ) const;

    const YoutubeMusicClient& m_client;
};
