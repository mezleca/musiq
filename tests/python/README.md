# YouTube Music test server

This server creates a basic yt music API. It validates requests and send JSON responses from `fixture/` or mock data, so endpoint tests can run offline.

## Runing tests

```sh
./ez test --endpoints
```

## Generating fixtures

```sh
python3 tests/python/generate_fixtures.py
# or
python3 tests/python/generate_fixtures.py <fixture_name>
```

### Generating private fixtures

1. Sign in to [YouTube Music](https://music.youtube.com/) and open **Developer Tools → Network**.
2. Open **Library** or your account menu. Find a request to `music.youtube.com/youtubei/v1/` whose `Authorization` header starts with `SAPISIDHASH`.
3. Copy that request's `Cookie` value, without the `Cookie:` prefix. It must include `SAPISID` or `__Secure-3PAPISID`.
4. Save the value somewhere on your pc, then run:

```sh
python3 tests/python/generate_fixtures.py private --cookie-file /home/user/private/mmcookies.txt
```
