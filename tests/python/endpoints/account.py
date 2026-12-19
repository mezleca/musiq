import json

from generate_fixtures import fixture_path

from .common import Endpoint, authenticated

LOCAL_SYNC_TOKEN = "local-sync-id||channel"


class AccountEndpoint(Endpoint):
    def validate(self, handler, request, query, raw):
        return super().validate(handler, request, query, raw) and authenticated(handler)

    def response_body(self, handler, request, query):
        if self.path.endswith("/account_menu"):
            data = json.loads(fixture_path("account-menu").read_bytes())
            menu = data["actions"][0]["openPopupAction"]["popup"]["multiPageMenuRenderer"]
            for section in menu["sections"]:
                for item in section.get("multiPageMenuSectionRenderer", {}).get("items", []):
                    endpoint = item.get("compactLinkRenderer", {}).get("navigationEndpoint", {}).get("browseEndpoint", {})
                    config = endpoint.get("browseEndpointContextSupportedConfigs", {}).get("browseEndpointContextMusicConfig", {})
                    if config.get("pageType") == "MUSIC_PAGE_TYPE_USER_CHANNEL":
                        endpoint["browseId"] = "UCLOCAL"
        else:
            data = json.loads(fixture_path("accounts-list").read_bytes())
            menu = data["actions"][0]["getMultiPageMenuAction"]["menu"]["multiPageMenuRenderer"]
            for section in menu["sections"]:
                for group in section.get("accountSectionListRenderer", {}).get("contents", []):
                    for item in group.get("accountItemSectionRenderer", {}).get("contents", []):
                        account = item.get("accountItem", {})
                        if account.get("isSelected"):
                            account["serviceEndpoint"]["selectActiveIdentityEndpoint"]["supportedTokens"] = [
                                {"datasyncIdToken": {"datasyncIdToken": LOCAL_SYNC_TOKEN}}
                            ]
        data["responseContext"]["mainAppWebResponseContext"] = {"datasyncId": LOCAL_SYNC_TOKEN}
        return json.dumps(data).encode()


ENDPOINTS = (
    AccountEndpoint("POST", "/youtubei/v1/account/account_menu"),
    AccountEndpoint("POST", "/youtubei/v1/account/accounts_list"),
)
