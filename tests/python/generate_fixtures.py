#!/usr/bin/env python3

import argparse
import json
import sys
from dataclasses import dataclass
from hashlib import sha1
from pathlib import Path
from tempfile import NamedTemporaryFile
from time import time
from urllib.parse import urlencode, urlsplit
from urllib.request import Request, urlopen

FIXTURE_DIR = Path(__file__).resolve().parent / "fixture"
ORIGIN = "https://music.youtube.com"
CLIENT_VERSION = "1.20261214.01.00"
DOWNLOAD_TIMEOUT = 30
REDACTED = "<redacted>"
PRIVATE_METADATA = {"accountLogDirectiveInts", "clickTrackingParams", "responseId", "serviceTrackingParams", "trackingParams"}
PRIVATE_FIELDS = {
    "accountByline", "accountName", "accountPhoto", "authorization", "canonicalBaseUrl",
    "booleanChoiceEntityKeys", "channelHandle", "channelId", "clientCacheKey", "continuation", "cookie",
    "createPlaylistParamsCollaborationDisabled", "createPlaylistParamsCollaborationEnabled", "datasyncId",
    "datasyncIdToken", "email", "entityKey", "feedbackToken", "formEntityKey", "formId", "formItemEntityKey",
    "id", "identityToken", "loginInfo", "mobileBanner", "obfuscatedGaiaId", "opaqueToken", "pageId", "params",
    "parentFormEntityKey", "playlistId", "serializedContextData", "serializedShareEntity", "signinUrl",
    "syncId", "token", "uniqueId", "userId", "videoId", "visitorData",
}

@dataclass(frozen=True)
class Fixture:
    group: str
    endpoint: str
    payload: dict
    next_renderer: str = ""

FIXTURES = {
    "search-songs": Fixture(
        "search", "search", {"query": "oasis wonderwall", "params": "EgWKAQIIAWoMEA4QChADEAQQCRAF"}, "musicShelf"
    ),
    "search-suggestions": Fixture("search", "music/get_search_suggestions", {"input": "la vie en rose"}),
    "artist": Fixture("browse", "browse", {"browseId": "UCJwGWV914kBlV4dKRn7AEFA"}),
    "playlist": Fixture("browse", "browse", {"browseId": "VLPLaZPMsuQNCsWn0iVMtGbaUXO6z-EdZaZm"}),
    "album-revival": Fixture("browse", "browse", {"browseId": "MPREb_4pL8gzRtw1p"}),
    "album-17": Fixture("browse", "browse", {"browseId": "MPREb_Tr9YVfRfip1"}),
    "charts": Fixture("browse", "browse", {"browseId": "FEmusic_charts"}),
    "explore": Fixture("browse", "browse", {"browseId": "FEmusic_explore"}),
    "artist-albums": Fixture(
        "browse", "browse", {"browseId": "MPADUCR29q3hGlpPRDrR1bk_8XqQ", "params": "ggMIegYIARoCAQI%3D"}, "grid"
    ),
    "artist-singles": Fixture(
        "browse", "browse", {"browseId": "MPADUCR29q3hGlpPRDrR1bk_8XqQ", "params": "ggMIegYIAhoCAQI%3D"}
    ),
    "account-menu": Fixture("private", "account/account_menu", {}),
    "accounts-list": Fixture("private", "account/accounts_list", {}),
    "saved-playlists": Fixture("private", "browse", {"browseId": "FEmusic_liked_playlists"}),
}

def fixture_path(name: str) -> Path:
    return FIXTURE_DIR / f"{name}.json"

def continuation_token(fixture: Fixture, response: dict) -> str:
    layout = "tabbedSearchResultsRenderer" if fixture.endpoint == "search" else "singleColumnBrowseResultsRenderer"
    tabs = response["contents"][layout]["tabs"]
    sections = tabs[0]["tabRenderer"]["content"]["sectionListRenderer"]["contents"]

    for section in sections:
        shelf = section.get(f"{fixture.next_renderer}Renderer")
        if shelf and shelf.get("continuations"):
            return shelf["continuations"][0]["nextContinuationData"]["continuation"]

    raise ValueError(f"no continuation in {fixture.next_renderer} renderer")

def read_cookie(path: Path) -> tuple[str, str]:
    cookie = path.read_text(encoding="utf-8").strip()
    if any(character in cookie for character in "\r\n\0"):
        raise ValueError("cookie file must contain one Cookie header value")

    pairs = {}
    for entry in cookie.split(";"):
        name, _, value = entry.strip().partition("=")
        pairs[name] = value

    sapisid = pairs.get("SAPISID") or pairs.get("__Secure-3PAPISID")
    if not sapisid:
        raise ValueError("cookie file must contain SAPISID or __Secure-3PAPISID")
    return cookie, sapisid

def sanitize_private_fixture(value, path: tuple[str, ...] = (), redact: bool = False):
    if isinstance(value, list):
        return [sanitize_private_fixture(item, path, redact) for item in value]

    parent = path[-1] if path else ""
    if isinstance(value, dict):
        result = {}
        for key, item in value.items():
            if key in PRIVATE_METADATA or (key == "timestamp" and parent == "entityBatchUpdate"):
                continue

            personalized = False
            if key in {"title", "subtitle", "description"} and parent == "musicTwoRowItemRenderer":
                personalized = "createPlaylistEndpoint" not in value.get("navigationEndpoint", {})
            elif key == "name" and parent == "googleAccountHeaderRenderer":
                personalized = True
            elif key == "label" and "musicPlayButtonRenderer" in path:
                personalized = True

            result[key] = sanitize_private_fixture(item, (*path, key), redact or personalized or key in PRIVATE_FIELDS)
        return result

    if not isinstance(value, str):
        return value
    if redact:
        return REDACTED

    if parent == "browseId" and not value.startswith("FEmusic_"):
        return REDACTED
    if parent == "url":
        url = urlsplit(value)
        if url.hostname not in {"www.gstatic.com", "support.google.com"}:
            return REDACTED
        return url._replace(query="", fragment="").geturl()
    return value

def request_fixture(
    endpoint: str, payload: dict, *, parameters: dict | None = None, visitor_data: str = "",
    credentials: tuple[str, str] | None = None, identity: str | None = None,
) -> tuple[bytes, dict]:
    client = {"clientName": "WEB_REMIX", "clientVersion": CLIENT_VERSION, "hl": "en", "gl": "US"}
    context = {"client": client}
    headers = {
        "Content-Type": "application/json",
        "X-YouTube-Client-Name": "67",
        "X-YouTube-Client-Version": CLIENT_VERSION,
        "Origin": ORIGIN,
    }
    if visitor_data:
        client["visitorData"] = visitor_data
        headers["X-Goog-Visitor-Id"] = visitor_data

    if credentials and identity:
        context["user"] = {"onBehalfOfUser": identity}

    query = urlencode({"prettyPrint": "false", **(parameters or {})})
    body = json.dumps({"context": context, **payload}).encode()
    request = Request(f"{ORIGIN}/youtubei/v1/{endpoint}?{query}", data=body, headers=headers)
    if credentials:
        cookie, sapisid = credentials
        timestamp = int(time())
        signature = sha1(f"{timestamp} {sapisid} {ORIGIN}".encode()).hexdigest()
        request.add_unredirected_header("Cookie", cookie)
        request.add_unredirected_header("Authorization", f"SAPISIDHASH {timestamp}_{signature}")
        request.add_unredirected_header("X-Origin", ORIGIN)

    with urlopen(request, timeout=DOWNLOAD_TIMEOUT) as response:
        raw = response.read()

    data = json.loads(raw)
    if not isinstance(data, dict) or not any(key in data for key in ("contents", "continuationContents", "actions")):
        raise ValueError(f"{endpoint} did not return fixture data")
    return raw, data

def fetch_fixture(
    name: str, fixture: Fixture, credentials: tuple[str, str] | None, identity: str | None
) -> dict[str, bytes]:
    first, response = request_fixture(fixture.endpoint, fixture.payload, credentials=credentials, identity=identity)
    if fixture.group == "private":
        first = serialize_private_fixture(response)
    files = {name: first}
    if not fixture.next_renderer:
        return files

    token = continuation_token(fixture, response)
    next_page, continuation = request_fixture(
        fixture.endpoint,
        {},
        parameters={"ctoken": token, "continuation": token, "type": "next"},
        visitor_data=response.get("responseContext", {}).get("visitorData", ""),
        credentials=credentials,
        identity=identity,
    )

    shelf = continuation.get("continuationContents", {}).get(f"{fixture.next_renderer}Continuation", {})
    if not shelf.get("items") and not shelf.get("contents"):
        raise ValueError("continuation did not return results")

    if fixture.group == "private":
        next_page = serialize_private_fixture(continuation)

    files[f"{name}-next"] = next_page
    return files

def serialize_private_fixture(response: dict) -> bytes:
    sanitized = sanitize_private_fixture(response)
    return (json.dumps(sanitized, ensure_ascii=False, indent=2) + "\n").encode()

def save_fixture(path: Path, body: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = NamedTemporaryFile(dir=path.parent, delete=False)
    pending = Path(temporary.name)
    try:
        with temporary:
            temporary.write(body)
        pending.replace(path)
    finally:
        pending.unlink(missing_ok=True)

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("selection", nargs="?", default="all", choices=("all", "search", "browse", "private", *FIXTURES))
    parser.add_argument("--output", type=Path, default=FIXTURE_DIR)
    parser.add_argument("--cookie-file", type=Path, help="file containing a single Cookie header value")
    parser.add_argument("--identity", help="channel identity to use for private requests")
    options = parser.parse_args()

    selection = options.selection
    if selection in FIXTURES:
        selected = {selection: FIXTURES[selection]}
    else:
        selected = {
            name: case for name, case in FIXTURES.items()
            if case.group == selection or (selection == "all" and case.group != "private")
        }

    if any(case.group == "private" for case in selected.values()) and options.cookie_file is None:
        parser.error("private fixtures require --cookie-file")

    name = selection
    try:
        credentials = read_cookie(options.cookie_file) if options.cookie_file else None
        generated = {}
        for name, case in selected.items():
            private = case.group == "private"
            files = fetch_fixture(name, case, credentials if private else None, options.identity if private else None)
            for filename, body in files.items():
                generated[options.output / f"{filename}.json"] = body

        for path, body in generated.items():
            save_fixture(path, body)
            print(f"Generated {path}")
    except (KeyError, IndexError, OSError, TypeError, ValueError) as error:
        print(f"Could not generate fixture {name}: {error}", file=sys.stderr)
        return 1
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
