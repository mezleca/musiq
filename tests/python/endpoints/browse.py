import json
import re
from functools import cache

from .common import Endpoint, authenticated, FIXTURES

# https://github.com/sigma67/ytmusicapi/blob/488dbf31d8f9173331c80375fdc2fb6de6d45f6d/ytmusicapi/mixins/browsing.py#L115
# https://github.com/sigma67/ytmusicapi/blob/488dbf31d8f9173331c80375fdc2fb6de6d45f6d/ytmusicapi/mixins/library.py#L21
# https://github.com/sigma67/ytmusicapi/blob/488dbf31d8f9173331c80375fdc2fb6de6d45f6d/ytmusicapi/mixins/playlists.py#L144
# https://github.com/sigma67/ytmusicapi/blob/488dbf31d8f9173331c80375fdc2fb6de6d45f6d/ytmusicapi/continuations.py#L77
ARTIST_ID = "UCJwGWV914kBlV4dKRn7AEFA"
PLAYLIST_ID = "VLPLaZPMsuQNCsWn0iVMtGbaUXO6z-EdZaZm"
COLLABORATIVE_PLAYLIST_ID = "VLPLxyTaDz8f5PBc-8kE36gvB-eflhODG2dw"
RECORDED_FIXTURES = {
    ARTIST_ID: "2026_05_get_artist1.json",
    PLAYLIST_ID: "2024_03_get_playlist.json",
    COLLABORATIVE_PLAYLIST_ID: "2025_10_get_playlist_collaborative.json",
    "MPREb_4pL8gzRtw1p": "2024_03_get_album.json",
    "MPREb_Tr9YVfRfip1": "2026_05_get_album.json",
}
DISCOGRAPHY_ID = "MPADUCR29q3hGlpPRDrR1bk_8XqQ"
DISCOGRAPHY_FIXTURES = {
    "ggMIegYIARoCAQI%3D": "browse-artist-albums.json",
    "ggMIegYIAhoCAQI%3D": "browse-artist-singles.json",
}
RECORDED_BROWSE = re.compile(r"20[0-9]{2}_[0-9]{2}_get_[a-z0-9_]+\.json")

@cache
def albums_continuation():
    response = json.loads((FIXTURES / "browse-artist-albums.json").read_bytes())
    tab = response["contents"]["singleColumnBrowseResultsRenderer"]["tabs"][0]["tabRenderer"]
    grid = tab["content"]["sectionListRenderer"]["contents"][0]["gridRenderer"]
    return [grid["continuations"][0]["nextContinuationData"]["continuation"]]


class BrowseEndpoint(Endpoint):
    def validate(self, handler, request, query, raw):
        if not super().validate(handler, request, query, raw):
            return False
        browse_id = request.get("browseId")
        if isinstance(browse_id, str) and RECORDED_BROWSE.fullmatch(browse_id):
            return (FIXTURES / browse_id).is_file()
        if browse_id == ARTIST_ID:
            return "params" not in request
        if browse_id == PLAYLIST_ID:
            return authenticated(handler)
        if browse_id == DISCOGRAPHY_ID:
            return request.get("params") in DISCOGRAPHY_FIXTURES
        if browse_id in RECORDED_FIXTURES:
            return True
        if browse_id == "FEmusic_liked_playlists" and not authenticated(handler):
            return False
        if browse_id is not None:
            return browse_id in {"FEmusic_home", "FEmusic_liked_playlists", "VLPLlocal-created", "VLPLlocal-pending"}
        if query.get("type") != ["next"]:
            return False
        token = query.get("continuation")
        if token is None:
            return request.get("continuation") in ("browse-token", "playlist-token")
        return token in (["browse-token"], ["playlist-token"]) or token == query.get("ctoken") == albums_continuation()

    def response_body(self, handler, request, query):
        browse_id = request.get("browseId")
        if isinstance(browse_id, str) and RECORDED_BROWSE.fullmatch(browse_id):
            return (FIXTURES / browse_id).read_bytes()
        if browse_id in RECORDED_FIXTURES:
            return (FIXTURES / RECORDED_FIXTURES[browse_id]).read_bytes()
        if browse_id == DISCOGRAPHY_ID:
            return (FIXTURES / DISCOGRAPHY_FIXTURES[request["params"]]).read_bytes()
        if browse_id == "VLPLlocal-pending":
            attempt = getattr(handler.server, "playlist_browse_attempts", 0) + 1
            handler.server.playlist_browse_attempts = attempt

            # the first read is empty and subsequent reads expose which attempt was published
            if attempt == 1:
                return b'{"responseContext": {}}'
            response = json.loads((FIXTURES / "playlist.json").read_bytes())
            title = response["header"]["musicResponsiveHeaderRenderer"]["title"]
            title["runs"][0]["text"] = f"Playlist attempt {attempt}"
            return json.dumps(response).encode()

        if query.get("continuation") == ["playlist-token"]:
            return (FIXTURES / "playlist-continuation.json").read_bytes()
        if browse_id is None and query.get("continuation") == albums_continuation():
            return (FIXTURES / "browse-artist-albums-next.json").read_bytes()
        if browse_id == "VLPLlocal-created":
            return (FIXTURES / "playlist.json").read_bytes()
        if browse_id == "FEmusic_liked_playlists" and getattr(handler.server, "playlist_saved", False):
            return (FIXTURES / "library-saved-playlist.json").read_bytes()
        return super().response_body(handler, request, query)

class RecordedBrowseIndex(Endpoint):
    def response_body(self, handler, request, query):
        names = sorted(path.name for path in FIXTURES.iterdir() if path.is_file() and RECORDED_BROWSE.fullmatch(path.name))
        return json.dumps({"fixtures": names}).encode()


ENDPOINTS = (
    BrowseEndpoint("POST", "/youtubei/v1/browse", "browse.json"),
    RecordedBrowseIndex("POST", "/youtubei/v1/test/recorded-browse"),
)
