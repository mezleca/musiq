from .common import Endpoint

# https://github.com/SimoHypers/limusic/blob/f82fc1ec0fe1e12ea023cb6da1550a911aa80eaf/crates/innertube/src/endpoints.rs#L50
class PlayerEndpoint(Endpoint):
    def validate(self, handler, request, query, raw):
        return super().validate(handler, request, query, raw) and request.get("videoId") in ("video-id", "visitor-recovery")

    def response_body(self, handler, request, query):
        if request["videoId"] == "visitor-recovery":
            visitor = handler.headers.get("X-Goog-Visitor-Id")
            if visitor == "Cgtstale":
                handler.server.playback_visitor_rejected = True
            elif visitor == "Cgtfresh":
                return b'''{"playabilityStatus":{"status":"OK"},"streamingData":{"adaptiveFormats":[{
                    "itag":140,"mimeType":"audio/mp4","url":"https://example.com/direct-audio","contentLength":"1234","bitrate":128000
                }]}}'''

        return super().response_body(handler, request, query)

ENDPOINTS = (PlayerEndpoint("POST", "/youtubei/v1/player", "player.json"),)
