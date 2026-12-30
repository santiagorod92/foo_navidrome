#include "TestHarness.h"
#include "../src/core/NavidromeBrowserModel.h"

#include <cstdlib>
#include <string>
#include <vector>

namespace {

TEST_CASE(testHiddenCategories) {
    using navidrome::BrowserNode;

    check(navidrome::browserCategories().size() == 13, "category table lists all 13 root categories");
    check(navidrome::parseHiddenCategories("").empty(), "empty csv hides nothing");

    auto h = navidrome::parseHiddenCategories(" radio,podcasts,,bogus,radio , starred");
    check(h.size() == 3 && h[0] == BrowserNode::CatRadio && h[1] == BrowserNode::CatPodcasts &&
          h[2] == BrowserNode::CatStarred,
          "parse trims, skips unknown/empty keys and de-dupes, keeping csv order");
    check(navidrome::joinHiddenCategories(h) == "starred,radio,podcasts",
          "join writes keys in canonical category order");
    check(navidrome::parseHiddenCategories(navidrome::joinHiddenCategories(h)) ==
              navidrome::CategoryKindList({ BrowserNode::CatStarred, BrowserNode::CatRadio,
                                            BrowserNode::CatPodcasts }),
          "join/parse round-trips");
    check(navidrome::joinHiddenCategories({}).empty(), "nothing hidden joins to an empty string");

    bool keysUnique = true;
    const auto& cats = navidrome::browserCategories();
    for (size_t i = 0; i < cats.size(); ++i)
        for (size_t j = i + 1; j < cats.size(); ++j)
            if (std::string(cats[i].key) == cats[j].key || cats[i].kind == cats[j].kind)
                keysUnique = false;
    check(keysUnique, "category keys and kinds are unique");

    auto nodes = navidrome::buildCategoryNodes({ BrowserNode::CatAllSongs, BrowserNode::CatNowPlaying });
    check(nodes.size() == 11 && nodes.front()->category == BrowserNode::CatStarred &&
          nodes.back()->category == BrowserNode::CatPodcasts,
          "buildCategoryNodes drops hidden kinds and keeps the rest in order");
}

TEST_CASE(testBrowserPathRestore) {
    using navidrome::BrowserNode;
    BrowserNode artist;
    artist.type = BrowserNode::Artist;
    artist.id = "ar/1";
    BrowserNode top;
    top.type = BrowserNode::Category;
    top.category = BrowserNode::CatArtistTopSongs;
    BrowserNode similar = top;
    similar.category = BrowserNode::CatArtistSimilarArtists;
    check(navidrome::browserNodeKey(top) != navidrome::browserNodeKey(similar),
          "categories without an id are told apart by their kind");
    BrowserNode album;
    album.type = BrowserNode::Album;
    album.id = "al 2";
    album.category = BrowserNode::CatGenres;
    BrowserNode sameAlbum = album;
    sameAlbum.category = BrowserNode::CatStarred;
    check(navidrome::browserNodeKey(album) == navidrome::browserNodeKey(sameAlbum),
          "a non-category node's key ignores the unused category field");
    const std::vector<std::string> keys = { navidrome::browserNodeKey(artist), navidrome::browserNodeKey(album) };
    const std::string saved = navidrome::joinBrowserPath(keys);
    check(saved.find("ar/1") == std::string::npos, "ids are encoded so a '/' in one can't split the path");
    check(navidrome::splitBrowserPath(saved) == keys, "a saved path splits back into its keys");
    check(navidrome::splitBrowserPath("").empty(), "an empty setting restores nothing");

    navidrome::BrowserPathRestore restore;
    check(!restore.active(), "nothing to restore before start");
    restore.start(saved);
    check(restore.active() && restore.nextKey() == keys[0], "the walk starts at the root key");
    check(!restore.advance() && restore.nextKey() == keys[1], "one level down");
    check(restore.advance() && !restore.active(), "the walk ends at the saved node");
    restore.start(saved);
    restore.cancel();
    check(!restore.active(), "cancel stops the walk");
    check(!navidrome::browserNodeRestorable(BrowserNode::Loading) &&
              !navidrome::browserNodeRestorable(BrowserNode::Error) &&
              navidrome::browserNodeRestorable(BrowserNode::Song),
          "loading and error rows are never saved");
}

TEST_CASE(testTrackDragLines) {
    navidrome::Song a;
    a.id = "s1";
    a.title = "One";
    navidrome::Song b;
    b.id = "s2";
    b.title = "Two";
    auto radio = std::make_shared<navidrome::BrowserNode>();
    radio->type = navidrome::BrowserNode::Radio;
    radio->id = "r1";
    const std::string lines = navidrome::trackDragLines(
        { navidrome::makeSongNode(a), radio, navidrome::makeSongNode(b) });
    const auto nl = lines.find('\n');
    check(nl != std::string::npos && lines.find('\n', nl + 1) == std::string::npos,
          "one line per song, radio stations left out");
    check(lines.rfind("0\tnavidrome://track/s1", 0) == 0, "each line is subsong, tab, track URI");
    check(lines.find("0\tnavidrome://track/s2", nl) == nl + 1, "songs keep their order");
    check(navidrome::trackDragLines({}).empty(), "nothing selected, nothing written");
}

TEST_CASE(testChildLoadRetry) {
    using navidrome::BrowserNode;
    auto album = std::make_shared<BrowserNode>();
    album->type = BrowserNode::Album;
    album->childrenLoaded = true;
    album->children = { navidrome::childLoadErrorNode("HTTP 502") };
    check(album->children.front()->type == BrowserNode::Error, "a failed load leaves one error row");
    check(album->children.front()->displayName.find("HTTP 502") != std::string::npos,
          "the error row quotes the server error");
    check(navidrome::childrenFailed(*album), "a node whose only child is an error row failed");
    navidrome::resetChildrenForRetry(*album);
    check(!album->childrenLoaded && album->children.empty() && !album->isLoading,
          "a retry clears the children so the next expand fetches again");
    check(!navidrome::childrenFailed(*album), "a reset node is no longer failed");
    album->childrenLoaded = true;
    album->children = { navidrome::makeSongNode(navidrome::Song{}) };
    check(!navidrome::childrenFailed(*album), "loaded songs are not a failure");
}

TEST_CASE(testDecadeHelpers) {
    using navidrome::BrowserNode;
    using V = std::vector<int>;

    check(navidrome::decadeStarts(1968, 2024) == V({ 2020, 2010, 2000, 1990, 1980, 1970, 1960 }),
          "decades run newest first and cover both ends");
    check(navidrome::decadeStarts(2024, 1968) == navidrome::decadeStarts(1968, 2024),
          "the two ends can come in either order");
    check(navidrome::decadeStarts(1970, 1979) == V({ 1970 }), "one decade when both ends share it");
    check(navidrome::decadeStarts(0, 2024).empty() && navidrome::decadeStarts(1990, 0).empty(),
          "an unknown year (0) gives no decades");

    auto d = navidrome::makeDecadeNode(1980);
    check(d->type == BrowserNode::Category && d->category == BrowserNode::CatDecade &&
          d->id == "1980" && d->displayName == "1980s" && !navidrome::isLeaf(*d),
          "a decade node is an expandable category keyed by its first year");

    navidrome::Album a; a.id = "al1"; a.name = "Highway to Hell"; a.artist = "AC/DC"; a.year = 1979;
    auto n = navidrome::makeCrossArtistAlbumNode(a);
    check(n->type == BrowserNode::Album && n->id == "al1" &&
          n->displayName == "AC/DC \u2014 Highway to Hell" && n->subtitle.empty() && n->infoText == "1979",
          "a decade album row names the artist and shows the year");
    check(navidrome::singleColumnLabel(*n, nullptr) == "AC/DC \u2014 Highway to Hell  1979",
          "the single-column (Windows) label carries artist, album and year");
    navidrome::Album noYear; noYear.id = "al2"; noYear.name = "Untitled";
    auto u = navidrome::makeCrossArtistAlbumNode(noYear);
    check(u->displayName == "Untitled" && u->infoText.empty(), "no artist and no year leave the name alone");

    std::vector<navidrome::Album> al(4);
    al[0].name = "Powerage"; al[0].artist = "AC/DC"; al[0].year = 1978;
    al[1].name = "Wish You Were Here"; al[1].artist = "Pink Floyd"; al[1].year = 1975;
    al[2].name = "Let There Be Rock"; al[2].artist = "ac/dc"; al[2].year = 1977;
    al[3].name = "Animals"; al[3].artist = "Pink Floyd"; al[3].year = 1977;
    navidrome::sortDecadeAlbums(al);
    check(al[0].name == "Let There Be Rock" && al[1].name == "Powerage" &&
          al[2].name == "Wish You Were Here" && al[3].name == "Animals",
          "decade albums sort by artist (case-insensitive), then year");

    std::vector<navidrome::Song> so(6);
    so[0].id = "b2"; so[0].artist = "Pink Floyd"; so[0].album = "Animals"; so[0].albumId = "an"; so[0].year = 1977; so[0].track = 2;
    so[1].id = "a1"; so[1].artist = "AC/DC"; so[1].album = "Powerage"; so[1].albumId = "pw"; so[1].year = 1978; so[1].track = 1;
    so[2].id = "b1"; so[2].artist = "Pink Floyd"; so[2].album = "Animals"; so[2].albumId = "an"; so[2].year = 1977; so[2].track = 1;
    so[3].id = "d2t1"; so[3].artist = "Guest"; so[3].tags.albumArtist = "ac/dc"; so[3].album = "Live"; so[3].albumId = "lv";
    so[3].year = 1992; so[3].tags.discNumber = 2; so[3].track = 1;
    so[4].id = "d1t9"; so[4].artist = "AC/DC"; so[4].album = "Live"; so[4].albumId = "lv"; so[4].year = 1992;
    so[4].tags.discNumber = 1; so[4].track = 9;
    so[5].id = "a0"; so[5].artist = "AC/DC"; so[5].album = "Let There Be Rock"; so[5].albumId = "lt"; so[5].year = 1977; so[5].track = 3;
    navidrome::sortAllSongs(so);
    check(so[0].id == "a0" && so[1].id == "a1" && so[2].id == "d1t9" && so[3].id == "d2t1" &&
          so[4].id == "b1" && so[5].id == "b2",
          "All Songs sort by album artist, year, album, disc and track");

    const std::vector<std::string> keys = { "item10", "item9", "Item9", "item10" };
    const std::vector<std::string> unique = navidrome::uniqueKeys(keys);
    check(unique == std::vector<std::string>({ "Item9", "item10", "item9" }), "uniqueKeys sorts and drops repeats");
    auto num = [&](size_t i) { return std::atoi(unique[i].c_str() + 4); };
    check(navidrome::collationRanksBy(keys, unique, [&](size_t a, size_t b) { return num(a) - num(b); }) ==
              std::vector<int>({ 1, 0, 0, 1 }),
          "the platform compare orders the keys, and keys it calls equal share a rank");
    check(navidrome::foldedRanks({ "b", "A", "a", "C" }) == std::vector<int>({ 1, 0, 0, 2 }),
          "without a platform collation, keys sort case-insensitively");
    navidrome::setCollationRanks([](const std::vector<std::string>& k) {
        std::vector<int> r(k.size());
        for (size_t i = 0; i < k.size(); ++i) r[i] = k[i] == "Zebra" ? 0 : 1;
        return r;
    });
    std::vector<navidrome::Album> zs(2);
    zs[0].name = "One"; zs[0].artist = "apple"; zs[1].name = "Two"; zs[1].artist = "Zebra";
    navidrome::sortDecadeAlbums(zs);
    check(zs[0].artist == "Zebra", "the installed collation decides the order");
    navidrome::setCollationRanks(nullptr);
}

TEST_CASE(testBrowserModel) {
    using navidrome::BrowserNode;

    auto cats = navidrome::buildCategoryNodes();
    check(cats.size() == 13, "buildCategoryNodes returns All Songs + the 12 smart lists");
    const BrowserNode::CategoryKind expectedOrder[] = {
        BrowserNode::CatAllSongs, BrowserNode::CatStarred, BrowserNode::CatRecentlyAdded,
        BrowserNode::CatMostPlayed, BrowserNode::CatRecentlyPlayed,
        BrowserNode::CatRandom, BrowserNode::CatDecades, BrowserNode::CatGenres,
        BrowserNode::CatPlaylists, BrowserNode::CatBookmarks,
        BrowserNode::CatRadio, BrowserNode::CatPodcasts,
        BrowserNode::CatNowPlaying,
    };
    bool orderOk = cats.size() == 13;
    for (size_t i = 0; i < cats.size() && orderOk; ++i)
        orderOk = cats[i]->type == BrowserNode::Category &&
                  cats[i]->category == expectedOrder[i] &&
                  !cats[i]->displayName.empty();
    check(orderOk, "category nodes are in canonical order with non-empty titles");
    check(cats[0]->displayName == "All Songs", "All Songs heads the category list");
    check(cats[1]->displayName == "\xE2\x98\x85 Starred", "Starred keeps its icon prefix");
    check(cats[9]->category == BrowserNode::CatBookmarks &&
          cats[9]->displayName == "Bookmarks",
          "Bookmarks sits between Playlists and Radio");

    check(navidrome::albumListTypeForCategory(BrowserNode::CatRecentlyAdded) ==
          navidrome::AlbumListType::Newest, "RecentlyAdded -> Newest");
    check(navidrome::albumListTypeForCategory(BrowserNode::CatMostPlayed) ==
          navidrome::AlbumListType::Frequent, "MostPlayed -> Frequent");
    check(navidrome::albumListTypeForCategory(BrowserNode::CatRecentlyPlayed) ==
          navidrome::AlbumListType::Recent, "RecentlyPlayed -> Recent");
    check(navidrome::albumListTypeForCategory(BrowserNode::CatRandom) ==
          navidrome::AlbumListType::Random, "Random -> Random");

    navidrome::Song s;
    s.id = "s1"; s.title = "Song"; s.artist = "A"; s.album = "Alb";
    s.albumId = "alb1"; s.suffix = "flac"; s.track = 4; s.year = 2001;
    s.duration = 183.0; s.starred = true; s.rating = 3;
    auto sn = navidrome::makeSongNode(s, 42000.0);
    check(sn->type == BrowserNode::Song && sn->id == "s1" && sn->album == "Alb" &&
          sn->albumId == "alb1" && sn->suffix == "flac" && sn->track == 4 &&
          sn->rating == 3 && sn->starred && sn->bookmarkPositionMs == 42000.0 &&
          sn->childrenLoaded,
          "makeSongNode copies every field and marks the node a loaded leaf");

    navidrome::Album a; a.id = "al1"; a.name = "Album"; a.artist = "Artist";
    a.coverArtId = "c1"; a.starred = true;
    auto an = navidrome::makeAlbumNode(a);
    check(an->type == BrowserNode::Album && an->id == "al1" &&
          an->subtitle == "Artist" && an->coverArtId == "c1" && an->starred &&
          !an->childrenLoaded,
          "makeAlbumNode maps id/name/artist/cover/starred and stays expandable");

    navidrome::Artist ar; ar.id = "ar1"; ar.name = "The Artist"; ar.starred = false;
    auto arn = navidrome::makeArtistNode(ar);
    check(arn->type == BrowserNode::Artist && arn->id == "ar1" &&
          arn->displayName == "The Artist", "makeArtistNode maps id/name");

    navidrome::Playlist p; p.id = "p1"; p.name = "Mix"; p.songCount = 1;
    check(navidrome::makePlaylistNode(p)->subtitle == "1 track",
          "playlist subtitle is singular for one track");
    p.songCount = 12;
    check(navidrome::makePlaylistNode(p)->subtitle == "12 tracks",
          "playlist subtitle is plural otherwise");

    navidrome::Genre g; g.name = "Jazz"; g.songCount = 7;
    auto gn = navidrome::makeGenreNode(g);
    check(gn->id == "Jazz" && gn->displayName == "Jazz" && gn->subtitle == "7 tracks",
          "genre node keys id off the name (no genre id in Subsonic)");

    navidrome::RadioStation rs; rs.id = "r1"; rs.name = "SomaFM";
    rs.homePageUrl = "https://somafm.com";
    auto rn = navidrome::makeRadioNode(rs);
    check(rn->type == BrowserNode::Radio && rn->subtitle == "https://somafm.com" &&
          rn->childrenLoaded, "radio node is a loaded leaf carrying the home URL");

    auto ln = navidrome::makeLibraryNode("2", "Podcasts");
    check(ln->type == BrowserNode::Library && ln->id == "2" &&
          ln->displayName == "Podcasts", "library node carries folder id + name");

    check(navidrome::isLeaf(*sn) && navidrome::isLeaf(*rn) &&
          !navidrome::isLeaf(*an) && !navidrome::isLeaf(*arn),
          "isLeaf: songs/radio are leaves, artists/albums expand");
    check(navidrome::isAllSongsNode(*cats[0]) && navidrome::isLeaf(*cats[0]) &&
          !navidrome::isLeaf(*cats[1]),
          "All Songs is an enqueue-only leaf; the other categories still expand");

    navidrome::NodeDisplay d = navidrome::nodeDisplay(*sn);
    check(d.name == "\xE2\x98\x85 4. Song",
          "song row: track-number prefix then favorite marker");
    check(d.ratingStars == "\xE2\x98\x85\xE2\x98\x85\xE2\x98\x85",
          "rating renders as N stars, separate from the name");
    check(d.durationText == "3:03", "duration formats as M:SS");
    check(d.bookmarkText.rfind("\xE2\x8F\xB1", 0) == 0 &&
          d.bookmarkText.find("0:42") != std::string::npos,
          "bookmark position renders as a clock glyph + M:SS");

    BrowserNode albumParent; albumParent.type = BrowserNode::Album;
    check(navidrome::singleColumnLabel(*sn, &albumParent) ==
          "\xE2\x98\x85 4. Song  \xE2\x98\x85\xE2\x98\x85\xE2\x98\x85  " + d.bookmarkText,
          "singleColumnLabel joins name + rating + bookmark with two spaces");
    check(navidrome::nodeDisplay(*cats[1]).name == "\xE2\x98\x85 Starred",
          "a starred-looking category title is not double-prefixed");

    navidrome::Song plain; plain.id = "s2"; plain.title = "Plain";
    auto pn = navidrome::makeSongNode(plain);
    navidrome::NodeDisplay pd = navidrome::nodeDisplay(*pn);
    check(pd.name == "Plain" && pd.ratingStars.empty() && pd.bookmarkText.empty() &&
          pd.durationText.empty(),
          "an unrated, unbookmarked, zero-length song shows just its title");
    check(navidrome::singleColumnLabel(*pn, nullptr) == "Plain",
          "singleColumnLabel adds nothing when there are no markers");

    pn->offline = true;
    check(navidrome::nodeDisplay(*pn).name == "\xE2\xA4\x93 Plain",
          "an offline song row is prefixed with the offline-copy glyph");
    navidrome::Album offlineAlbum; offlineAlbum.id = "al1"; offlineAlbum.name = "Al";
    auto offlineAlbumNode = navidrome::makeAlbumNode(offlineAlbum);
    offlineAlbumNode->offline = true;
    check(navidrome::nodeDisplay(*offlineAlbumNode).name == "Al",
          "the offline glyph is only applied to song rows, not albums");

    navidrome::PodcastEpisode pendingEp;
    pendingEp.id = "ep1"; pendingEp.streamId = "s10"; pendingEp.title = "Pending";
    pendingEp.status = "downloading";
    auto pendingNode = navidrome::makePodcastEpisodeNode(pendingEp);
    check(pendingNode->id.empty(),
          "a not-yet-downloaded episode gets no id -> automatically unplayable");
    check(navidrome::nodeDisplay(*pendingNode).infoText == "downloading",
          "an undownloaded episode's status shows as infoText");

    navidrome::PodcastEpisode doneEp;
    doneEp.id = "ep2"; doneEp.streamId = "s11"; doneEp.title = "Done"; doneEp.status = "completed";
    auto doneNode = navidrome::makePodcastEpisodeNode(doneEp);
    check(doneNode->id == "s11" && navidrome::nodeDisplay(*doneNode).infoText.empty(),
          "a completed episode's id is its streamId, with no status annotation");

    navidrome::BrowserNode nowPlaying;
    nowPlaying.type = BrowserNode::Song;
    nowPlaying.infoText = "alice \xC2\xB7 3m ago";
    check(navidrome::singleColumnLabel(nowPlaying, nullptr) == "  alice \xC2\xB7 3m ago",
          "singleColumnLabel appends infoText (Now Playing's user/time annotation)");

    navidrome::Song cs; cs.id = "c1"; cs.title = "Thunderstruck"; cs.artist = "AC/DC"; cs.track = 1;
    auto csn = navidrome::makeSongNode(cs);
    BrowserNode playlistParent; playlistParent.type = BrowserNode::Playlist;
    BrowserNode topSongs; topSongs.type = BrowserNode::Category; topSongs.category = BrowserNode::CatArtistTopSongs;
    BrowserNode starred; starred.type = BrowserNode::Category; starred.category = BrowserNode::CatStarred;
    check(navidrome::singleColumnLabel(*csn, &playlistParent) == "1. Thunderstruck \u2014 AC/DC" &&
          navidrome::singleColumnLabel(*csn, &starred) == "1. Thunderstruck \u2014 AC/DC" &&
          navidrome::singleColumnLabel(*csn, nullptr) == "1. Thunderstruck \u2014 AC/DC",
          "a song row in a mixed list (playlist, Starred, search) names its artist");
    check(navidrome::singleColumnLabel(*csn, &albumParent) == "1. Thunderstruck" &&
          navidrome::singleColumnLabel(*csn, &topSongs) == "1. Thunderstruck",
          "a song row under its album or its artist's Top Songs leaves the artist out");
    check(csn->displayName == "Thunderstruck", "the artist never reaches the song's playlist title");
}
}
