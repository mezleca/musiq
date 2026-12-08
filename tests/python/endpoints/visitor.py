from .common import Endpoint

# https://github.com/SimoHypers/limusic/blob/f82fc1ec0fe1e12ea023cb6da1550a911aa80eaf/crates/innertube/src/transport.rs#L628
class VisitorEndpoint(Endpoint):
    def response_body(self, handler, request, query):
        visitor = "CgtlocalVisitor"
        if self.path == "/visitor-recovery/sw.js_data":
            visitor = "Cgtfresh" if getattr(handler.server, "playback_visitor_rejected", False) else "Cgtstale"
        elif self.path == "/visitor-recovery-http-400/sw.js_data":
            visitor = "Cgtfresh" if getattr(handler.server, "playback_visitor_http_400", False) else "Cgtstale"
        elif self.path == "/visitor-recovery-unchanged/sw.js_data":
            visitor = "Cgtstale"
        return f")]}}'\n[[0,0,[\"{visitor}\"]]]".encode()

ENDPOINTS = (
    VisitorEndpoint("GET", "/sw.js_data"),
    VisitorEndpoint("GET", "/visitor-recovery/sw.js_data"),
    VisitorEndpoint("GET", "/visitor-recovery-http-400/sw.js_data"),
    VisitorEndpoint("GET", "/visitor-recovery-unchanged/sw.js_data"),
)
