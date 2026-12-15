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
    const auto suggestions = YoutubeMusicCatalog(client).suggestions("seed query");
    REQUIRE(suggestions);
    REQUIRE(suggestions->queries.size() == 1);
    REQUIRE(suggestions->queries.front().query == "la vie en rose karaoke");

    const auto results = catalog.search({.query = "search query"});
    REQUIRE(results);
    REQUIRE(results->shelves.size() == 1);
    CHECK(results->shelves[0].title == "Other results");
    CHECK(results->shelves[0].items.size() == 2);

    const auto home = catalog.browse({.browse_id = "FEmusic_home"});
    REQUIRE(home);
    REQUIRE(home->shelves.empty());
    REQUIRE(home->continuation);
    const auto more_home = catalog.more(*home->continuation);
    REQUIRE(more_home);
}

TEST_CASE("artist browse parses distinct discography links", "[youtube][endpoint]") {
    CatalogBrowser browser(test_config());
    const auto wait_for_page = [&browser] {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (browser.channel_content().loading && std::chrono::steady_clock::now() < deadline) {
            TaskQueue::instance().drain();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        REQUIRE_FALSE(browser.channel_content().loading);
        INFO(browser.channel_content().error);
        REQUIRE(browser.channel_content().page);
    };

    browser.channel({.browse_id = "2026_05_get_artist2.json"});
    browser.channel({.browse_id = "UCJwGWV914kBlV4dKRn7AEFA"});
    REQUIRE(browser.channel_state().loading);
    wait_for_page();
    const auto page = browser.channel_state().page;
    REQUIRE(page->channel_header);
    CHECK(page->channel_header->title == "Hatsune Miku");
    CHECK(page->channel_header->subscribers == "4.41M subscribers");
    CHECK_FALSE(page->channel_header->thumbnails.empty());

    const auto section = [&page](std::string_view title) { return std::ranges::find(page->shelves, title, &MusicShelf::title); };
    const auto albums = section("Albums");
    const auto singles = section("Singles & EPs");
    REQUIRE(albums != page->shelves.end());
    REQUIRE(singles != page->shelves.end());
    REQUIRE(albums->browse);
    REQUIRE(singles->browse);
    CHECK(albums->carousel);
    CHECK_FALSE(albums->items.empty());
    CHECK(albums->browse->browse_id == singles->browse->browse_id);
    CHECK(albums->browse->params == "ggMIegYIARoCAQI%3D");
    CHECK(singles->browse->params == "ggMIegYIAhoCAQI%3D");

    REQUIRE(browser.select_channel_section(albums->browse));
    wait_for_page();
    const auto releases = browser.channel_content().page;
    REQUIRE(releases->shelves.size() == 1);
    REQUIRE_FALSE(releases->shelves.front().items.empty());
    CHECK(releases->shelves.front().items.front().title == "Moon Glow");
    CHECK(browser.channel_state().page == page);

    REQUIRE(browser.more_channel_section());
    wait_for_page();
    REQUIRE(browser.channel_content().page == releases);
    REQUIRE(releases->shelves.size() == 2);
    REQUIRE_FALSE(releases->shelves.back().items.empty());
    CHECK(releases->shelves.back().items.front().title == "Mirai To Aru Machi Sorae");

    REQUIRE(browser.select_channel_section(singles->browse));
    wait_for_page();
    REQUIRE(browser.channel_content().page->shelves.size() == 1);
    REQUIRE_FALSE(browser.channel_content().page->shelves.front().items.empty());
    CHECK(browser.channel_content().page->shelves.front().items.front().title == "Capsule");

    browser.select_channel_section(std::nullopt);
    CHECK(browser.channel_content().page == page);

    REQUIRE(browser.select_channel_section(albums->browse));
    CHECK_FALSE(browser.channel_content().loading);
    REQUIRE(browser.channel_content().page == releases);
    CHECK(browser.channel_content().page->shelves.size() == 2);
}

TEST_CASE("playlist browse separates track and recommendation continuations", "[youtube][endpoint]") {
    const auto config = test_config();
    const auto session = authenticated_session(config);
    const YoutubeMusicClient client(session, config);
    const auto playlist = YoutubeMusicPlaylists(client).get("PLaZPMsuQNCsWn0iVMtGbaUXO6z-EdZaZm");
    REQUIRE(playlist);
    CHECK(playlist->title == "03 Jan 12:09");
    REQUIRE_FALSE(playlist->tracks.empty());
    REQUIRE(playlist->continuation);
    REQUIRE(playlist->recommendations_continuation);
    CHECK(playlist->continuation->token.starts_with("4qmFsgL5"));
    CHECK(playlist->recommendations_continuation->token.starts_with("4qmFsgI4"));
}

TEST_CASE("album links use the release header and track shelf", "[youtube][endpoint]") {
    const YoutubeMusicSession session;
    const YoutubeMusicClient client(session, test_config());
    MusicItem link;
    link.title = "2017";

    SECTION("Revival") {
        link.endpoint.browse_id = "MPREb_4pL8gzRtw1p";
        const auto album = read_playlist(client, link);
        REQUIRE(album);
        CHECK(album->title == "Revival");
        CHECK(album->author.text == "Eminem");
        CHECK(album->tracks.size() == 19);
    }

    SECTION("17 has tracks without individual covers") {
        link.endpoint.browse_id = "MPREb_Tr9YVfRfip1";
        const auto album = read_playlist(client, link);
        REQUIRE(album);
        CHECK(album->title == "17");
        REQUIRE_FALSE(album->thumbnails.empty());
        REQUIRE(album->tracks.size() == 11);
        const auto& track = album->tracks.front();
        REQUIRE_FALSE(track.thumbnails.empty());
        CHECK(track.thumbnails.front().url == album->thumbnails.front().url);
        CHECK(track.album.endpoint.browse_id == link.endpoint.browse_id);
    }
}

TEST_CASE("channel playlist does not paginate recommendations as tracks", "[youtube][endpoint]") {
    const auto config = test_config();
    const YoutubeMusicSession session;
    const YoutubeMusicClient client(session, config);
    const auto playlist = YoutubeMusicPlaylists(client).get("PLxyTaDz8f5PBc-8kE36gvB-eflhODG2dw");
    REQUIRE(playlist);
    REQUIRE(playlist->recommendations_continuation);
    REQUIRE_FALSE(playlist->continuation);

    CatalogBrowser browser(config);
    REQUIRE(browser.select_channel_section(MusicBrowseRequest{.browse_id = "VLPLxyTaDz8f5PBc-8kE36gvB-eflhODG2dw"}));
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (browser.channel_content().loading && std::chrono::steady_clock::now() < deadline) {
        TaskQueue::instance().drain();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    REQUIRE(browser.channel_content().page);
    CHECK_FALSE(browser.more_channel_section());
}

TEST_CASE("catalog browse parses the recorded YouTube Music layouts", "[youtube][endpoint]") {
    const YoutubeMusicSession session;
    const YoutubeMusicClient client(session, test_config());
    const YoutubeMusicCatalog catalog(client);
    const auto index = client.post("test/recorded-browse", json::object(), {});
    REQUIRE(index);
    const auto fixtures = index->data.at("fixtures").get<std::vector<std::string>>();
    REQUIRE_FALSE(fixtures.empty());

    for (const auto& fixture : fixtures) {
        CAPTURE(fixture);
        const auto page = catalog.browse({.browse_id = fixture});
        if (!page) {
            FAIL_CHECK(page.error().message);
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
    REQUIRE(session.user()->name == "Local User");
    REQUIRE(session.identities().size() == 1);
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
