#!/usr/bin/env python3
"""Download the recorded responses used by the local HTTP server."""

import json
import sys
from pathlib import Path
from tempfile import NamedTemporaryFile
from urllib.request import urlopen

from endpoints.common import FIXTURES

DOWNLOAD_TIMEOUT = 30
YT_MUSIC_FIXTURES = "https://raw.githubusercontent.com/sigma67/ytmusicapi/28e00ddc0fffb69d65656d18af35845d656b3096/tests/data"
FIXTURE_FILES = [
    "2024_03_get_album.json",
    "2024_03_get_playlist.json",
    "2024_03_get_playlist_public.json",
    "2025_01_get_playlist_chart.json",
    "2025_10_get_playlist_collaborative.json",
    "2025_11_get_explore.json",
    "2025_12_get_playlist_audio.json",
    "2026_05_get_album.json",
    "2026_05_get_artist1.json",
    "2026_05_get_artist2.json",
    "2026_07_get_artist_hashtag.json",
    "2026_07_get_artist_two_column.json",
    "2026_07_get_charts_us_albums_no_genres.json",
    "2026_11_get_artist_promo_carousel.json",
]


def update_fixture(destination: Path) -> None:
    source = f"{YT_MUSIC_FIXTURES}/{destination.name}"
    with urlopen(source, timeout=DOWNLOAD_TIMEOUT) as response:
        body = response.read()
    json.loads(body)

    temporary = NamedTemporaryFile(dir=destination.parent, delete=False)
    pending = Path(temporary.name)
    try:
        with temporary:
            temporary.write(body)
        pending.replace(destination)
    finally:
        pending.unlink(missing_ok=True)


def main() -> int:
    for fixture in FIXTURE_FILES:
        try:
            update_fixture(FIXTURES / fixture)
        except (OSError, ValueError) as error:
            print(f"Could not update {fixture}: {error}", file=sys.stderr)
            return 1
        print(f"Updated {fixture}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
