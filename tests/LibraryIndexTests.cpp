#include "TestHarness.h"
#include "../src/core/LibraryIndex.h"

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace {

navidrome::Song librarySong(const std::string& id, const std::string& title, int track, int disc = 0) {
    navidrome::Song s;
    s.id = id;
    s.title = title;
    s.artist = "Track Artist";
    s.tags.albumArtist = "AC/DC";
    s.album = "Back in Black?";
    s.suffix = "flac";
    s.track = track;
    s.tags.discNumber = disc;
    return s;
}

std::string uriOf(const navidrome::Song& s) {
    navidrome::TrackURI t;
    t.id = s.id;
    t.title = s.title;
    return navidrome::buildTrackURI(t);
}

}

TEST_CASE(testLibraryRootPaths) {
    check(navidrome::libraryRoot("navidrome://host.local:4533") == "navidrome://host.local:4533/", "a bare host is the root");
    check(navidrome::libraryRoot("navidrome://host/AC_DC/Album/01. A.flac") == "navidrome://host/", "a nested path maps to its root");
    check(navidrome::libraryRoot("navidrome://track/abc").empty(), "a plain track URI has no library root");
    check(navidrome::libraryRoot("https://host/x").empty(), "another scheme has no library root");
    check(navidrome::isLibraryRoot("navidrome://host.local:4533"), "a bare host is a root");
    check(navidrome::isLibraryRoot("navidrome://host.local:4533/"), "a host with a slash is a root");
    check(!navidrome::isLibraryRoot("navidrome://host/AC_DC"), "an artist folder is not the root");
    check(!navidrome::isLibraryRoot("navidrome://track/abc"), "a plain track URI is not a root");
}

TEST_CASE(testLibraryTrackNames) {
    check(navidrome::libraryTrackFolder(librarySong("1", "Hells Bells", 1)) == "AC_DC/Back in Black_/",
          "the folder is album artist then album, sanitized");
    auto noAlbumArtist = librarySong("1", "x", 1);
    noAlbumArtist.tags.albumArtist.clear();
    noAlbumArtist.album.clear();
    check(navidrome::libraryTrackFolder(noAlbumArtist) == "Track Artist/Unknown Album/",
          "the track artist and a placeholder album fill the gaps");
    check(navidrome::libraryTrackFileName(librarySong("1", "Hells Bells", 1)) == "01. Hells Bells.flac",
          "the file is track number, title and suffix");
    check(navidrome::libraryTrackFileName(librarySong("1", "Shoot", 3, 2)) == "2-03. Shoot.flac",
          "a second disc prefixes the disc number");
    check(navidrome::libraryTrackFileName(librarySong("1", "Hells Bells", 1, 1), true) == "1-01. Hells Bells.flac",
          "the first disc of a multi-disc album prefixes its disc number too");
    check(navidrome::libraryTrackFileName(librarySong("1", "What?", 0)) == "What_.flac",
          "no track number leaves just the title, sanitized");
}

TEST_CASE(testLibraryServerPaths) {
    check(navidrome::libraryServerPath("AC/DC Fans/Back in Black/01.flac") == "AC/DC Fans/Back in Black/01.flac",
          "a relative server path is kept as is");
    check(navidrome::libraryServerPath("/media/music/album1/song1.flac") == "media/music/album1/song1.flac",
          "an absolute path loses its leading separator");
    check(navidrome::libraryServerPath("C:\\Music\\Album\\a?.flac") == "C_/Music/Album/a_.flac",
          "a Windows path turns into forward slashes with invalid characters replaced");
    check(navidrome::libraryServerPath("\\\\nas\\share//x/./../a.mp3") == "nas/share/x/a.mp3",
          "empty, '.' and '..' segments are dropped");
    check(navidrome::libraryServerPath("").empty() && navidrome::libraryServerPath("/./").empty(),
          "a path with no names is empty");
    check(navidrome::libraryPathStyleFromInt(1) == navidrome::LibraryPathStyle::Server
              && navidrome::libraryPathStyleFromInt(7) == navidrome::LibraryPathStyle::Tags,
          "an unknown stored style falls back to the tag layout");

    auto a = librarySong("id-a", "Hells Bells", 1, 2);
    a.path = "Artist/Album/2-01.Hells Bells.flac";
    auto b = librarySong("id-b", "Shoot", 2, 1);
    auto c = librarySong("id-c", "Same", 3);
    c.path = a.path;
    const std::string root = "navidrome://host/";
    const auto server = navidrome::libraryEntries(root, { { a, uriOf(a) }, { b, uriOf(b) }, { c, uriOf(c) } },
                                                  navidrome::LibraryPathStyle::Server);
    check(server.size() == 3 && server[0].first == "navidrome://host/Artist/Album/2-01.Hells Bells.flac",
          "the server path names the track");
    check(server[1].first == "navidrome://host/AC_DC/Back in Black_/1-02. Shoot.flac",
          "a song without a server path falls back to the tag layout");
    check(server[2].first == "navidrome://host/Artist/Album/2-01.Hells Bells (2).flac",
          "a clashing server path gets a counter");
    const auto tags = navidrome::libraryEntries(root, { { a, uriOf(a) } });
    check(tags[0].first == "navidrome://host/AC_DC/Back in Black_/2-01. Hells Bells.flac",
          "the default style ignores the server path");
}

TEST_CASE(testLibraryEntriesAndIndex) {
    const auto a = librarySong("id-a", "Hells Bells", 1);
    const auto b = librarySong("id-b", "Hells Bells", 1);
    const auto c = librarySong("id-c", "Shoot to Thrill", 2);
    const std::string root = "navidrome://host/";
    const auto entries = navidrome::libraryEntries(root, { { a, uriOf(a) }, { b, uriOf(b) }, { c, uriOf(c) }, { c, "" } });
    check(entries.size() == 3, "songs without a URI are skipped");
    check(entries[0].first == "navidrome://host/AC_DC/Back in Black_/01. Hells Bells.flac", "the first path is readable");
    check(entries[1].first == "navidrome://host/AC_DC/Back in Black_/01. Hells Bells (2).flac", "a clashing path gets a counter");

    const auto d1 = librarySong("id-d1", "Rock and Roll Ain't Noise Pollution", 10, 1);
    const auto d2 = librarySong("id-d2", "Shoot to Thrill", 2, 2);
    const auto multi = navidrome::libraryEntries(root, { { d1, uriOf(d1) }, { d2, uriOf(d2) } });
    check(multi[0].first == "navidrome://host/AC_DC/Back in Black_/1-10. Rock and Roll Ain't Noise Pollution.flac",
          "disc 1 of a multi-disc album carries its disc number");
    check(multi[1].first == "navidrome://host/AC_DC/Back in Black_/2-02. Shoot to Thrill.flac", "disc 2 keeps its prefix");

    const auto dir = std::filesystem::temp_directory_path() / "foo_navidrome_library_index_tests";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const std::string file = (dir / "library.tsv").string();

    navidrome::LibraryIndex index;
    index.setFile(file);
    index.replace({ { "navidrome://other/X/Y/01. Z.mp3", uriOf(a) } });
    index.replace(entries);
    check(index.kind("navidrome://other/X") == navidrome::LibraryIndex::Kind::None, "a new scan drops the previous root");
    check(index.trackURI(entries[2].first) == uriOf(c), "a path resolves to its track URI");
    check(index.kind(entries[0].first) == navidrome::LibraryIndex::Kind::Track, "a track path is a track");
    check(index.kind("navidrome://host/AC_DC") == navidrome::LibraryIndex::Kind::Folder, "an artist path is a folder");
    check(index.kind("navidrome://host/AC_DC/Back in Black_/") == navidrome::LibraryIndex::Kind::Folder, "an album path with a slash is a folder");
    check(index.kind("navidrome://host/AC") == navidrome::LibraryIndex::Kind::None, "a name prefix is not a folder");

    const auto top = index.children(root);
    check(top.size() == 1 && top[0].first == "navidrome://host/AC_DC" && top[0].second, "the root lists one artist folder");
    const auto album = index.children("navidrome://host/AC_DC/Back in Black_");
    check(album.size() == 3 && !album[0].second, "the album lists its three tracks");

    navidrome::LibraryIndex reloaded;
    reloaded.setFile(file);
    check(reloaded.size() == 3, "the index survives a reload from disk");
    check(reloaded.trackURI(entries[1].first) == uriOf(b), "a reloaded path still resolves");

    reloaded.replace({ entries[0] });
    check(reloaded.size() == 1, "a new scan replaces every old track");

    navidrome::LibraryIndex unset;
    check(unset.trackURI(entries[0].first).empty(), "an index without a file resolves nothing");
    unset.setFile(file);
    check(unset.trackURI(entries[0].first) == uriOf(a), "setting the file later still loads it");
    std::filesystem::remove_all(dir);
}

TEST_CASE(testTrackPathResolverHook) {
    struct Reset { ~Reset() { navidrome::trackPathResolver() = nullptr; } } reset;
    check(navidrome::plainTrackURI("navidrome://host/A/B/01. C.flac").empty(), "without a resolver a library path is unknown");
    navidrome::trackPathResolver() = [](const std::string& p) {
        return p == "navidrome://host/A/B/01. C.flac" ? std::string("navidrome://track/xyz?title=C&coverArt=al-1") : std::string();
    };
    check(navidrome::trackIdFromURI("navidrome://host/A/B/01. C.flac") == "xyz", "a library path resolves to its id");
    check(navidrome::parseTrackURI("navidrome://host/A/B/01. C.flac").title == "C", "a library path parses its metadata");
    check(navidrome::queryParamFromURI("navidrome://host/A/B/01. C.flac", "title") == "C", "query params come from the resolved URI");
    check(navidrome::resolveArtId("navidrome://host/A/B/01. C.flac") == "al-1", "the art id comes from the resolved URI");
    check(navidrome::isNavidromeTrackPath("navidrome://host/A/B/01. C.flac"), "a resolved library path is a track");
    check(!navidrome::isNavidromeTrackPath("navidrome://host/A/B"), "an unresolved library path is not a track");
    check(navidrome::trackIdFromURI("navidrome://track/abc") == "abc", "a plain track URI skips the resolver");
}
