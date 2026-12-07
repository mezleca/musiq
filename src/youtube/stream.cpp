#include "stream.hpp"
#include "client.hpp"
#include "schema/player.hpp"
#include "session.hpp"
#include "yt-dlp.hpp"

#include <utility>

static constexpr auto VisitorLifetime = std::chrono::minutes(30);

static const MusicFormat* best_audio_format(const std::vector<MusicFormat>& formats) {
    const MusicFormat* best = nullptr;
    for (const auto& format : formats) {
        const bool direct =
            format.mime_type.starts_with("audio/") && !format.url.empty() && format.content_length.value_or(0) > 0;
        const bool drm = !format.drm_families.empty() || !format.drm_track_type.empty();
        if (!direct || drm) continue;
        if (format.audio_track && (!format.audio_track->is_default || format.audio_track->is_auto_dubbed)) continue;
        if (!best || format.bitrate > best->bitrate) best = &format;
    }
    return best;
}

const MusicFormat* YoutubeMediaStream::select_audio_format(const MusicStreamingData& data) {
    if (const auto* adaptive = best_audio_format(data.adaptive_formats)) return adaptive;
    return best_audio_format(data.formats);
}

YoutubeMediaStream::YoutubeMediaStream(YoutubeMusicConfig config) : m_config(std::move(config)) {}

void YoutubeMediaStream::warm_up() {
    const YoutubeMusicSession session;
    const YoutubeMusicClient client(session, m_config);

    // a speculative request must not block the first track's resolver
    auto visitor = client.visitor_data();
    if (!visitor) return;

    const std::lock_guard lock(m_mutex);
    if (m_visitor_expires > std::chrono::steady_clock::now()) return;

    m_visitor_data = std::move(visitor->visitor_data);
    m_visitor_expires = std::chrono::steady_clock::now() + VisitorLifetime;
}

YoutubeResult<std::string> YoutubeMediaStream::visitor_data(const YoutubeMusicClient& client, std::string_view rejected) {
    // track resolutions share one anonymous bootstrap and serialize its refresh
    const std::lock_guard lock(m_mutex);
    const auto now = std::chrono::steady_clock::now();
    if (!m_visitor_data.empty() && now < m_visitor_expires && (rejected != m_visitor_data || now < m_visitor_recovery_after)) {
        return m_visitor_data;
    }

    // a burst of rejected tracks should share one recovery attempt
    if (!rejected.empty()) m_visitor_recovery_after = now + std::chrono::minutes(1);

    auto visitor = client.visitor_data();
    if (!visitor) return std::unexpected(std::move(visitor.error()));

    m_visitor_data = std::move(visitor->visitor_data);
    m_visitor_expires = std::chrono::steady_clock::now() + VisitorLifetime;
    return m_visitor_data;
}

YoutubeResult<AudioSource> YoutubeMediaStream::resolve(const YoutubeMusicSession& session, const std::string& video_id) {
    const YoutubeMusicClient client(session, m_config);
    auto visitor = visitor_data(client);
    if (!visitor) return dlp::resolve(session, video_id, "visitor bootstrap failed: " + visitor.error().message);

    std::string reason;
    for (int attempt = 0; attempt < 2; ++attempt) {
        auto player = client.player({video_id, {}, {}, {}}, {MusicClient::VisionOs, MusicAuth::Anonymous, *visitor});
        if (!player) {
            reason = player.error().message;
            if (player.error().status) reason += " (HTTP " + std::to_string(player.error().status) + ")";
        } else if (player->status == "OK") {
            if (player->streaming_data) {
                if (const auto* format = select_audio_format(*player->streaming_data)) {
                    return AudioSource{
                        format->url, std::string(music_client_profile(MusicClient::VisionOs).user_agent), *format->content_length
                    };
                }
            }
            reason = "VISIONOS returned no supported direct audio stream";
        } else {
            reason = "VISIONOS returned " + player->status;
            if (!player->reason.empty()) reason += ": " + player->reason;
        }

        const bool rejected =
            player ? player->status == "LOGIN_REQUIRED" : player.error().status == 401 || player.error().status == 403;
        if (attempt != 0 || !rejected) break;

        auto refreshed = visitor_data(client, *visitor);
        if (!refreshed) {
            reason += "; visitor refresh failed: " + refreshed.error().message;
            break;
        }
        if (*refreshed == *visitor) break;
        visitor = std::move(refreshed);
    }

    return dlp::resolve(session, video_id, reason);
}
