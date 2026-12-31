#include "TestHarness.h"
#include "../src/core/SubsonicCore.h"
#include "../src/core/SongSnapshot.h"

#include <cstdlib>
#include <filesystem>
#include <mutex>

#include <string>
#include <vector>

namespace {

struct FakeTransport : navidrome::IHttpTransport {
    std::vector<std::string> urls;
    std::vector<std::pair<std::string, std::string>> routes;
    navidrome::Error forcedError;
    int failTimes = 0;
    int authCalls = 0;

    navidrome::HttpResult getOnce(const std::string& url) override {
        urls.push_back(url);
        navidrome::HttpResult r;
        if (failTimes > 0) { --failTimes; r.error = forcedError; return r; }
        for (const auto& kv : routes)
            if (url.find(kv.first) != std::string::npos) { r.body = kv.second; return r; }
        r.body = R"({"subsonic-response":{"status":"ok","version":"1.16.1"}})";
        return r;
    }
    void onAuthRejected() override { ++authCalls; }
    void sleepMs(int) override {}
    int  jitterMs() override { return 0; }
};

struct FakeSettings : navidrome::ISettingsProvider {
    navidrome::SubsonicSettings s;
    navidrome::SubsonicSettings load() const override { return s; }
};

static navidrome::SubsonicSettings basicSettings() {
    navidrome::SubsonicSettings s;
    s.serverUrl = "http://h";
    s.username  = "u";
    s.password  = "p";
    s.salt      = "s";
    return s;
}

TEST_CASE(testSubsonicCore) {
    using navidrome::SubsonicCore;

    {
        FakeTransport tx;
        FakeSettings cfg;
        cfg.s.serverUrl = "https://nd.example.com/";
        cfg.s.username  = "alice";
        cfg.s.password  = "secret";
        cfg.s.salt      = "fb2k_navidrome";
        SubsonicCore core(tx, cfg);

        check(core.isConfigured(), "isConfigured true with url + user + pass");

        const std::string url = core.buildURL("ping.view");
        check(url.rfind("https://nd.example.com/rest/ping.view?", 0) == 0,
              "buildURL strips the trailing slash and mounts /rest/<endpoint>");
        const std::string tok =
            SubsonicCore::generateToken("secret", "fb2k_navidrome");
        check(url.find("&t=" + tok) != std::string::npos,
              "buildURL carries md5(password + salt) as the t= token");
        check(url.find("u=alice") != std::string::npos &&
              url.find("v=1.16.1") != std::string::npos &&
              url.find("f=json") != std::string::npos,
              "buildURL carries the u=/v=/f= auth params");

        const std::string s1 = core.streamURL("song1");
        check(s1.find("/rest/stream.view?") != std::string::npos &&
              s1.find("id=song1") != std::string::npos &&
              s1.find("coverArt=") == std::string::npos,
              "streamURL omits the coverArt param when none is given");
        check(core.streamURL("song1", "art9").find("coverArt=art9") != std::string::npos,
              "streamURL embeds the coverArt id when given");
    }

    {
        FakeTransport tx; FakeSettings cfg; cfg.s = basicSettings();
        tx.routes.push_back({"getArtists.view",
            R"({"subsonic-response":{"status":"ok","artists":{"index":[{"artist":[)"
            R"({"id":"ar1","name":"A"},{"id":"ar2","name":"B"}]}]}}})"});
        SubsonicCore core(tx, cfg);
        std::string err;
        auto artists = core.getArtists(err);
        check(err.empty() && artists.size() == 2 && artists[0].id == "ar1" &&
              artists[1].name == "B",
              "getArtists parses the nested index/artist arrays");
        check(tx.urls.size() == 1 &&
              tx.urls[0].find("getArtists.view") != std::string::npos,
              "getArtists issues one request when the library filter is off");
    }

    {
        FakeTransport tx; FakeSettings cfg; cfg.s = basicSettings();
        tx.routes.push_back({"getAlbumInfo2.view",
            R"({"subsonic-response":{"status":"ok","albumInfo":{"notes":"N","lastFmUrl":"L"}}})"});
        SubsonicCore core(tx, cfg);
        std::string err;
        auto info = core.getAlbumInfo("al 1", err);
        check(err.empty() && info.notes == "N" && info.lastFmUrl == "L" && tx.urls.size() == 1 &&
              tx.urls[0].find("/rest/getAlbumInfo2.view?") != std::string::npos &&
              tx.urls[0].find("&id=al%201") != std::string::npos,
              "getAlbumInfo asks getAlbumInfo2.view for the encoded album id");
        check(core.getAlbumInfo("", err).notes.empty() && tx.urls.size() == 1,
              "getAlbumInfo sends nothing without an album id");
    }

    {
        FakeTransport tx; FakeSettings cfg; cfg.s = basicSettings();
        tx.routes.push_back({"getSonicSimilarTracks.view",
            R"({"subsonic-response":{"status":"ok","sonicMatch":[{"entry":{"id":"a","title":"A"},"similarity":0.9},{"entry":{"id":"b","title":"B"},"similarity":0.4}]}})"});
        SubsonicCore core(tx, cfg);
        std::string err;
        auto songs = core.getSonicSimilarTracks("song 1", 5, err);
        check(err.empty() && songs.size() == 2 && songs[0].id == "a" && songs[1].id == "b",
              "getSonicSimilarTracks parses each sonicMatch entry into a song in order");
        check(tx.urls.size() == 1 &&
              tx.urls[0].find("/rest/getSonicSimilarTracks.view?") != std::string::npos &&
              tx.urls[0].find("&id=song%201") != std::string::npos &&
              tx.urls[0].find("&count=5") != std::string::npos,
              "getSonicSimilarTracks sends the encoded song id and count");
        check(core.getSonicSimilarTracks("", 5, err).empty() && tx.urls.size() == 1,
              "getSonicSimilarTracks sends nothing without a song id");
    }

    {
        FakeTransport tx; FakeSettings cfg; cfg.s = basicSettings();
        tx.routes.push_back({"findSonicPath.view",
            R"({"subsonic-response":{"status":"ok","sonicMatch":[{"entry":{"id":"start","title":"S"},"similarity":1.0},{"entry":{"id":"mid","title":"M"},"similarity":0.6},{"entry":{"id":"end","title":"E"},"similarity":0.45}]}})"});
        SubsonicCore core(tx, cfg);
        std::string err;
        auto path = core.findSonicPath("start", "end", 25, err);
        check(err.empty() && path.size() == 3 && path.front().id == "start" && path.back().id == "end",
              "findSonicPath returns the ordered path start..end");
        check(tx.urls.size() == 1 &&
              tx.urls[0].find("/rest/findSonicPath.view?") != std::string::npos &&
              tx.urls[0].find("&startSongId=start") != std::string::npos &&
              tx.urls[0].find("&endSongId=end") != std::string::npos,
              "findSonicPath sends both endpoint song ids");
        check(core.findSonicPath("start", "", 25, err).empty() && tx.urls.size() == 1,
              "findSonicPath sends nothing without both endpoints");
    }

    {
        FakeTransport tx; FakeSettings cfg; cfg.s = basicSettings();
        cfg.s.apiKey = "nd_abc 123";
        SubsonicCore core(tx, cfg);
        const std::string url = core.buildURL("ping.view");
        check(url.find("apiKey=nd_abc%20123") != std::string::npos,
              "an API key is sent as apiKey= (percent-encoded)");
        check(url.find("u=") == std::string::npos && url.find("&t=") == std::string::npos &&
              url.find("&s=") == std::string::npos,
              "apiKey auth omits u/t/s (OpenSubsonic rejects mixing them, error 43)");
        check(core.isConfigured(), "isConfigured true with a URL and an API key, no username/password");
        FakeSettings noAuth; noAuth.s.serverUrl = "http://h";
        SubsonicCore coreNoAuth(tx, noAuth);
        check(!coreNoAuth.isConfigured(), "isConfigured false with neither API key nor username/password");
    }

    {
        FakeTransport tx; FakeSettings cfg; cfg.s = basicSettings(); cfg.s.apiKey = "k";
        tx.routes.push_back({"tokenInfo.view",
            R"({"subsonic-response":{"status":"ok","tokenInfo":{"username":"alice"}}})"});
        SubsonicCore core(tx, cfg);
        std::string user, err;
        check(core.tokenInfo(user, err) && err.empty() && user == "alice" &&
              tx.urls.back().find("/rest/tokenInfo.view?") != std::string::npos &&
              tx.urls.back().find("apiKey=k") != std::string::npos,
              "tokenInfo returns the username the API key belongs to");
    }

    {
        FakeTransport tx; FakeSettings cfg; cfg.s = basicSettings();
        tx.routes.push_back({"reportPlayback.view",
            R"({"subsonic-response":{"status":"ok"}})"});
        SubsonicCore core(tx, cfg);
        std::string err;
        check(core.reportPlayback("song 1", 42000, "playing", true, err) && err.empty() &&
              tx.urls.back().find("/rest/reportPlayback.view?") != std::string::npos &&
              tx.urls.back().find("&mediaId=song%201") != std::string::npos &&
              tx.urls.back().find("&mediaType=song") != std::string::npos &&
              tx.urls.back().find("&positionMs=42000") != std::string::npos &&
              tx.urls.back().find("&state=playing") != std::string::npos &&
              tx.urls.back().find("&ignoreScrobble=true") != std::string::npos,
              "reportPlayback sends mediaId/mediaType/positionMs/state and ignoreScrobble when asked");
        check(core.reportPlayback("s2", 0, "stopped", false, err) &&
              tx.urls.back().find("&state=stopped") != std::string::npos &&
              tx.urls.back().find("ignoreScrobble") == std::string::npos,
              "reportPlayback omits ignoreScrobble when false");
        const std::size_t before = tx.urls.size();
        check(!core.reportPlayback("", 0, "playing", true, err) && tx.urls.size() == before,
              "reportPlayback sends nothing without a media id");
    }

    {
        FakeTransport tx; FakeSettings cfg; cfg.s = basicSettings();
        tx.forcedError = { navidrome::ErrorKind::Network, 0, 0, "reset" };
        tx.failTimes = 2;
        SubsonicCore core(tx, cfg);
        std::string err;
        check(core.ping(err) && err.empty() && tx.urls.size() == 3,
              "httpGet retries a retryable failure up to kMaxAttempts");
    }
    {
        FakeTransport tx; FakeSettings cfg; cfg.s = basicSettings();
        tx.forcedError = { navidrome::ErrorKind::NotFound, 404, 0, "nope" };
        tx.failTimes = 5;
        SubsonicCore core(tx, cfg);
        std::string err;
        check(!core.ping(err) && tx.urls.size() == 1,
              "httpGet does not retry a deterministic failure");
    }

    {
        FakeTransport tx; FakeSettings cfg; cfg.s = basicSettings();
        tx.forcedError = { navidrome::ErrorKind::Auth, 401, 0, "bad creds" };
        tx.failTimes = 1;
        SubsonicCore core(tx, cfg);
        std::string err;
        core.ping(err);
        check(tx.authCalls == 1 && core.lastError().kind == navidrome::ErrorKind::Auth,
              "a transport Auth failure calls onAuthRejected and lands in lastError");
    }
    {
        FakeTransport tx; FakeSettings cfg; cfg.s = basicSettings();
        tx.routes.push_back({"ping.view",
            R"({"subsonic-response":{"status":"failed","error":)"
            R"({"code":40,"message":"Wrong username or password"}}})"});
        SubsonicCore core(tx, cfg);
        std::string err;
        check(!core.ping(err) && tx.authCalls == 1 && !err.empty(),
              "a subsonic status=failed code 40 is classified Auth and warns once");
    }

    {
        FakeTransport tx; FakeSettings cfg; cfg.s = basicSettings();
        cfg.s.libraryFilter = true;
        cfg.s.libraryIdsCsv = "1,2";
        tx.routes.push_back({"getMusicFolders.view",
            R"({"subsonic-response":{"status":"ok","musicFolders":{"musicFolder":[)"
            R"({"id":1,"name":"A"},{"id":2,"name":"B"},{"id":3,"name":"C"}]}}})"});
        tx.routes.push_back({"getAlbumList2.view",
            R"({"subsonic-response":{"status":"ok","albumList2":{"album":[)"
            R"({"id":"al1","name":"One"}]}}})"});
        SubsonicCore core(tx, cfg);
        std::string err;
        auto albums = core.getAlbumList(navidrome::AlbumListType::Newest, 50, err);

        int listCalls = 0, mf1 = 0, mf2 = 0;
        for (const auto& u : tx.urls) {
            if (u.find("getAlbumList2.view") == std::string::npos) continue;
            ++listCalls;
            if (u.find("musicFolderId=1") != std::string::npos) ++mf1;
            if (u.find("musicFolderId=2") != std::string::npos) ++mf2;
        }
        check(listCalls == 2 && mf1 == 1 && mf2 == 1,
              "getAlbumList fans out once per selected library with musicFolderId");
        check(albums.size() == 1 && albums[0].id == "al1",
              "the fan-out merge dedupes results by id");
    }

    {
        FakeTransport tx; FakeSettings cfg; cfg.s = basicSettings();
        tx.routes.push_back({"songOffset=0",
            R"({"subsonic-response":{"status":"ok","searchResult3":{"song":[)"
            R"({"id":"s1","title":"A"},{"id":"s2","title":"B"}]}}})"});
        tx.routes.push_back({"songOffset=2",
            R"({"subsonic-response":{"status":"ok","searchResult3":{"song":[)"
            R"({"id":"s3","title":"C"}]}}})"});
        SubsonicCore core(tx, cfg);
        std::string err;
        auto songs = core.getAllSongs(err, 2);
        check(err.empty() && songs.size() == 3 && songs[2].id == "s3",
              "getAllSongs concatenates pages until a short one");
        check(tx.urls.size() == 2 &&
              tx.urls[0].find("search3.view") != std::string::npos &&
              tx.urls[0].find("query=&") != std::string::npos &&
              tx.urls[0].find("songCount=2") != std::string::npos &&
              tx.urls[0].find("artistCount=0&albumCount=0") != std::string::npos,
              "getAllSongs pages an empty search3 query with artists/albums off");
    }
    {
        FakeTransport tx; FakeSettings cfg; cfg.s = basicSettings();
        tx.routes.push_back({"search3.view",
            R"({"subsonic-response":{"status":"ok","searchResult3":{"song":[)"
            R"({"id":"s1","title":"A"},{"id":"s2","title":"B"}]}}})"});
        SubsonicCore core(tx, cfg);
        std::string err;
        auto songs = core.getAllSongs(err, 2);
        check(err.empty() && songs.size() == 2 && tx.urls.size() == 2,
              "getAllSongs stops when a page brings no new ids (offset ignored)");
    }
    {
        FakeTransport tx; FakeSettings cfg; cfg.s = basicSettings();
        tx.routes.push_back({"search3.view",
            R"({"subsonic-response":{"status":"failed","error":{"code":70,"message":"nope"}}})"});
        SubsonicCore core(tx, cfg);
        std::string err;
        auto songs = core.getAllSongs(err, 2);
        check(!err.empty() && songs.empty(), "getAllSongs surfaces a server error");
    }
    {
        FakeTransport tx; FakeSettings cfg; cfg.s = basicSettings();
        tx.routes.push_back({"offset=0",
            R"({"subsonic-response":{"status":"ok","albumList2":{"album":[)"
            R"({"id":"a1","name":"A","year":1971},{"id":"a2","name":"B","year":1975}]}}})"});
        tx.routes.push_back({"offset=2",
            R"({"subsonic-response":{"status":"ok","albumList2":{"album":[)"
            R"({"id":"a3","name":"C","year":1979}]}}})"});
        SubsonicCore core(tx, cfg);
        std::string err;
        auto albums = core.getAlbumsByYear(1970, 1979, 0, err, 2);
        check(err.empty() && albums.size() == 3 && albums[2].year == 1979,
              "getAlbumsByYear with no size pages until a short page");
        check(tx.urls.size() == 2 && tx.urls[0].find("getAlbumList2.view") != std::string::npos &&
              tx.urls[0].find("type=byYear&fromYear=1970&toYear=1979&size=2&offset=0") != std::string::npos,
              "getAlbumsByYear asks getAlbumList2 by year with size and offset");
    }
    {
        FakeTransport tx; FakeSettings cfg; cfg.s = basicSettings();
        tx.routes.push_back({"getAlbumList2.view",
            R"({"subsonic-response":{"status":"ok","albumList2":{"album":[{"id":"a9","name":"Z","year":2021}]}}})"});
        SubsonicCore core(tx, cfg);
        std::string err;
        auto albums = core.getAlbumsByYear(9999, 1, 1, err);
        check(err.empty() && albums.size() == 1 && tx.urls.size() == 1 &&
              tx.urls[0].find("fromYear=9999&toYear=1&size=1&offset=0") != std::string::npos,
              "a sized getAlbumsByYear is one request, reverse order kept as asked");
    }
}

struct ScanTransport : navidrome::IHttpTransport {
    std::vector<std::string> statusBodies;
    std::size_t next = 0;
    int sleeps = 0;
    bool failStart = false;

    navidrome::HttpResult getOnce(const std::string& url) override {
        navidrome::HttpResult r;
        if (url.find("startScan.view") != std::string::npos) {
            r.body = failStart
                ? R"({"subsonic-response":{"status":"failed","error":{"code":50,"message":"not admin"}}})"
                : R"({"subsonic-response":{"status":"ok","scanStatus":{"scanning":true,"count":0}}})";
            return r;
        }
        r.body = next < statusBodies.size() ? statusBodies[next++]
               : R"({"subsonic-response":{"status":"ok","scanStatus":{"scanning":false,"count":0}}})";
        return r;
    }
    void sleepMs(int) override { ++sleeps; }
    int  jitterMs() override { return 0; }
};

TEST_CASE(testRunLibraryScan) {
    {
        ScanTransport tx;
        tx.statusBodies = {
            R"({"subsonic-response":{"status":"ok","scanStatus":{"scanning":true,"count":10}}})",
            R"({"subsonic-response":{"status":"ok","scanStatus":{"scanning":false,"count":25}}})",
        };
        FakeSettings cfg; cfg.s = basicSettings();
        navidrome::SubsonicCore core(tx, cfg);
        std::vector<long long> progress;
        std::string err;
        auto done = core.runLibraryScan([&](const navidrome::ScanStatus& st) { progress.push_back(st.count); }, err);
        check(err.empty() && !done.scanning && done.count == 25,
              "runLibraryScan polls until the server stops scanning and returns the final count");
        check(progress.size() == 2 && progress[0] == 10 && progress[1] == 25 && tx.sleeps == 2,
              "every poll waits once and reports its progress");
    }
    {
        ScanTransport tx; tx.failStart = true;
        FakeSettings cfg; cfg.s = basicSettings();
        navidrome::SubsonicCore core(tx, cfg);
        std::string err;
        int calls = 0;
        core.runLibraryScan([&](const navidrome::ScanStatus&) { ++calls; }, err);
        check(!err.empty() && calls == 0 && tx.sleeps == 0, "a refused startScan reports the error without polling");
    }
    check(navidrome::scanProgressText(7) == "Scanning… 7 processed", "scan progress text");
    check(navidrome::scanCompleteText(9) == "Scan complete — 9 items", "scan complete text");
    check(navidrome::prefsVersionLine("1.2.3") == "Version: 1.2.3", "preferences version line");
    check(navidrome::scanFailedText("") == "Scan failed: unknown error", "scan failure without a message");
}

struct LibraryTransport : navidrome::IHttpTransport {
    std::mutex lock;
    std::vector<std::string> urls;
    int songs = 0;
    std::string lastScan = "2026-12-14T12:42:32Z";

    navidrome::HttpResult getOnce(const std::string& url) override {
        std::lock_guard<std::mutex> g(lock);
        urls.push_back(url);
        navidrome::HttpResult r;
        if (url.find("getScanStatus.view") != std::string::npos) {
            r.body = R"({"subsonic-response":{"status":"ok","scanStatus":{"scanning":false,"count":)" +
                     std::to_string(songs) + R"(,"lastScan":")" + lastScan + R"("}}})";
            return r;
        }
        const std::size_t at = url.find("songOffset=");
        const int offset = at == std::string::npos ? 0 : std::atoi(url.c_str() + at + 11);
        const std::size_t c = url.find("songCount=");
        const int count = c == std::string::npos ? 500 : std::atoi(url.c_str() + c + 10);
        std::string list;
        for (int i = offset; i < (std::min)(songs, offset + count); ++i)
            list += std::string(list.empty() ? "" : ",") + R"({"id":"s)" + std::to_string(i) + R"(","title":"T"})";
        r.body = R"({"subsonic-response":{"status":"ok","searchResult3":{"song":[)" + list + "]}}}";
        return r;
    }
    void sleepMs(int) override {}
    int  jitterMs() override { return 0; }
    int searches() {
        int n = 0;
        for (const auto& u : urls) n += u.find("search3.view") != std::string::npos;
        return n;
    }
};

TEST_CASE(testAllSongsParallelAndSnapshot) {
    {
        LibraryTransport tx; tx.songs = 11;
        FakeSettings cfg; cfg.s = basicSettings();
        navidrome::SubsonicCore core(tx, cfg);
        std::string err;
        auto songs = core.getAllSongs(err, 2, 11);
        check(err.empty() && songs.size() == 11 && songs.front().id == "s0" && songs.back().id == "s10",
              "pages fetched ahead in parallel come back complete and in order");
        check(tx.searches() == 6, "an exact count asks for each page once");
        LibraryTransport grown; grown.songs = 9;
        navidrome::SubsonicCore more(grown, cfg);
        err.clear();
        check(more.getAllSongs(err, 2, 4).size() == 9 && err.empty(),
              "a library larger than the count is still read to its end");
    }
    const auto file = (std::filesystem::temp_directory_path() / "foo_navidrome_song_snapshot_test.txt").string();
    std::error_code ec;
    std::filesystem::remove(file, ec);
    {
        LibraryTransport tx; tx.songs = 3;
        FakeSettings cfg; cfg.s = basicSettings();
        navidrome::SubsonicCore core(tx, cfg);
        std::string err;
        bool cached = true;
        auto first = core.getAllSongsCached(file, true, cached, err);
        check(err.empty() && first.size() == 3 && !cached && tx.searches() == 1, "the first listing asks the server");
        auto again = core.getAllSongsCached(file, true, cached, err);
        check(err.empty() && again.size() == 3 && cached && tx.searches() == 1,
              "a second listing is answered from the cache without a scan check");
        core.getAllSongsCached(file, false, cached, err);
        check(tx.searches() == 1, "a refresh with an unchanged scan reuses the cache without asking");
        tx.lastScan = "2026-12-15T00:00:00Z";
        tx.songs = 4;
        auto stale = core.getAllSongsCached(file, true, cached, err);
        check(cached && stale.size() == 3 && tx.searches() == 1,
              "the fast path serves the stale cache without a scan check");
        auto fresh = core.getAllSongsCached(file, false, cached, err);
        check(fresh.size() == 4 && tx.searches() == 2, "a refresh picks up a new scan");
        auto after = core.getAllSongsCached(file, true, cached, err);
        check(cached && after.size() == 4 && tx.searches() == 2, "the fast path then serves the refreshed cache");
        FakeSettings other; other.s = basicSettings(); other.s.username = "someone";
        navidrome::SubsonicCore otherCore(tx, other);
        otherCore.getAllSongsCached(file, true, cached, err);
        check(!cached, "another user never reads this user's snapshot");
    }
    {
        navidrome::SongSnapshot snap{ "k", "st", { "abc", std::string("d\ne") } };
        check(navidrome::writeSongSnapshot(file, snap), "a snapshot is written");
        navidrome::SongSnapshot back;
        check(navidrome::readSongSnapshot(file, back) && back.pages.size() == 2 && back.pages[1] == "d\ne" &&
              back.key == "k" && back.stamp == "st", "a snapshot reads back page by page");
        std::filesystem::resize_file(file, std::filesystem::file_size(file) - 1, ec);
        check(!navidrome::readSongSnapshot(file, back), "a truncated snapshot is refused");
    }
    std::filesystem::remove(file, ec);
}

TEST_CASE(testAllSongsMemoSharesCache) {
    const auto file = (std::filesystem::temp_directory_path() / "foo_navidrome_song_memo_test.txt").string();
    std::error_code ec;
    std::filesystem::remove(file, ec);
    LibraryTransport tx; tx.songs = 5;
    FakeSettings cfg; cfg.s = basicSettings();
    navidrome::SubsonicCore core(tx, cfg);
    std::string err;
    bool cached = false;
    core.getAllSongsCached(file, true, cached, err);
    const int afterLoad = tx.searches();
    auto memo = core.getAllSongsMemo(err);
    check(err.empty() && memo.size() == 5 && tx.searches() == afterLoad,
          "getAllSongsMemo reuses the in-memory library without a fetch");
    navidrome::SubsonicCore cold(tx, cfg);
    auto first = cold.getAllSongsMemo(err);
    check(err.empty() && first.size() == 5 && tx.searches() == afterLoad + 1,
          "getAllSongsMemo fetches once when nothing is cached");
    std::filesystem::remove(file, ec);
}
}
