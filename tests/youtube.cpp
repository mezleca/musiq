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

TEST_CASE("catalog keeps mix carousels and reads action continuations", "[youtube]") {
    const auto page = json::parse(R"({
        "onResponseReceivedActions": [{
            "appendContinuationItemsAction": {
                "continuationItems": [
                    {"musicCarouselShelfRenderer": {
                        "header": {"musicCarouselShelfBasicHeaderRenderer": {"title": {"simpleText": "Mixed for you"}}},
                        "contents": [{"musicTwoRowItemRenderer": {
                            "title": {"simpleText": "My Mix"},
                            "navigationEndpoint": {"watchPlaylistEndpoint": {"playlistId": "RDmix"}}
                        }}]
                    }},
                    {"continuationItemRenderer": {"continuationEndpoint": {"continuationCommand": {"token": "next-page"}}}}
                ]
            }
        }]
    })").get<MusicPage>();

    REQUIRE(page.shelves.size() == 1);
    CHECK(page.shelves[0].title == "Mixed for you");
    CHECK(page.shelves[0].carousel);
    REQUIRE(page.shelves[0].items.size() == 1);
    CHECK(page.shelves[0].items[0].endpoint.browse_id == "VLRDmix");
    REQUIRE(page.continuation);
    CHECK(page.continuation->token == "next-page");
}

TEST_CASE("mix playlist headers accept plain text", "[youtube]") {
    const auto playlist = json::parse(R"({
        "header": {"musicDetailHeaderRenderer": {
            "title": {"simpleText": "My Mix"},
            "straplineTextOne": {"simpleText": "YouTube Music"},
            "subtitle": {"simpleText": "Mix"},
            "secondSubtitle": {"simpleText": "20 songs"}
        }}
    })").get<MusicPlaylist>();

    CHECK(playlist.title == "My Mix");
    CHECK(playlist.author.text == "YouTube Music");
    CHECK(playlist.track_count == 20);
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
    const auto suggestions = YoutubeMusicCatalog(client).suggestions("seed query");
    REQUIRE(suggestions);
    REQUIRE(suggestions->queries.size() == 1);
    REQUIRE(suggestions->queries.front().query == "la vie en rose karaoke");

    const auto results = catalog.search({.query = "search query"});
    REQUIRE(results);
    REQUIRE(results->shelves.size() == 2);
    CHECK(results->shelves[0].title == "Songs");
    CHECK(results->shelves[1].title == "Albums");

    const auto home = catalog.browse({.browse_id = "FEmusic_home"});
    REQUIRE(home);
    REQUIRE(home->shelves.empty());
    REQUIRE(home->continuation);
    const auto more_home = catalog.more(*home->continuation);
    REQUIRE(more_home);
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
    REQUIRE(session.user()->name == "Local User");
    REQUIRE(session.identities().size() == 1);
}

TEST_CASE("direct playback refreshes a rejected visitor before falling back", "[youtube][endpoint]") {
    auto config = test_config();
    config.web_url += "/visitor-recovery";
    const YoutubeMusicSession session;
    YoutubeMediaStream stream(std::move(config));
    stream.warm_up();

    const auto audio = stream.resolve(session, "visitor-recovery");
    REQUIRE(audio);
    CHECK(audio->url == "https://example.com/direct-audio");
    CHECK(audio->size == 1234);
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
