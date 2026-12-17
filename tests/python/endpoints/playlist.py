from .common import Endpoint, authenticated

# playlist library actions: https://github.com/sigma67/ytmusicapi/blob/488dbf31d8f9173331c80375fdc2fb6de6d45f6d/ytmusicapi/mixins/library.py
class PlaylistLibraryEndpoint(Endpoint):
    def validate(self, handler, request, query, raw):
        return (
            super().validate(handler, request, query, raw)
            and authenticated(handler)
            and set(request) == {"context", "target"}
            and request["target"] in [
                {"playlistId": "PLlocal-saved"}, {"playlistId": "PLlocal-refused"},
                {"playlistId": "PLlocal-gated"}, {"playlistId": "PLlocal-malformed"}
            ]
        )

    def response_body(self, handler, request, query):
        playlist_id = request["target"]["playlistId"]
        if playlist_id == "PLlocal-refused":
            return b'{"status": "STATUS_FAILED"}'
        if playlist_id == "PLlocal-gated":
            return b'{"actions": [{"showEngagementPanelEndpoint": {}}]}'
        if playlist_id == "PLlocal-malformed":
            return b'[]'

        handler.server.playlist_saved = self.path.endswith("/like")
        return b'{"responseContext": {}}'

# playlist deletion: https://github.com/sigma67/ytmusicapi/blob/488dbf31d8f9173331c80375fdc2fb6de6d45f6d/ytmusicapi/mixins/playlists.py#L423
class PlaylistDeleteEndpoint(Endpoint):
    def validate(self, handler, request, query, raw):
        return (
            super().validate(handler, request, query, raw)
            and authenticated(handler)
            and set(request) == {"context", "playlistId"}
            and request["playlistId"] in {"PLlocal-created", "PLlocal-refused", "PLlocal-no-status"}
        )

    def response_body(self, handler, request, query):
        playlist_id = request["playlistId"]
        if playlist_id == "PLlocal-refused":
            return b'{"status": "STATUS_FAILED"}'
        if playlist_id == "PLlocal-no-status":
            return b'{"responseContext": {}}'
        return b'{"status":"STATUS_SUCCEEDED"}'

# playlist creation and edits: https://github.com/sigma67/ytmusicapi/blob/488dbf31d8f9173331c80375fdc2fb6de6d45f6d/ytmusicapi/mixins/playlists.py#L255
# cover removal: https://github.com/SimoHypers/limusic/blob/f82fc1ec0fe1e12ea023cb6da1550a911aa80eaf/crates/innertube/src/endpoints.rs#L1334
class PlaylistEndpoint(Endpoint):
    def validate(self, handler, request, query, raw):
        if not super().validate(handler, request, query, raw) or not authenticated(handler):
            return False

        if self.path.endswith("/playlist/create"):
            return request.get("title") == "Local playlist" and request.get("privacyStatus") == "PRIVATE"

        if request.get("playlistId") != "PLlocal-created":
            return False

        actions = request.get("actions")
        if not isinstance(actions, list) or not all(isinstance(action, dict) for action in actions):
            return False

        if actions == [{
            "action": "ACTION_REMOVE_CUSTOM_THUMBNAIL",
            "deletedCustomThumbnail": {
                "name": "studio_square_thumbnail",
                "type": "PLAYLIST_IMAGE_TYPE_CUSTOM_THUMBNAIL",
            },
        }]:
            return True

        for action in actions:
            kind = action.get("action")
            if kind == "ACTION_ADD_VIDEO" and action.get("addedVideoId") == "video-id":
                return True
            if kind == "ACTION_REMOVE_VIDEO" and action.get("removedVideoId") == "video-id" and action.get("setVideoId") == "set-video-id":
                return True

        required = {
            "ACTION_SET_PLAYLIST_NAME": ("playlistName", "Renamed playlist"),
            "ACTION_SET_PLAYLIST_DESCRIPTION": ("playlistDescription", "Local description"),
            "ACTION_SET_PLAYLIST_PRIVACY": ("playlistPrivacy", "PUBLIC"),
            "ACTION_SET_CUSTOM_THUMBNAIL": ("playlistScottyEncryptedBlobId", "local-blob"),
        }
        validated = set()
        for action in actions:
            kind = action.get("action")
            if not isinstance(kind, str) or kind not in required:
                return False

            fields = action.get("addedCustomThumbnail") if kind == "ACTION_SET_CUSTOM_THUMBNAIL" else action
            field, expected = required[kind]
            if not isinstance(fields, dict) or fields.get(field) != expected:
                return False

            validated.add(kind)

        return validated == required.keys()

    def response_body(self, handler, request, query):
        if self.path.endswith("/playlist/create"):
            return b'{"playlistId":"PLlocal-created","status":"STATUS_SUCCEEDED"}'
        return b'{"status":"STATUS_SUCCEEDED"}'

ENDPOINTS = (
    PlaylistLibraryEndpoint("POST", "/youtubei/v1/like/like"),
    PlaylistLibraryEndpoint("POST", "/youtubei/v1/like/removelike"),
    PlaylistEndpoint("POST", "/youtubei/v1/playlist/create"),
    PlaylistDeleteEndpoint("POST", "/youtubei/v1/playlist/delete"),
    PlaylistEndpoint("POST", "/youtubei/v1/browse/edit_playlist"),
)
