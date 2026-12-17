import json
from dataclasses import dataclass
from urllib.parse import parse_qs, urlsplit

@dataclass(frozen=True)
class Endpoint:
    method: str
    path: str

    def matches(self, method: str, url: str) -> bool:
        return method == self.method and urlsplit(url).path == self.path

    def handle(self, handler, url: str, raw: bytes) -> None:
        parsed = urlsplit(url)
        request = json.loads(raw or b"{}")
        query = parse_qs(parsed.query)
        if not self.validate(handler, request, query, raw):
            handler.send_error(400)
            return

        status = self.response_status(request, query)
        if status != 200:
            handler.send_error(status)
            return

        body = self.response_body(handler, request, query)
        if body is None:
            handler.respond(200)
        else:
            handler.respond(200, body, {"Content-Type": "application/json"})

    def response_body(self, handler, request, query) -> bytes | None:
        return None

    def response_status(self, request, query) -> int:
        return 200

    def validate(self, handler, request: dict, query: dict[str, list[str]], raw: bytes) -> bool:
        if self.path.startswith("/youtubei/v1/"):
            if "context" not in request or not handler.headers.get("X-YouTube-Client-Name"):
                return False
            if query.get("prettyPrint") != ["false"]:
                return False
        return True

def authenticated(handler) -> bool:
    return (
        "SAPISID=local-secret" in handler.headers.get("Cookie", "")
        and handler.headers.get("Authorization", "").startswith("SAPISIDHASH ")
    )
