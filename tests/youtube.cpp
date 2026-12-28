#include "youtube/catalog/api.hpp"
#include "youtube/catalog/browser.hpp"
#include "youtube/client.hpp"
#include "youtube/playlist/browser.hpp"
#include "youtube/playlist/api.hpp"
#include "youtube/queue.hpp"
#include "youtube/schema/player.hpp"
#include "youtube/session.hpp"
#include "youtube/stream.hpp"

#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>
#include <utility>

static YoutubeMusicConfig test_config() {
    const char* api_url = std::getenv("MUSIQ_TEST_API_URL");
    const char* web_url = std::getenv("MUSIQ_TEST_WEB_URL");
    if (api_url == nullptr || web_url == nullptr) {
        SKIP("run through tests/python/server.py to start the local server");
    }
    return {.api_url = api_url, .web_url = web_url};
}

static YoutubeMusicSession authenticated_session(const YoutubeMusicConfig& config) {
    YoutubeMusicSession session;
    REQUIRE(session.authenticate("SAPISID=local-secret", "local-sync-id", config));
    return session;
}

TEST_CASE("a music item survives an unrecognized thumbnail renderer", "[youtube]") {
    const auto data = nlohmann::json::parse(R"({
        "title": {"runs": [{"text": "Saved track"}]},
        "navigationEndpoint": {"watchEndpoint": {"videoId": "saved-track"}},
        "thumbnail": {"unrecognizedRenderer": {}}
    })");

    const auto item = data.get<MusicItem>();
    CHECK(item.title == "Saved track");
    CHECK(item.endpoint.video_id == "saved-track");
    CHECK(item.thumbnails.empty());
}

TEST_CASE("created playlists appear in the local library immediately", "[youtube]") {
    CatalogBrowser catalog;
    MusicItem item;
    item.title = "New playlist";
    item.endpoint.browse_id = "VLPLnew";
    catalog.add_library_playlist(item);

    REQUIRE(catalog.update().library);
    REQUIRE(catalog.library_playlists().size() == 1);
    CHECK(catalog.library_playlists().front().title == "New playlist");

    catalog.update_playlist_cover("VLPLnew", {{.url = "https://example.com/cover.jpg"}});
    REQUIRE(catalog.update().library);
    REQUIRE(catalog.library_playlists().front().thumbnails.size() == 1);
    CHECK(catalog.library_playlists().front().thumbnails.front().url == "https://example.com/cover.jpg");

    catalog.remove_playlist("PLnew");
    REQUIRE(catalog.update().library);
    CHECK(catalog.library_playlists().empty());
}

TEST_CASE("filtered song search parses recorded responses", "[youtube][endpoint]") {
    const YoutubeMusicSession session;
    const auto config = test_config();
    const YoutubeMusicClient client(session, config);
    const YoutubeMusicCatalog catalog(client);

    const auto results = catalog.search({.query = "oasis wonderwall", .filter = MusicSearchFilter::Songs});
    REQUIRE(results);
    if (results->continuation) CHECK(catalog.more(*results->continuation));
}

TEST_CASE("playlist recommendation tokens retain channel scope", "[youtube]") {
    const YoutubeMusicSession session;
    const YoutubeMusicClient client(session);
    MusicContinuation continuation;
    continuation.set_scope(MusicRoute::Playlist, {.auth = MusicAuth::Required}, "other-channel");

    const auto result = YoutubeMusicPlaylists(client).recommendations("PLtest", continuation);
    REQUIRE_FALSE(result);
    CHECK(result.error().kind == YoutubeErrorKind::Authentication);
}

TEST_CASE("playlist loading keeps recommendations separate from tracks", "[youtube][endpoint]") {
    const auto config = test_config();
    const auto session = authenticated_session(config);
    bool fail = false;
    SECTION("successful suggestions") {}
    SECTION("failed suggestions leave the playlist usable") { fail = true; }

    const MusicItem item{.endpoint = {.browse_id = fail ? "VLPLrecommendations-failure" : "VLPLrecommendations"}};
    PlaylistBrowser browser(config);
    std::vector<PlaylistChange> changes;
    browser.on_change([&changes](PlaylistChange change) { changes.push_back(change); });
    REQUIRE(browser.load(session, item));

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while ((browser.loading() || browser.recommendations_loading()) && std::chrono::steady_clock::now() < deadline) {
        TaskQueue::instance().drain();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    REQUIRE_FALSE(browser.loading());
    REQUIRE_FALSE(browser.recommendations_loading());
    CHECK(changes == std::vector{PlaylistChange::Loaded, PlaylistChange::Recommendations});
    CHECK(browser.error().empty());
    REQUIRE(browser.playlist().tracks.size() == 1);
    CHECK(browser.playlist().tracks.front().endpoint.video_id == "actual");

    if (fail) {
        CHECK_FALSE(browser.recommendations_error().empty());
        CHECK(browser.recommendations().empty());
    } else {
        CHECK(browser.recommendations_error().empty());
        REQUIRE(browser.recommendations().size() == 1);
        CHECK(browser.recommendations().front().endpoint.video_id == "suggested");
        CHECK(browser.recommendations().front().playlist_set_video_id.empty());
    }

    browser.invalidate();
    CHECK(browser.recommendations().empty());
}

TEST_CASE("channel playlist does not paginate recommendations as tracks", "[youtube][endpoint]") {
    const auto config = test_config();
    const YoutubeMusicSession session;
    const YoutubeMusicClient client(session, config);
    const auto playlist = YoutubeMusicPlaylists(client).get("PLlocal-recommendations");
    REQUIRE(playlist);
    REQUIRE(playlist->recommendations_continuation);
    REQUIRE_FALSE(playlist->continuation);

    CatalogBrowser browser(config);
    const MusicBrowseRequest request{.browse_id = "VLPLlocal-recommendations"};
    browser.channel_section(request);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (browser.channel_section_state(request).loading && std::chrono::steady_clock::now() < deadline) {
        TaskQueue::instance().drain();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    REQUIRE(browser.channel_section_state(request).page);
    CHECK_FALSE(browser.more_channel_section(request));
}

TEST_CASE("catalog browse parses the YouTube Music fixtures", "[youtube][endpoint]") {
    const YoutubeMusicSession session;
    const auto config = test_config();
    const YoutubeMusicClient client(session, config);
    const YoutubeMusicCatalog catalog(client);
    const auto index = client.post("test/browse-fixtures", json::object(), {});
    REQUIRE(index);
    const auto& fixtures = index->data.at("fixtures");
    REQUIRE_FALSE(fixtures.empty());

    for (const auto& fixture : fixtures) {
        const auto name = fixture.at("name").get<std::string>();
        CAPTURE(name);
        const MusicBrowseRequest request{
            .browse_id = fixture.at("browseId").get<std::string>(),
            .params = fixture.value("params", std::string{}),
        };
        if (name == "playlist" || name.starts_with("album-")) {
            const MusicItem item{.endpoint = {.browse_id = request.browse_id, .params = request.params}};
            CHECK(read_playlist(client, item));
        } else {
            const auto page = catalog.browse(request);
            CHECK(page);
            if (page && page->continuation && fixture.at("hasNext") == true) {
                CHECK(catalog.more(*page->continuation));
            }
        }
    }
}

TEST_CASE("direct playback refreshes a rejected visitor before falling back", "[youtube][endpoint]") {
    std::string video_id;
    SECTION("login required") {
        video_id = "visitor-recovery";
    }
    SECTION("HTTP bad request") {
        video_id = "visitor-recovery-http-400";
    }

    auto config = test_config();
    config.web_url += "/" + video_id;
    const YoutubeMusicSession session;
    YoutubeMediaStream stream(std::move(config));
    stream.warm_up();

    const auto audio = stream.resolve(session, video_id);
    REQUIRE(audio);
    CHECK(audio->url == "https://example.com/direct-audio");
    CHECK(audio->size == 1234);
}

TEST_CASE("direct playback does not reuse a rejected visitor on the next track", "[youtube][endpoint]") {
    auto config = test_config();
    config.web_url += "/visitor-recovery-unchanged";
    YoutubeMediaStream stream(std::move(config));
    stream.warm_up();

    const auto rejected = stream.resolve_direct("visitor-recovery-unchanged");
    REQUIRE_FALSE(rejected);
    CHECK(rejected.error().message.contains("HTTP 400"));
    CHECK_FALSE(stream.resolve_direct("visitor-recovery-next-track"));
}

TEST_CASE("new playlist browse falls back after three attempts when the cover is unavailable", "[youtube][endpoint]") {
    using namespace std::chrono_literals;
    const auto config = test_config();
    const auto session = authenticated_session(config);
    PlaylistBrowser browser(config);
    MusicItem item;
    item.endpoint.browse_id = "VLPLlocal-pending";
    REQUIRE(browser.load(session, item, PlaylistLoad::NewlyCreatedWithCover));
    CHECK(browser.newly_created());

    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (browser.loading() && std::chrono::steady_clock::now() < deadline) {
        TaskQueue::instance().drain();
        browser.retry_load(item);
        std::this_thread::sleep_for(1ms);
    }

    CHECK_FALSE(browser.loading());
    CHECK_FALSE(browser.newly_created());
    CHECK(browser.error().empty());
    CHECK(browser.playlist().title == "Playlist attempt 3");
}

TEST_CASE("authenticated playlist write flow", "[youtube][endpoint]") {
    const auto config = test_config();
    const auto session = authenticated_session(config);
    const YoutubeMusicClient client(session, config);
    const YoutubeMusicPlaylists playlists(client);

    const auto created = playlists.create({.title = "Local playlist"});
    REQUIRE(created);
    REQUIRE(created->id == "PLlocal-created");
    const auto added = playlists.add({.playlist_id = "PLlocal-created", .video_ids = {"video-id"}});
    REQUIRE(added);

    const auto image = std::filesystem::temp_directory_path() / "musiq-endpoint-cover.png";
    {
        std::ofstream file(image, std::ios::binary);
        file << "local-image";
    }
    const auto updated = playlists.update(
        {.playlist_id = "PLlocal-created",
         .title = "Renamed playlist",
         .description = "Local description",
         .privacy = MusicPlaylistPrivacy::Public,
         .thumbnail_path = image}
    );
    std::filesystem::remove(image);
    REQUIRE(updated);

    const auto removed = playlists.remove(
        {.playlist_id = "PLlocal-created", .entries = {{.video_id = "video-id", .set_video_id = "set-video-id"}}}
    );
    REQUIRE(removed);
}

TEST_CASE("authenticated users can save and unsave a playlist", "[youtube][endpoint]") {
    const auto config = test_config();
    const auto session = authenticated_session(config);
    const YoutubeMusicClient client(session, config);
    const YoutubeMusicPlaylists playlists(client);
    constexpr std::string_view id = "VLPLlocal-saved";
    const auto in_library = [&playlists, id] {
        const auto library = playlists.library();
        REQUIRE(library);
        return std::ranges::any_of(library->shelves, [id](const MusicShelf& shelf) {
            return std::ranges::any_of(shelf.items, [id](const MusicItem& item) { return item.endpoint.browse_id == id; });
        });
    };

    CHECK_FALSE(in_library());
    REQUIRE(playlists.save(id));
    CHECK(in_library());
    REQUIRE(playlists.unsave(id));
    CHECK_FALSE(in_library());
}

TEST_CASE("saving a playlist propagates a server refusal", "[youtube][endpoint]") {
    const auto config = test_config();
    const auto session = authenticated_session(config);
    const YoutubeMusicClient client(session, config);
    const YoutubeMusicPlaylists playlists(client);

    const auto result = playlists.save("VLPLlocal-refused");
    REQUIRE_FALSE(result);
    CHECK(result.error().kind == YoutubeErrorKind::Api);
}
