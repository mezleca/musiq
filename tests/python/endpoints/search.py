import json
from functools import cache

from generate_fixtures import FIXTURES, continuation_token, fixture_path

from .common import Endpoint

SONGS = FIXTURES["search-songs"]
SUGGESTIONS = FIXTURES["search-suggestions"]

@cache
def fixture_songs_continuation() -> str:
    return continuation_token(SONGS, json.loads(fixture_path("search-songs").read_bytes()))

# https://github.com/sigma67/ytmusicapi/blob/488dbf31d8f9173331c80375fdc2fb6de6d45f6d/ytmusicapi/mixins/search.py#L164
class SearchEndpoint(Endpoint):
    def validate(self, handler, request, query, raw):
        if not super().validate(handler, request, query, raw):
            return False

        if "continuation" in query:
            token = [fixture_songs_continuation()]
            return query["continuation"] == token and query.get("ctoken") == token and query.get("type") == ["next"]

        return request.get("query") == SONGS.payload["query"] and request.get("params") == SONGS.payload["params"]

    def response_body(self, handler, request, query):
        if "continuation" in query:
            return fixture_path("search-songs-next").read_bytes()
        return fixture_path("search-songs").read_bytes()

# https://github.com/sigma67/ytmusicapi/blob/488dbf31d8f9173331c80375fdc2fb6de6d45f6d/ytmusicapi/mixins/search.py#L381
class SuggestionsEndpoint(Endpoint):
    def validate(self, handler, request, query, raw):
        return super().validate(handler, request, query, raw) and request.get("input") == SUGGESTIONS.payload["input"]

    def response_body(self, handler, request, query):
        return fixture_path("search-suggestions").read_bytes()

ENDPOINTS = (
    SearchEndpoint("POST", "/youtubei/v1/search"),
    SuggestionsEndpoint("POST", "/youtubei/v1/music/get_search_suggestions"),
)
