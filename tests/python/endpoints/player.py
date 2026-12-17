from .common import Endpoint

VISITOR_RECOVERY_VIDEOS = (
    "visitor-recovery", "visitor-recovery-http-400", "visitor-recovery-unchanged", "visitor-recovery-next-track",
)

# https://github.com/SimoHypers/limusic/blob/f82fc1ec0fe1e12ea023cb6da1550a911aa80eaf/crates/innertube/src/endpoints.rs#L50
class PlayerEndpoint(Endpoint):
    def validate(self, handler, request, query, raw):
        if not super().validate(handler, request, query, raw):
            return False
        video_id = request.get("videoId")
        if (video_id in ("visitor-recovery-http-400", "visitor-recovery-unchanged")
                and handler.headers.get("X-Goog-Visitor-Id") == "Cgtstale"):
            if video_id == "visitor-recovery-http-400":
                handler.server.playback_visitor_http_400 = True
            return False
        return video_id in ("video-id", *VISITOR_RECOVERY_VIDEOS)

    def response_body(self, handler, request, query):
        if request["videoId"] in VISITOR_RECOVERY_VIDEOS:
            visitor = handler.headers.get("X-Goog-Visitor-Id")
            if visitor == "Cgtstale" and request["videoId"] == "visitor-recovery":
                handler.server.playback_visitor_rejected = True
            if visitor == "Cgtfresh" or request["videoId"] == "visitor-recovery-next-track":
                return b'''{"playabilityStatus":{"status":"OK"},"streamingData":{"adaptiveFormats":[{
                    "itag":140,"mimeType":"audio/mp4","url":"https://example.com/direct-audio","contentLength":"1234","bitrate":128000
                }]}}'''

        return b'{"playabilityStatus":{"status":"LOGIN_REQUIRED","reason":"Sign in"}}'

ENDPOINTS = (PlayerEndpoint("POST", "/youtubei/v1/player"),)
