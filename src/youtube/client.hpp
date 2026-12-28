#pragma once

#include "utils/json.hpp"
#include "config.hpp"
#include "error.hpp"
#include "youtube/schema/account.hpp"
#include "youtube/schema/player.hpp"
#include "youtube/schema/request.hpp"
#include "response.hpp"

#include <cpr/parameters.h>
#include <cpr/cprtypes.h>

#include <string_view>
#include <string>
#include <filesystem>
#include <stop_token>

class YoutubeMusicSession;

class YoutubeMusicClient {
public:
    explicit YoutubeMusicClient(const YoutubeMusicSession& session);
    YoutubeMusicClient(const YoutubeMusicSession& session, const YoutubeMusicConfig& config);
    YoutubeMusicClient(const YoutubeMusicSession&, const YoutubeMusicConfig&&) = delete;

    YoutubeResult<MusicAccountMenu> account_menu(std::string_view identity = {}) const;
    YoutubeResult<MusicAccountsList> accounts_list() const;
    YoutubeResult<MusicVisitorData> visitor_data() const;
    YoutubeResult<MusicPlayerData> player(const MusicPlayerRequest& request, const MusicRequestOptions& options = {}) const;
    YoutubeResult<void> set_track_liked(std::string_view video_id, bool liked, std::stop_token stop = {}) const;
    MusicRequestOptions request_options(MusicRequestOptions options) const;
    const std::string& identity() const;
    YoutubeResult<YoutubeResponse> post(
        std::string_view endpoint, json body, const MusicRequestOptions& options, std::string_view identity = {},
        cpr::Parameters parameters = {}, std::stop_token stop = {}
    ) const;
    YoutubeResult<std::string> upload_playlist_thumbnail(const std::filesystem::path& path) const;

private:
    YoutubeResult<cpr::Header> headers(const MusicRequestOptions& options) const;

    const YoutubeMusicSession& m_session;
    std::string_view m_api_url = YoutubeMusicApiUrl;
    std::string_view m_web_url = YoutubeMusicWebUrl;
};
