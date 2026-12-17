from .common import Endpoint, authenticated

# account menu: https://github.com/SimoHypers/limusic/blob/f82fc1ec0fe1e12ea023cb6da1550a911aa80eaf/crates/innertube/src/endpoints.rs#L486
# account list: https://github.com/SimoHypers/limusic/blob/f82fc1ec0fe1e12ea023cb6da1550a911aa80eaf/crates/innertube/src/endpoints.rs#L517
class AccountEndpoint(Endpoint):
    def validate(self, handler, request, query, raw):
        return super().validate(handler, request, query, raw) and authenticated(handler)

    def response_body(self, handler, request, query):
        if self.path.endswith("/account_menu"):
            return b'''{
                "responseContext":{"mainAppWebResponseContext":{"datasyncId":"local-sync-id||channel"}},
                "actions":[{"openPopupAction":{"popup":{"multiPageMenuRenderer":{"header":{"activeAccountHeaderRenderer":{
                    "accountName":{"simpleText":"Local User"},"channelHandle":{"simpleText":"@local"},
                    "accountPhoto":{"thumbnails":[{"url":"https://example.invalid/avatar"}]},
                    "navigationEndpoint":{"browseEndpoint":{"browseId":"UCLOCAL"}}
                }}}}}}]
            }'''
        return b'''{
            "responseContext":{"mainAppWebResponseContext":{"datasyncId":"local-sync-id||channel"}},
            "actions":[{"getMultiPageMenuAction":{"menu":{"multiPageMenuRenderer":{"sections":[
                {"accountSectionListRenderer":{"contents":[{"accountItemSectionRenderer":{"contents":[{"accountItem":{
                    "accountName":{"simpleText":"Local User"},"channelHandle":{"simpleText":"@local"},
                    "isSelected":true,"hasChannel":true,
                    "serviceEndpoint":{"selectActiveIdentityEndpoint":{"supportedTokens":[
                        {"datasyncIdToken":{"datasyncIdToken":"local-sync-id||channel"}}
                    ]}}
                }}]}}]}}
            ]}}}}]
        }'''

ENDPOINTS = (
    AccountEndpoint("POST", "/youtubei/v1/account/account_menu"),
    AccountEndpoint("POST", "/youtubei/v1/account/accounts_list"),
)
