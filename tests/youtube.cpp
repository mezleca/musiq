#include "../src/youtube/catalog.hpp"
#include "../src/youtube/catalog-browser.hpp"
#include "../src/youtube/client.hpp"
#include "../src/youtube/playlist-browser.hpp"
#include "../src/youtube/playlists.hpp"
#include "../src/youtube/queue.hpp"
#include "../src/youtube/schema/player.hpp"
#include "../src/youtube/session.hpp"
#include "../src/youtube/stream.hpp"

#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>
#include <utility>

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

TEST_CASE("music items keep their media type and view count", "[youtube]") {
    const auto data = nlohmann::json::parse(R"({
        "flexColumns": [
            {"musicResponsiveListItemFlexColumnRenderer": {"text": {"runs": [{"text": "A song"}]}}},
            {"musicResponsiveListItemFlexColumnRenderer": {"text": {"runs": [
                {"text": "Song"}, {"text": " • "}, {"text": "Artist"}
            ]}}},
            {"musicResponsiveListItemFlexColumnRenderer": {"text": {"runs": [{"text": "1.2M views"}]}}}
        ]
    })");

    const auto item = data.get<MusicItem>();
    CHECK(item.title == "A song");
    CHECK(item.type == "Song");
    CHECK(item.views == "1.2M views");
}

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

TEST_CASE("anonymous discovery flow", "[youtube][endpoint]") {
    const YoutubeMusicSession session;
    const auto config = test_config();
    const YoutubeMusicClient client(session, config);
    const auto visitor = client.visitor_data();
    REQUIRE(visitor);
    REQUIRE(visitor->visitor_data == "CgtlocalVisitor");

    const YoutubeMusicCatalog catalog(client);
    const auto suggestions = catalog.suggestions("la vie en rose");
    REQUIRE(suggestions);

    const auto home = catalog.browse({.browse_id = "FEmusic_home"});
    REQUIRE(home);
    REQUIRE(home->shelves.empty());
    REQUIRE(home->continuation);
    const auto more_home = catalog.more(*home->continuation);
    REQUIRE(more_home);
}

TEST_CASE("filtered song search parses recorded responses", "[youtube][endpoint]") {
    const YoutubeMusicSession session;
    const YoutubeMusicClient client(session, test_config());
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
    REQUIRE(browser.load(session, item));

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while ((browser.loading() || browser.recommendations_loading()) && std::chrono::steady_clock::now() < deadline) {
        TaskQueue::instance().drain();
        browser.poll(item);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    REQUIRE_FALSE(browser.loading());
    REQUIRE_FALSE(browser.recommendations_loading());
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
    const YoutubeMusicClient client(session, test_config());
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

TEST_CASE("playback and queue continuation flow", "[youtube][endpoint]") {
    const YoutubeMusicSession session;
    const auto config = test_config();
    const YoutubeMusicClient client(session, config);
    const auto player = client.player({.video_id = "video-id"});
    REQUIRE(player);
    REQUIRE(player->status == "LOGIN_REQUIRED");
    REQUIRE(player->reason == "Sign in");

    const auto queue = YoutubeMusicQueue(client).next({.video_id = "video-id"});
    REQUIRE(queue);
    REQUIRE(queue->items.empty());
    REQUIRE(queue->continuation);
    const auto more_queue = YoutubeMusicQueue(client).more(*queue->continuation);
    REQUIRE(more_queue);
}

TEST_CASE("authenticated account selection flow", "[youtube][endpoint]") {
    const auto config = test_config();
    const auto session = authenticated_session(config);
    REQUIRE(session.identity() == "local-sync-id");
    REQUIRE(session.user());
    CHECK_FALSE(session.user()->name.empty());
    CHECK(session.user()->channel_browse_id == "UCLOCAL");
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

TEST_CASE("authenticated playlist read and continuation flow", "[youtube][endpoint]") {
    const auto config = test_config();
    const auto session = authenticated_session(config);
    const YoutubeMusicClient client(session, config);
    const YoutubeMusicPlaylists playlists(client);
    const auto library = playlists.library();
    REQUIRE(library);

    MusicItem item;
    item.endpoint.browse_id = "VLPLlocal-created";
    PlaylistBrowser browser(config);
    const auto wait_for_page = [&] {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (browser.loading() && std::chrono::steady_clock::now() < deadline) {
            TaskQueue::instance().drain();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        REQUIRE_FALSE(browser.loading());
    };

    REQUIRE(browser.load(session, item));
    wait_for_page();
    const auto& playlist = browser.playlist();
    REQUIRE(playlist.track_count);
    REQUIRE_FALSE(playlist.tracks.empty());
    REQUIRE(std::cmp_greater(*playlist.track_count, playlist.tracks.size() + 1));
    const auto first_track = playlist.tracks.front().playlist_set_video_id;
    const auto track_count = browser.track_count();
    CHECK(std::cmp_equal(track_count, *playlist.track_count));

    REQUIRE(browser.load_more());
    CHECK_FALSE(browser.load_more());
    wait_for_page();
    REQUIRE(playlist.tracks.size() == track_count);
    CHECK(playlist.tracks.front().playlist_set_video_id == first_track);
    CHECK(std::ranges::count(playlist.tracks, first_track, &MusicItem::playlist_set_video_id) == 1);
    CHECK(browser.track_count() == track_count);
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
        browser.poll(item);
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

TEST_CASE("a confirmed playlist addition survives a stale library response", "[youtube][endpoint]") {
    const auto config = test_config();
    const auto session = authenticated_session(config);
    CatalogBrowser catalog(config);
    catalog.set_session(session);
    const std::string browse_id = "VLPLlocal-not-yet-listed";
    MusicItem item;
    item.endpoint.browse_id = browse_id;
    catalog.add_library_playlist(std::move(item));

    const auto listed = [&] {
        return std::ranges::any_of(catalog.library_playlists(), [&browse_id](const MusicItem& playlist) {
            return playlist.endpoint.browse_id == browse_id;
        });
    };
    REQUIRE(catalog.update().library);
    REQUIRE(listed());

    bool refreshed = false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!refreshed && std::chrono::steady_clock::now() < deadline) {
        TaskQueue::instance().drain();
        refreshed = catalog.update().library;
        if (!refreshed) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    REQUIRE(refreshed);
    CHECK(listed());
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

TEST_CASE("custom playlist cover can be removed without changing metadata", "[youtube][endpoint]") {
    const auto config = test_config();
    const auto session = authenticated_session(config);
    const YoutubeMusicClient client(session, config);
    const YoutubeMusicPlaylists playlists(client);

    const auto removed = playlists.update({.playlist_id = "VLPLlocal-created", .remove_thumbnail = true});
    REQUIRE(removed);
    CHECK(removed->status == "STATUS_SUCCEEDED");
}
