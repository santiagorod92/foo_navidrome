#include "NavidromeBrowserModel.h"
#include "NavidromePlaylistSync.h"

#include <atomic>
#include <cctype>
#include <cstdlib>
#include <unordered_set>

namespace navidrome {

namespace {
std::atomic<CollationRanks> g_collationRanks{ nullptr };
}

std::vector<std::string> uniqueKeys(const std::vector<std::string>& keys) {
    std::vector<std::string> u(keys);
    std::sort(u.begin(), u.end());
    u.erase(std::unique(u.begin(), u.end()), u.end());
    return u;
}

std::vector<int> collationRanksBy(const std::vector<std::string>& keys, const std::vector<std::string>& unique,
                                  const std::function<int(size_t, size_t)>& cmp) {
    std::vector<size_t> order(unique.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        const int c = cmp(a, b);
        return c != 0 ? c < 0 : a < b;
    });
    std::vector<int> rankOf(unique.size());
    int rank = 0;
    for (size_t i = 0; i < order.size(); ++i) {
        if (i && cmp(order[i - 1], order[i]) != 0) ++rank;
        rankOf[order[i]] = rank;
    }
    std::vector<int> ranks(keys.size());
    for (size_t i = 0; i < keys.size(); ++i)
        ranks[i] = rankOf[std::lower_bound(unique.begin(), unique.end(), keys[i]) - unique.begin()];
    return ranks;
}

std::vector<int> foldedRanks(const std::vector<std::string>& keys) {
    const std::vector<std::string> unique = uniqueKeys(keys);
    std::vector<std::string> folded(unique);
    for (auto& k : folded)
        for (auto& c : k) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return collationRanksBy(keys, unique, [&](size_t a, size_t b) { return folded[a].compare(folded[b]); });
}

void setCollationRanks(CollationRanks ranks) { g_collationRanks.store(ranks); }

std::vector<int> collationRanks(const std::vector<std::string>& keys) {
    const CollationRanks ranks = g_collationRanks.load();
    return ranks ? ranks(keys) : foldedRanks(keys);
}

void syncBrowserNodesToPlaylists(const std::vector<BrowserNodePtr>& nodes, bool withPlays) {
    std::vector<RatingUpdate> updates;
    std::function<void(const std::vector<BrowserNodePtr>&)> walk =
        [&](const std::vector<BrowserNodePtr>& list) {
            for (const auto& n : list) {
                if (!n) continue;
                if (n->childrenLoaded) walk(n->children);
                if (n->type != BrowserNode::Song || n->id.empty()) continue;
                RatingUpdate u;
                u.songId  = n->id;
                u.rating  = n->rating;
                u.starred = n->starred;
                if (withPlays && n->plays.known) u.plays = n->plays;
                updates.push_back(std::move(u));
            }
        };
    walk(nodes);
    syncRatingsToPlaylists(std::move(updates));
}

namespace {

BrowserNodePtr makeLibraryArtistNode(const Artist& a, const std::string& libraryId) {
    auto n = makeArtistNode(a);
    n->libraryId = libraryId;
    return n;
}
}

std::vector<BrowserNodePtr> buildRootNodes(IBrowserClient& client, std::string& outError) {
    outError.clear();
    std::vector<BrowserNodePtr> out;
    const auto hidden = client.hiddenCategories();

    auto groupIds = client.groupingLibraryIds();
    if (groupIds.size() >= 2) {
        auto folders = client.musicFolders();
        for (auto& n : buildCategoryNodes(hidden)) out.push_back(n);
        for (const auto& id : groupIds) {
            std::string name = id;
            for (const auto& f : folders)
                if (f.id == id) { name = f.name; break; }
            out.push_back(makeLibraryNode(id, name));
        }
        return out;
    }

    auto artists = client.getArtists(outError);
    if (outError.empty())
        for (auto& n : buildCategoryNodes(hidden)) out.push_back(n);
    for (const auto& a : artists)
        out.push_back(makeArtistNode(a));
    return out;
}

std::vector<BrowserNodePtr> fetchChildren(IBrowserClient& client,
                                          const BrowserNode& node,
                                          std::string& outError) {
    outError.clear();
    std::vector<BrowserNodePtr> out;

    auto addSong = [&out](const Song& s, double bookmarkPositionMs = 0.0) {
        out.push_back(makeSongNode(s, bookmarkPositionMs));
    };

    switch (node.type) {
        case BrowserNode::Library:
            for (const auto& a : client.getArtistsForLibrary(node.id, outError))
                out.push_back(makeLibraryArtistNode(a, node.id));
            break;
        case BrowserNode::Artist:
            out.push_back(makeArtistSubNode(BrowserNode::CatArtistTopSongs, N_("Top Songs"),
                                            node.id, node.displayName));
            out.push_back(makeArtistSubNode(BrowserNode::CatArtistSimilarArtists, N_("Similar Artists"),
                                            node.id, node.displayName));
            for (const auto& a : client.getAlbumsForArtist(node.id, node.libraryId, outError))
                out.push_back(makeAlbumNode(a));
            break;
        case BrowserNode::Album:
            for (const auto& s : client.getSongsForAlbum(node.id, outError)) addSong(s);
            break;
        case BrowserNode::Playlist:
            for (const auto& s : client.getPlaylistSongs(node.id, outError)) addSong(s);
            break;
        case BrowserNode::Genre:
            for (const auto& s : client.getSongsForGenre(node.id, 500, outError)) addSong(s);
            break;
        case BrowserNode::PodcastChannel:
            for (const auto& e : client.getPodcastEpisodes(node.id, outError))
                out.push_back(makePodcastEpisodeNode(e));
            break;
        case BrowserNode::Category:
            switch (node.category) {
                case BrowserNode::CatStarred:
                    for (const auto& s : client.getStarredSongs(outError)) addSong(s);
                    break;
                case BrowserNode::CatGenres:
                    for (const auto& g : client.getGenres(outError))
                        out.push_back(makeGenreNode(g));
                    break;
                case BrowserNode::CatPlaylists:
                    for (const auto& p : client.getPlaylists(outError))
                        out.push_back(makePlaylistNode(p));
                    break;
                case BrowserNode::CatBookmarks:
                    for (const auto& b : client.getBookmarks(outError))
                        addSong(b.song, b.positionMs);
                    break;
                case BrowserNode::CatRadio:
                    for (const auto& s : client.getRadioStations(outError))
                        out.push_back(makeRadioNode(s));
                    break;
                case BrowserNode::CatPodcasts:
                    for (const auto& c : client.getPodcastChannels(outError))
                        out.push_back(makePodcastChannelNode(c));
                    break;
                case BrowserNode::CatNowPlaying:
                    for (const auto& e : client.getNowPlaying(outError)) {
                        auto n = makeSongNode(e.song);
                        n->infoText = e.username + " · " + std::to_string(e.minutesAgo) + "m ago";
                        out.push_back(n);
                    }
                    break;
                case BrowserNode::CatArtistTopSongs:
                    for (const auto& s : client.getTopSongs(node.subtitle, 50, outError)) addSong(s);
                    break;
                case BrowserNode::CatAllSongs: {
                    auto songs = client.getAllSongs(outError);
                    sortAllSongs(songs);
                    for (const auto& s : songs) addSong(s);
                    break;
                }
                case BrowserNode::CatDecades: {
                    auto ends = client.getAlbumsByYear(1, 9999, 1, outError);
                    if (!outError.empty()) break;
                    auto newest = client.getAlbumsByYear(9999, 1, 1, outError);
                    if (!outError.empty()) break;
                    ends.insert(ends.end(), newest.begin(), newest.end());
                    int lo = 0, hi = 0;
                    for (const auto& a : ends) {
                        if (a.year <= 0) continue;
                        if (lo == 0 || a.year < lo) lo = a.year;
                        if (a.year > hi) hi = a.year;
                    }
                    for (int d : decadeStarts(lo, hi)) out.push_back(makeDecadeNode(d));
                    break;
                }
                case BrowserNode::CatDecade: {
                    const int start = std::atoi(node.id.c_str());
                    if (start <= 0) break;
                    auto albums = client.getAlbumsByYear(start, start + 9, 0, outError);
                    sortDecadeAlbums(albums);
                    for (const auto& a : albums) out.push_back(makeCrossArtistAlbumNode(a));
                    break;
                }
                case BrowserNode::CatArtistSimilarArtists: {
                    auto info = client.getArtistInfo(node.id, outError);
                    for (const auto& a : info.similarArtists) out.push_back(makeArtistNode(a));
                    break;
                }
                default:
                    for (const auto& a : client.getAlbumList(
                            albumListTypeForCategory(node.category), 100, outError))
                        out.push_back(makeCrossArtistAlbumNode(a));
                    break;
            }
            break;
        default:
            break;
    }

    if (!outError.empty()) out.clear();
    else                   syncBrowserNodesToPlaylists(out);
    return out;
}

namespace {

bool isArtistSubCategory(const BrowserNodePtr& n) {
    return n->type == BrowserNode::Category &&
           (n->category == BrowserNode::CatArtistTopSongs ||
            n->category == BrowserNode::CatArtistSimilarArtists);
}
}

void collectSongsDeep(IBrowserClient& client, const BrowserNodePtr& node,
                      std::vector<BrowserNodePtr>& out, std::string* error) {
    if (!node) return;
    if (node->type == BrowserNode::Song || node->type == BrowserNode::Radio) {
        out.push_back(node);
        return;
    }
    if (node->type == BrowserNode::Loading || node->type == BrowserNode::Error) return;

    if (node->childrenLoaded && !node->children.empty()) {
        for (const auto& c : node->children)
            if (!isArtistSubCategory(c)) collectSongsDeep(client, c, out, error);
        return;
    }

    std::string err;
    auto children = fetchChildren(client, *node, err);
    if (!err.empty() && error && error->empty()) *error = err;
    for (const auto& c : children)
        if (!isArtistSubCategory(c)) collectSongsDeep(client, c, out, error);
}

std::vector<BrowserNodePtr> collectSelectionSongs(IBrowserClient& client,
                                                  const std::vector<BrowserNodePtr>& nodes,
                                                  std::string* error) {
    std::vector<BrowserNodePtr> out;
    std::unordered_set<std::string> fromEarlierNodes;
    for (const auto& n : nodes) {
        std::vector<BrowserNodePtr> part;
        collectSongsDeep(client, n, part, error);
        for (const auto& s : part)
            if (s->id.empty() || !fromEarlierNodes.count(s->id)) out.push_back(s);
        for (const auto& s : part)
            if (!s->id.empty()) fromEarlierNodes.insert(s->id);
    }
    return out;
}

std::string queueProblemMessage(bool gotSongs, const std::string& error, bool reloaded) {
    const std::string cause = error.empty() ? "" : "\n\n" + trf("Server error: {0}", { error });
    if (gotSongs) {
        if (error.empty()) return "";
        return tr("Some of the selected items couldn't be loaded from the Navidrome server, "
                  "so only part of the selection was queued.\n\n"
                  "If the server rescanned its library since the list loaded, press Refresh "
                  "in the Navidrome Browser and try again.") + cause;
    }
    if (reloaded)
        return tr("Couldn't load the tracks of the selected item from the Navidrome server.\n\n"
                  "The server's library probably changed since the list loaded (a rescan can "
                  "give artists and albums new ids), so the list was reloaded. Select the item "
                  "again and retry. If it keeps failing, check the connection to the server and "
                  "press Refresh.") + cause;
    if (!error.empty())
        return tr("Couldn't load the tracks of the selected item from the Navidrome server.\n\n"
                  "Press Refresh in the Navidrome Browser and try again.") + cause;
    return tr("The Navidrome server returned no tracks for the selected item.\n\n"
              "If you expected some, the list may be out of date: press Refresh in the "
              "Navidrome Browser and try again.");
}

std::vector<std::string> collectSongIdsDeep(IBrowserClient& client,
                                            const std::vector<BrowserNodePtr>& nodes) {
    std::vector<BrowserNodePtr> songs = collectSelectionSongs(client, nodes);

    std::vector<std::string> ids;
    ids.reserve(songs.size());
    for (const auto& s : songs)
        if (!s->id.empty()) ids.push_back(s->id);
    return ids;
}

StarRatingResult applyStarredToNodes(IBrowserClient& client,
                                     const std::vector<BrowserNodePtr>& targets,
                                     bool starred) {
    StarRatingResult result;
    for (const auto& n : targets) {
        StarKind kind = StarKind::Song;
        if (n->type == BrowserNode::Album)  kind = StarKind::Album;
        if (n->type == BrowserNode::Artist) kind = StarKind::Artist;

        std::string one;
        if (client.setStarred(starred, n->id, kind, one)) {
            n->starred = starred;
            ++result.done;
        } else if (result.error.empty()) {
            result.error = one;
        }
    }
    syncBrowserNodesToPlaylists(targets, false);
    return result;
}

StarRatingResult applyRatingToNodes(IBrowserClient& client,
                                    const std::vector<BrowserNodePtr>& targets,
                                    int stars) {
    StarRatingResult result;
    for (const auto& n : targets) {
        std::string one;
        if (client.setRating(stars, n->id, one)) {
            n->rating = stars;
            ++result.done;
        } else if (result.error.empty()) {
            result.error = one;
        }
    }
    syncBrowserNodesToPlaylists(targets, false);
    return result;
}

namespace {

std::vector<BrowserNodePtr> songsToNodes(const std::vector<Song>& songs) {
    std::vector<BrowserNodePtr> nodes;
    nodes.reserve(songs.size());
    for (const auto& s : songs) nodes.push_back(makeSongNode(s));
    return nodes;
}
}

std::vector<BrowserNodePtr> fetchSimilarSongs(IBrowserClient& client,
                                              const std::string& itemId, int count,
                                              std::string& outError, bool seedIsSong) {
    if (seedIsSong && client.sonicSimilaritySupported()) {
        std::string sonicError;
        auto sonic = client.getSonicSimilarTracks(itemId, count, sonicError);
        if (!sonic.empty()) { outError.clear(); return songsToNodes(sonic); }
    }
    return songsToNodes(client.getSimilarSongs(itemId, count, outError));
}

std::vector<BrowserNodePtr> fetchRandomMix(IBrowserClient& client, int count,
                                           std::string& outError) {
    return songsToNodes(client.getRandomSongs(count, outError));
}

namespace {

BrowserNodePtr searchGroupNode(BrowserNode::CategoryKind kind, const char* title,
                               std::vector<BrowserNodePtr> children) {
    auto n = std::make_shared<BrowserNode>();
    n->type           = BrowserNode::Category;
    n->category       = kind;
    n->displayName    = trf(title, { std::to_string(children.size()) });
    n->children       = std::move(children);
    n->childrenLoaded = true;
    return n;
}

std::size_t groupSize(const std::vector<BrowserNodePtr>& groups, BrowserNode::CategoryKind kind) {
    for (const auto& g : groups)
        if (g && g->type == BrowserNode::Category && g->category == kind) return g->children.size();
    return 0;
}

}

std::vector<BrowserNodePtr> searchNodes(IBrowserClient& client, const std::string& query,
                                        std::string& outError) {
    outError.clear();
    if (!isSearchQuery(query)) return {};
    SearchResults r = client.search(query, outError);
    if (!r.songs.empty() || !r.artists.empty() || !r.albums.empty()) outError.clear();

    std::vector<BrowserNodePtr> groups;
    if (!r.artists.empty()) {
        std::vector<BrowserNodePtr> artists;
        for (const auto& a : r.artists) artists.push_back(makeArtistNode(a));
        groups.push_back(searchGroupNode(BrowserNode::CatSearchArtists, N_("Artists ({0})"),
                                         std::move(artists)));
    }
    if (!r.albums.empty()) {
        std::vector<BrowserNodePtr> albums;
        for (const auto& a : r.albums) albums.push_back(makeCrossArtistAlbumNode(a));
        groups.push_back(searchGroupNode(BrowserNode::CatSearchAlbums, N_("Albums ({0})"),
                                         std::move(albums)));
    }
    if (!r.songs.empty())
        groups.push_back(searchGroupNode(BrowserNode::CatSearchSongs, N_("Songs ({0})"),
                                         songsToNodes(r.songs)));
    return groups;
}

std::string searchSummary(const std::vector<BrowserNodePtr>& groups) {
    return trf("{0} artists, {1} albums, {2} songs found",
               { std::to_string(groupSize(groups, BrowserNode::CatSearchArtists)),
                 std::to_string(groupSize(groups, BrowserNode::CatSearchAlbums)),
                 std::to_string(groupSize(groups, BrowserNode::CatSearchSongs)) });
}

bool listLibraryAlbums(IBrowserClient& client, const std::function<bool()>& aborted,
                       const std::function<void(const Album&)>& onAlbum, std::string& outError) {
    std::string err;
    const std::vector<Artist> artists = client.getArtists(err);
    if (artists.empty() && !err.empty()) { outError = err; return false; }
    for (const Artist& artist : artists) {
        if (aborted && aborted()) { outError = "aborted"; return false; }
        std::string aerr;
        for (Album al : client.getAlbumsForArtist(artist.id, std::string(), aerr)) {
            if (al.artist.empty()) al.artist = artist.name;
            if (al.artistId.empty()) al.artistId = artist.id;
            if (al.coverArtId.empty()) al.coverArtId = al.id;
            onAlbum(al);
        }
    }
    return true;
}

std::vector<BrowserNodePtr> collectArtistSongs(IBrowserClient& client, const std::string& artistId,
                                               std::string& outError) {
    std::vector<BrowserNodePtr> nodes;
    for (const Album& al : client.getAlbumsForArtist(artistId, std::string(), outError)) {
        std::string serr;
        for (const Song& s : client.getSongsForAlbum(al.id, serr)) nodes.push_back(makeSongNode(s));
    }
    return nodes;
}

LyricsCache& lyricsCache() {
    static LyricsCache cache;
    return cache;
}

Lyrics lyricsForTrackURI(IBrowserClient& client, const std::string& uri, std::string& outError) {
    const TrackURI t = parseTrackURI(uri);
    if (t.id.empty()) return {};
    Lyrics l;
    if (lyricsCache().get(t.id, l)) return l;
    std::string err;
    l = client.getLyrics(t.id, t.artist, t.title, err);
    if (!err.empty()) {
        outError = err;
        return {};
    }
    lyricsCache().put(t.id, l);
    return l;
}

PlayQueueRestorePlan planPlayQueueRestore(const PlayQueue& queue) {
    PlayQueueRestorePlan plan;
    bool foundCurrent = false;
    for (const Song& s : queue.entries) {
        if (s.id.empty()) continue;
        if (!foundCurrent && !queue.currentId.empty() && s.id == queue.currentId) {
            plan.startIndex = plan.nodes.size();
            foundCurrent = true;
        }
        plan.nodes.push_back(makeSongNode(s));
    }
    if (foundCurrent && queue.positionMs > 0) plan.positionSeconds = queue.positionMs / 1000.0;
    return plan;
}

PlayQueueSavePlan planPlayQueueSave(const std::vector<std::string>& paths,
                                    std::size_t currentIndex, double positionSeconds,
                                    std::size_t maxIds) {
    PlayQueueSavePlan plan;
    std::vector<std::string> ids;
    std::size_t current = kNoCurrentTrack;
    for (std::size_t i = 0; i < paths.size(); ++i) {
        std::string id = trackIdFromURI(paths[i]);
        if (id.empty()) { ++plan.skippedForeign; continue; }
        if (i == currentIndex) current = ids.size();
        ids.push_back(std::move(id));
    }
    const PlayQueueWindow w = playQueueWindow(ids.size(), current == kNoCurrentTrack ? 0 : current, maxIds);
    plan.truncated = ids.size() - (w.end - w.begin);
    plan.songIds.assign(ids.begin() + static_cast<std::ptrdiff_t>(w.begin),
                        ids.begin() + static_cast<std::ptrdiff_t>(w.end));
    if (current != kNoCurrentTrack) {
        plan.currentId = ids[current];
        if (positionSeconds > 0) plan.positionMs = positionSeconds * 1000.0;
    }
    return plan;
}

std::string playQueueSaveSummary(const PlayQueueSavePlan& plan) {
    const std::string saved = std::to_string(plan.songIds.size());
    std::string out = plan.songIds.size() == 1
        ? trf("Saved {0} track to the Navidrome play queue", { saved })
        : trf("Saved {0} tracks to the Navidrome play queue", { saved });
    if (plan.truncated > 0)
        out += trf(" ({0} left out: the queue holds at most {1})",
                   { std::to_string(plan.truncated), std::to_string(kPlayQueueMaxIds) });
    if (plan.skippedForeign > 0) {
        const std::string n = std::to_string(plan.skippedForeign);
        out += plan.skippedForeign == 1 ? trf("; {0} non-Navidrome item skipped", { n })
                                        : trf("; {0} non-Navidrome items skipped", { n });
    }
    return out;
}
}
