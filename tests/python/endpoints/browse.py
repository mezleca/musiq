import json
from functools import cache

from generate_fixtures import FIXTURES, continuation_token, fixture_path

from .common import Endpoint, authenticated

RECOMMENDATION_PLAYLISTS = {"VLPLrecommendations", "VLPLrecommendations-failure"}
RECOMMENDATIONS_TOKEN = "recommendations-token"
RECOMMENDATIONS_RELOAD_TOKEN = "recommendations-reload-token"
RECOMMENDATIONS_FAILED_RELOAD_TOKEN = "recommendations-failed-reload-token"

# https://github.com/sigma67/ytmusicapi/blob/488dbf31d8f9173331c80375fdc2fb6de6d45f6d/ytmusicapi/mixins/browsing.py#L115
# https://github.com/sigma67/ytmusicapi/blob/488dbf31d8f9173331c80375fdc2fb6de6d45f6d/ytmusicapi/mixins/library.py#L21
# https://github.com/sigma67/ytmusicapi/blob/488dbf31d8f9173331c80375fdc2fb6de6d45f6d/ytmusicapi/mixins/playlists.py#L144
# https://github.com/sigma67/ytmusicapi/blob/488dbf31d8f9173331c80375fdc2fb6de6d45f6d/ytmusicapi/continuations.py#L77
PUBLIC_BROWSE = {}
for name, fixture in FIXTURES.items():
    if fixture.group == "browse":
        key = (fixture.payload["browseId"], fixture.payload.get("params"))
        PUBLIC_BROWSE[key] = name

@cache
def fixture_albums_continuation() -> str:
    return continuation_token(FIXTURES["artist-albums"], json.loads(fixture_path("artist-albums").read_bytes()))

def continuation(token):
    return [{"nextContinuationData": {"continuation": token}}]

def browse_page(section):
    tab = {"tabRenderer": {"content": {"sectionListRenderer": section}}}
    return {"contents": {"singleColumnBrowseResultsRenderer": {"tabs": [tab]}}}

def tile(title, browse_id):
    return {"musicTwoRowItemRenderer": {
        "title": {"runs": [{"text": title}]},
        "navigationEndpoint": {"browseEndpoint": {"browseId": browse_id}},
    }}

def track(title, video_id, entry_id):
    return {"musicResponsiveListItemRenderer": {
        "flexColumns": [{"musicResponsiveListItemFlexColumnRenderer": {"text": {"runs": [{
            "text": title,
            "navigationEndpoint": {"watchEndpoint": {"videoId": video_id}},
        }]}}}],
        "playlistItemData": {"videoId": video_id, "playlistSetVideoId": entry_id},
    }}

def local_playlist(title):
    page = browse_page({"contents": [{"musicPlaylistShelfRenderer": {
        "playlistId": "PLlocal-created",
        "contents": [track("First track", "first-track", "first-entry")],
        "continuations": continuation("playlist-token"),
    }}]})
    page["header"] = {"musicResponsiveHeaderRenderer": {
        "title": {"runs": [{"text": title}]},
        "secondSubtitle": {"runs": [{"text": "3 songs"}]},
    }}
    return page

def playlist_with_recommendations(browse_id):
    header = {"musicEditablePlaylistDetailHeaderRenderer": {
        "editHeader": {"musicPlaylistEditHeaderRenderer": {"privacy": "PUBLIC"}},
        "header": {"musicResponsiveHeaderRenderer": {"title": {"runs": [{"text": "Playlist"}]}}},
    }}
    sections = {
        "contents": [{"musicPlaylistShelfRenderer": {
            "playlistId": browse_id[2:],
            "contents": [track("Actual track", "actual", "actual-occurrence")],
        }}],
        "continuations": continuation(RECOMMENDATIONS_TOKEN),
    }
    return {"contents": {"twoColumnBrowseResultsRenderer": {
        "tabs": [{"tabRenderer": {"content": {"sectionListRenderer": {"contents": [header]}}}}],
        "secondaryContents": {"sectionListRenderer": sections},
    }}}

class BrowseEndpoint(Endpoint):
    def validate(self, handler, request, query, raw):
        if not super().validate(handler, request, query, raw):
            return False
        browse_id = request.get("browseId")
        if (browse_id, request.get("params")) in PUBLIC_BROWSE:
            return True
        if browse_id in RECOMMENDATION_PLAYLISTS:
            if not authenticated(handler):
                return False
            if "continuation" not in query:
                return True
            token = query["continuation"]
            return (
                token in ([RECOMMENDATIONS_TOKEN], [RECOMMENDATIONS_RELOAD_TOKEN], [RECOMMENDATIONS_FAILED_RELOAD_TOKEN])
                and query.get("ctoken") == token
                and query.get("type") == ["next"]
            )
        if browse_id == "FEmusic_liked_playlists" and not authenticated(handler):
            return False
        if browse_id is not None:
            return browse_id in {
                "FEmusic_home", "FEmusic_liked_playlists", "VLPLlocal-created",
                "VLPLlocal-pending", "VLPLlocal-recommendations",
            }
        if query.get("type") != ["next"]:
            return False
        token = query.get("continuation")
        if token is None:
            return request.get("continuation") in ("browse-token", "playlist-token")
        if token in (["browse-token"], ["playlist-token"]):
            return True
        return token == query.get("ctoken") == [fixture_albums_continuation()]

    def response_status(self, request, query) -> int:
        if (
            request.get("browseId") == "VLPLrecommendations-failure"
            and query.get("continuation") == [RECOMMENDATIONS_TOKEN]
        ) or query.get("continuation") == [RECOMMENDATIONS_FAILED_RELOAD_TOKEN]:
            return 503
        return 200

    def response_body(self, handler, request, query):
        browse_id = request.get("browseId")
        name = PUBLIC_BROWSE.get((browse_id, request.get("params")))
        if name:
            return fixture_path(name).read_bytes()

        if browse_id == "VLPLlocal-pending":
            attempt = getattr(handler.server, "playlist_browse_attempts", 0) + 1
            handler.server.playlist_browse_attempts = attempt

            # the first read is empty and subsequent reads expose which attempt was published
            if attempt == 1:
                return b'{"responseContext": {}}'
            response = local_playlist(f"Playlist attempt {attempt}")
        elif query.get("continuation") == ["playlist-token"]:
            response = {"onResponseReceivedActions": [{"appendContinuationItemsAction": {"continuationItems": [
                track("Continued track", "continued-track", "continued-entry"),
                track("Last track", "last-track", "last-entry"),
            ]}}]}
        elif query.get("continuation") == [RECOMMENDATIONS_TOKEN]:
            response = {"continuationContents": {"sectionListContinuation": {"contents": [
                {"musicShelfRenderer": {
                    "contents": [track("Suggested track", "suggested", "to_be_updated_by_client")],
                    "continuations": [{"reloadContinuationData": {"continuation": RECOMMENDATIONS_RELOAD_TOKEN}}],
                }}
            ]}}}
        elif query.get("continuation") == [RECOMMENDATIONS_RELOAD_TOKEN]:
            response = {"continuationContents": {"musicShelfContinuation": {
                "items": [track("Refreshed suggestion", "refreshed", "to_be_updated_by_client")],
                "continuations": [{"reloadContinuationData": {"continuation": RECOMMENDATIONS_FAILED_RELOAD_TOKEN}}],
            }}}
        elif browse_id is None and query.get("continuation") not in (None, ["browse-token"]):
            return fixture_path("artist-albums-next").read_bytes()
        elif browse_id == "VLPLlocal-recommendations" or browse_id in RECOMMENDATION_PLAYLISTS:
            response = playlist_with_recommendations(browse_id)
        elif browse_id == "VLPLlocal-created":
            response = local_playlist("Local playlist")
        elif browse_id == "FEmusic_liked_playlists" and getattr(handler.server, "playlist_saved", False):
            response = browse_page({"contents": [{"gridRenderer": {"items": [tile("Saved playlist", "VLPLlocal-saved")]}}]})
        else:
            response = browse_page({"contents": [], "continuations": continuation("browse-token")})
            response["responseContext"] = {"visitorData": "local-visitor"}
        return json.dumps(response).encode()

class BrowseFixtureIndex(Endpoint):
    def response_body(self, handler, request, query):
        fixtures = [
            {"name": name, **FIXTURES[name].payload, "hasNext": fixture_path(f"{name}-next").is_file()}
            for name in PUBLIC_BROWSE.values()
        ]
        return json.dumps({"fixtures": fixtures}).encode()


ENDPOINTS = (
    BrowseEndpoint("POST", "/youtubei/v1/browse"),
    BrowseFixtureIndex("POST", "/youtubei/v1/test/browse-fixtures"),
)
