#include "stream.hpp"
#include "client.hpp"
#include "youtube/schema/player.hpp"
#include "session.hpp"
#include "youtube/dlp/dlp.hpp"
#include "utils/log.hpp"

#include <utility>

static constexpr auto VisitorLifetime = std::chrono::minutes(30);
static constexpr auto VisitorRecoveryDelay = std::chrono::minutes(1);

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

YoutubeMediaStream::YoutubeMediaStream(YoutubeMusicConfig config, std::shared_ptr<YtDlp> dlp)
    : m_config(std::move(config)), m_dlp(std::move(dlp)) {}

void YoutubeMediaStream::warm_up() {
    const YoutubeMusicSession session;
    const YoutubeMusicClient client(session, m_config);

    // a speculative request must not block the first track's resolver
    auto visitor = client.visitor_data();
    if (!visitor) return;

    const std::lock_guard lock(m_mutex);
    if (m_visitor_rejected || m_visitor_expires > std::chrono::steady_clock::now()) return;

    m_visitor_data = std::move(visitor->visitor_data);
    m_visitor_expires = std::chrono::steady_clock::now() + VisitorLifetime;
}

YoutubeResult<std::string> YoutubeMediaStream::visitor_data(const YoutubeMusicClient& client) {
    // track resolutions share one anonymous bootstrap and serialize its refresh
    const std::lock_guard lock(m_mutex);
    const auto now = std::chrono::steady_clock::now();
    if (!m_visitor_rejected && now < m_visitor_expires) return m_visitor_data;
    if (now < m_visitor_recovery_after) {
        return youtube_error(YoutubeErrorKind::Api, "visitor recovery is on cooldown");
    }

    // share one recovery attempt across tracks and keep the rejected ID to detect an unchanged bootstrap
    if (m_visitor_rejected) m_visitor_recovery_after = now + VisitorRecoveryDelay;
    auto visitor = client.visitor_data();
    if (!visitor) return std::unexpected(std::move(visitor.error()));
    if (m_visitor_rejected && visitor->visitor_data == m_visitor_data) {
        return youtube_error(YoutubeErrorKind::Api, "bootstrap returned the rejected visitor again");
    }

    m_visitor_data = std::move(visitor->visitor_data);
    m_visitor_expires = std::chrono::steady_clock::now() + VisitorLifetime;
    m_visitor_rejected = false;
    m_visitor_recovery_after = {};
    return m_visitor_data;
}

void YoutubeMediaStream::reject_visitor(std::string_view visitor, bool retry_exhausted) {
    const std::lock_guard lock(m_mutex);
    // a late rejection must not invalidate a replacement fetched by another track
    if (visitor != m_visitor_data) return;

    m_visitor_rejected = true;
    if (retry_exhausted) m_visitor_recovery_after = std::chrono::steady_clock::now() + VisitorRecoveryDelay;
}

YoutubeResult<AudioSource> YoutubeMediaStream::resolve(const YoutubeMusicSession& session, const std::string& video_id) {
    auto source = resolve_direct(video_id);
    if (source || !m_dlp) return source;

    auto fallback = m_dlp->resolve(session, video_id, source.error().message);
    if (!fallback) fallback.error().message += "; direct audio: " + source.error().message;
    return fallback;
}

YoutubeResult<AudioSource> YoutubeMediaStream::resolve_direct(const std::string& video_id) {
    const YoutubeMusicSession session;
    const YoutubeMusicClient client(session, m_config);
    auto visitor = visitor_data(client);
    if (!visitor) return youtube_error(YoutubeErrorKind::Api, "visitor bootstrap failed: " + visitor.error().message);

    std::string reason;
    for (int attempt = 0; attempt < 2; ++attempt) {
        auto player = client.player({video_id, {}, {}, {}}, {MusicClient::VisionOs, MusicAuth::Anonymous, *visitor});
        const auto http_status = player ? 0 : player.error().status;
        if (!player) {
            reason = player.error().message;
            if (http_status) reason += " (HTTP " + std::to_string(http_status) + ")";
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

        // the player can reject the visitor with HTTP 400 before returning playability data
        const bool rejected =
            player ? player->status == "LOGIN_REQUIRED" : http_status == 400 || http_status == 401 || http_status == 403;
        if (!rejected) break;

        reject_visitor(*visitor, attempt != 0);
        if (attempt != 0) break;

        auto refreshed = visitor_data(client);
        if (!refreshed) {
            reason += "; visitor refresh failed: " + refreshed.error().message;
            break;
        }
        LOG_INFO("[player] retrying direct audio after refreshing the visitor: {}", reason);
        visitor = std::move(refreshed);
    }

    return youtube_error(YoutubeErrorKind::Api, std::move(reason));
}
