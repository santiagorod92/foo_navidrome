#if defined(_WIN32)
#if !defined(WIN32_LEAN_AND_MEAN)
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <wincrypt.h>
#pragma comment(lib, "advapi32.lib")
#else
#include <CommonCrypto/CommonDigest.h>
#endif

#include "SubsonicCore.h"
#include "NavidromeDebugLog.h"
#include "SongSnapshot.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <functional>
#include <random>
#include <thread>
#include <unordered_set>

namespace navidrome {

void IHttpTransport::sleepMs(int ms) {
    if (ms > 0) std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

int IHttpTransport::jitterMs() {
    static thread_local std::mt19937 rng(std::random_device{}());
    return static_cast<int>(std::uniform_int_distribution<unsigned>(0, 199)(rng));
}

namespace {

#if defined(_WIN32)
std::string md5Hex(const std::string& input) {
    HCRYPTPROV prov = 0;
    HCRYPTHASH hash = 0;
    if (!CryptAcquireContextW(&prov, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT))
        return {};
    if (!CryptCreateHash(prov, CALG_MD5, 0, 0, &hash)) {
        CryptReleaseContext(prov, 0);
        return {};
    }
    const bool updated = CryptHashData(
        hash, reinterpret_cast<const BYTE*>(input.data()),
        static_cast<DWORD>(input.size()), 0) != FALSE;
    BYTE  digest[16] = {};
    DWORD digestSize = sizeof(digest);
    const bool read = updated &&
        CryptGetHashParam(hash, HP_HASHVAL, digest, &digestSize, 0) != FALSE;
    CryptDestroyHash(hash);
    CryptReleaseContext(prov, 0);
    if (!read || digestSize != sizeof(digest)) return {};
    char hex[33];
    for (int i = 0; i < 16; ++i) std::snprintf(hex + i * 2, 3, "%02x", digest[i]);
    return std::string(hex, 32);
}
#else
std::string md5Hex(const std::string& input) {
    unsigned char digest[CC_MD5_DIGEST_LENGTH] = {};
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    CC_MD5(input.data(), static_cast<CC_LONG>(input.size()), digest);
#pragma clang diagnostic pop
    char hex[CC_MD5_DIGEST_LENGTH * 2 + 1];
    for (int i = 0; i < CC_MD5_DIGEST_LENGTH; ++i)
        std::snprintf(hex + i * 2, 3, "%02x", digest[i]);
    return std::string(hex, CC_MD5_DIGEST_LENGTH * 2);
}
#endif

std::string enc(const std::string& s) { return percentEncode(s); }
}

SubsonicCore::SubsonicCore(IHttpTransport& transport, ISettingsProvider& settings)
    : m_http(transport), m_settings(settings) {}

std::string SubsonicCore::generateToken(const std::string& password, const std::string& salt) {
    return md5Hex(password + salt);
}

bool SubsonicCore::isConfigured() const {
    const SubsonicSettings s = m_settings.load();
    if (s.serverUrl.empty()) return false;
    if (!s.apiKey.empty()) return true;
    return !s.username.empty() && !s.password.empty();
}

std::string SubsonicCore::authParams() const {
    const SubsonicSettings s = m_settings.load();
    const std::string common = "&v=1.16.1&c=foo_navidrome&f=json";
    if (!s.apiKey.empty())
        return "apiKey=" + enc(s.apiKey) + common;
    const std::string token = md5Hex(s.password + s.salt);
    return "u=" + enc(s.username) + "&t=" + token + "&s=" + s.salt + common;
}

std::string SubsonicCore::buildURL(const std::string& endpoint, const std::string& extra) const {
    std::string base = m_settings.load().serverUrl;
    while (!base.empty() && base.back() == '/') base.pop_back();
    std::string url = base + "/rest/" + endpoint + "?" + authParams();
    if (!extra.empty()) url += "&" + extra;
    return url;
}

std::string SubsonicCore::streamURL(const std::string& songId, const std::string& coverArtId,
                                    double timeOffsetSeconds) const {
    const SubsonicSettings s = m_settings.load();
    std::string extra = "id=" + enc(songId);
    if (!coverArtId.empty()) extra += "&coverArt=" + enc(coverArtId);
    extra += streamTranscodeParams(s.streamFormat, s.maxBitrate);
    extra += streamTimeOffsetParam(timeOffsetSeconds);
    return buildURL("stream.view", extra);
}

bool SubsonicCore::canSeekByTimeOffset() {
    const SubsonicSettings s = m_settings.load();
    if (!streamMayBeTranscoded(s.streamFormat, s.maxBitrate)) return false;
    ServerInfo caps;
    if (!capabilities(caps)) return false;
    return caps.hasExtension("transcodeOffset");
}

std::string SubsonicCore::downloadURL(const std::string& songId) const {
    return buildURL("download.view", "id=" + enc(songId));
}

std::string SubsonicCore::coverArtURL(const std::string& id, int size) const {
    std::string extra = "id=" + enc(id);
    if (size > 0) extra += "&size=" + std::to_string(size);
    return buildURL("getCoverArt.view", extra);
}

std::string SubsonicCore::httpGet(const std::string& url, std::string& outError) {
    m_lastError = Error{};
    HttpResult res = getWithRetry(url);
    m_lastError = res.error;
    if (!res.error.ok()) {
        outError = res.error.message;
        return {};
    }
    return res.body;
}

HttpResult SubsonicCore::getWithRetry(const std::string& url) {
    const std::string safeUrl = dbg::scrubAuth(url);
    NAVIDROME_TIMER("HTTP", "GET " + safeUrl);
    NAVIDROME_LOG("HTTP", "GET " + safeUrl);

    HttpResult res;
    for (int attempt = 1; attempt <= retry::kMaxAttempts; ++attempt) {
        res = m_http.getOnce(url);
        if (res.error.ok() || !retry::again(res.error, attempt)) break;
        const int backoff = retry::backoffMs(attempt, m_http.jitterMs());
        NAVIDROME_WARN("HTTP", res.error.message + " — retry " + std::to_string(attempt + 1) +
                       "/" + std::to_string(retry::kMaxAttempts) + " in " +
                       std::to_string(backoff) + "ms  (" + safeUrl + ")");
        m_http.sleepMs(backoff);
    }

    if (!res.error.ok()) {
        NAVIDROME_ERR("HTTP", std::string(res.error.kindName()) + ": " + res.error.message +
                      "  (" + safeUrl + ")");
        if (res.error.kind == ErrorKind::Auth) m_http.onAuthRejected();
        return res;
    }
    NAVIDROME_LOG("HTTP", "200 OK  " + std::to_string(res.body.size()) + " bytes");
    return res;
}

json::Value SubsonicCore::checkResponse(const std::string& body, std::string& outError) {
    SubsonicResponse resp = parseSubsonicResponse(body);
    if (!resp.ok) {
        m_lastError = resp.error;
        outError    = resp.error.message;
        if (resp.error.code != 0) {
            NAVIDROME_ERR("API", "Subsonic status != ok (code " +
                          std::to_string(resp.error.code) + ", " +
                          m_lastError.kindName() + "): " + outError);
        } else {
            NAVIDROME_ERR("API", std::string(m_lastError.kindName()) + ": " + outError);
        }
        if (resp.error.kind == ErrorKind::Auth) m_http.onAuthRejected();
        return json::Value{};
    }
    return resp.inner();
}

bool SubsonicCore::ping(std::string& outError) {
    std::string body = httpGet(buildURL("ping.view"), outError);
    if (body.empty()) return false;
    return !checkResponse(body, outError).isNull();
}

bool SubsonicCore::serverInfo(ServerInfo& out, std::string& outError) {
    std::string body = httpGet(buildURL("ping.view"), outError);
    if (body.empty()) return false;
    json::Value inner = checkResponse(body, outError);
    if (inner.isNull()) return false;
    out = parseServerInfo(inner);
    if (out.openSubsonic) {
        std::string extErr;
        std::string extBody = httpGet(buildURL("getOpenSubsonicExtensions.view"), extErr);
        json::Value extInner = extBody.empty() ? json::Value{} : checkResponse(extBody, extErr);
        if (!extInner.isNull()) {
            out.extensions      = parseOpenSubsonicExtensions(extInner);
            out.extensionsKnown = true;
        } else {
            NAVIDROME_WARN("API", "getOpenSubsonicExtensions failed (" + extErr +
                           ") — optional endpoints will be probed by trial");
        }
    }

    const std::string server = m_settings.load().serverUrl;
    bool firstForServer;
    {
        std::lock_guard<std::mutex> lock(m_capsMutex);
        firstForServer = m_capsServer != server;
        m_capsServer = server;
        m_caps       = out;
    }
    if (firstForServer)
        NAVIDROME_NOTE("Env", "server: " + describeServer(out) +
                              "; extensions: " + describeExtensions(out));
    return true;
}

bool SubsonicCore::capabilities(ServerInfo& out) {
    const std::string server = m_settings.load().serverUrl;
    {
        std::lock_guard<std::mutex> lock(m_capsMutex);
        if (!m_capsServer.empty() && m_capsServer == server) { out = m_caps; return true; }
    }
    std::string err;
    return serverInfo(out, err);
}

bool SubsonicCore::tokenInfo(std::string& outUsername, std::string& outError) {
    outUsername.clear();
    std::string body = httpGet(buildURL("tokenInfo.view"), outError);
    if (body.empty()) return false;
    json::Value inner = checkResponse(body, outError);
    if (inner.isNull()) return false;
    outUsername = inner["tokenInfo"]["username"].asString();
    return true;
}

std::vector<MusicFolder> SubsonicCore::getMusicFolders(std::string& outError) {
    std::string body = httpGet(buildURL("getMusicFolders.view"), outError);
    if (body.empty()) return {};
    auto root = checkResponse(body, outError);
    if (root.isNull()) return {};

    std::vector<MusicFolder> result;
    for (auto* f : root["musicFolders"]["musicFolder"].items()) {
        MusicFolder mf = parseMusicFolder(*f);
        if (!mf.id.empty()) result.push_back(std::move(mf));
    }
    return result;
}

void SubsonicCore::refreshMusicFolders() {
    m_folderFetched = false;
    m_folderCache.clear();
}

std::vector<MusicFolder> SubsonicCore::cachedMusicFolders() {
    if (!m_folderFetched) {
        std::string err;
        auto folders = getMusicFolders(err);
        if (!folders.empty()) {
            m_folderCache   = std::move(folders);
            m_folderFetched = true;
        }
    }
    return m_folderCache;
}

std::vector<std::string> SubsonicCore::activeMusicFolderIds() {
    const SubsonicSettings s = m_settings.load();
    if (!s.libraryFilter) return {};
    return effectiveMusicFolderIds(true, s.libraryIdsCsv, cachedMusicFolders());
}

std::vector<std::string> SubsonicCore::libraryGroupingIds() {
    auto folders = cachedMusicFolders();
    if (folders.size() < 2) return {};

    std::vector<std::string> allIds;
    for (auto& f : folders) allIds.push_back(f.id);

    const SubsonicSettings s = m_settings.load();
    if (s.libraryFilter) {
        auto sel = parseMusicFolderIds(s.libraryIdsCsv);
        std::vector<std::string> picked;
        for (auto& id : allIds)
            if (std::find(sel.begin(), sel.end(), id) != sel.end())
                picked.push_back(id);
        if (picked.size() >= 2) return picked;
        if (picked.size() == 1) return {};
    }
    return allIds;
}

std::vector<Artist> SubsonicCore::fetchArtistsForFolder(const std::string& folderId,
                                                        std::string& outError) {
    std::string body = httpGet(
        buildURL("getArtists.view", appendMusicFolderParam("", folderId)), outError);
    if (body.empty()) return {};
    auto root = checkResponse(body, outError);
    if (root.isNull()) return {};

    std::vector<Artist> result;
    for (auto* idxObj : root["artists"]["index"].items())
        for (auto* a : (*idxObj)["artist"].items())
            result.push_back(parseArtist(*a));
    return result;
}

std::vector<Artist> SubsonicCore::getArtists(std::string& outError) {
    auto fetch = [&](const std::string& folderId) {
        return fetchArtistsForFolder(folderId, outError);
    };
    return mergeFanOut<Artist>(activeMusicFolderIds(), fetch,
                               [](const Artist& a) { return a.id; });
}

std::vector<Artist> SubsonicCore::getArtistsForLibrary(const std::string& libraryId,
                                                       std::string& outError) {
    return fetchArtistsForFolder(libraryId, outError);
}

std::vector<Album> SubsonicCore::getAlbumsForArtist(const std::string& artistId,
                                                    std::string& outError,
                                                    const std::string& scopeLibraryId) {
    std::string body = httpGet(buildURL("getArtist.view", "id=" + enc(artistId)), outError);
    if (body.empty()) return {};
    auto root = checkResponse(body, outError);
    if (root.isNull()) return {};

    const json::Value& artistObj = root["artist"];
    const std::string artistName = jStr(artistObj, "name");

    std::vector<Album> result;
    for (auto* a : artistObj["album"].items()) {
        Album al = parseAlbum(*a);
        if (al.artistId.empty()) al.artistId = artistId;
        result.push_back(std::move(al));
    }

    const std::vector<std::string> folderIds =
        scopeLibraryId.empty() ? activeMusicFolderIds()
                               : std::vector<std::string>{ scopeLibraryId };
    if (folderIds.empty() || result.empty() || artistName.empty())
        return result;

    std::vector<Album> searchAlbums;
    const std::string searchBase = "query=" + enc(artistName) +
                                   "&artistCount=0&albumCount=500&songCount=0";
    for (const auto& fid : folderIds) {
        std::string sBody = httpGet(
            buildURL("search3.view", appendMusicFolderParam(searchBase, fid)), outError);
        if (sBody.empty()) continue;
        auto sRoot = checkResponse(sBody, outError);
        if (sRoot.isNull()) continue;
        for (auto* a : sRoot["searchResult3"]["album"].items())
            searchAlbums.push_back(parseAlbum(*a));
    }

    outError.clear();

    bool unconfirmed = false;
    std::vector<Album> out = filterAlbumsByArtistSearch(result, artistId, searchAlbums, unconfirmed);
    if (unconfirmed) {
        NAVIDROME_WARN("HTTP", "library filter: could not confirm album membership "
                       "for artist " + artistId + " — showing all albums");
    }
    return out;
}

std::vector<Song> SubsonicCore::getSongsForAlbum(const std::string& albumId, std::string& outError) {
    std::string body = httpGet(buildURL("getAlbum.view", "id=" + enc(albumId)), outError);
    if (body.empty()) return {};
    auto root = checkResponse(body, outError);
    if (root.isNull()) return {};

    std::vector<Song> result;
    for (auto* s : root["album"]["song"].items()) {
        Song so = parseSong(*s);
        if (so.albumId.empty()) so.albumId = albumId;
        result.push_back(std::move(so));
    }
    return result;
}

SearchResults SubsonicCore::search(const std::string& query, std::string& outError) {
    const std::string base = "query=" + enc(query) +
                             "&artistCount=20&albumCount=20&songCount=50";

    auto fetch = [&](const std::string& folderId) -> SearchResults {
        std::string body = httpGet(
            buildURL("search3.view", appendMusicFolderParam(base, folderId)), outError);
        if (body.empty()) return {};
        auto root = checkResponse(body, outError);
        if (root.isNull()) return {};

        SearchResults r;
        const json::Value& sr = root["searchResult3"];
        for (auto* a : sr["artist"].items()) r.artists.push_back(parseArtist(*a));
        for (auto* a : sr["album"].items())  r.albums.push_back(parseAlbum(*a));
        for (auto* s : sr["song"].items())   r.songs.push_back(parseSong(*s));
        return r;
    };

    const auto folderIds = activeMusicFolderIds();
    if (folderIds.empty()) return fetch(std::string());

    SearchResults merged;
    std::unordered_set<std::string> seenArtists, seenAlbums, seenSongs;
    for (const auto& fid : folderIds) {
        SearchResults part = fetch(fid);
        for (auto& a : part.artists)
            if (a.id.empty() || seenArtists.insert(a.id).second) merged.artists.push_back(std::move(a));
        for (auto& a : part.albums)
            if (a.id.empty() || seenAlbums.insert(a.id).second) merged.albums.push_back(std::move(a));
        for (auto& s : part.songs)
            if (s.id.empty() || seenSongs.insert(s.id).second) merged.songs.push_back(std::move(s));
    }
    return merged;
}

std::vector<Album> SubsonicCore::getAlbumList(AlbumListType type, int size, std::string& outError) {
    const std::string base = std::string("type=") + albumListTypeName(type) +
                             "&size=" + std::to_string(size);
    auto fetch = [&](const std::string& folderId) -> std::vector<Album> {
        std::string body = httpGet(
            buildURL("getAlbumList2.view", appendMusicFolderParam(base, folderId)), outError);
        if (body.empty()) return {};
        auto root = checkResponse(body, outError);
        if (root.isNull()) return {};

        std::vector<Album> result;
        for (auto* a : root["albumList2"]["album"].items())
            result.push_back(parseAlbum(*a));
        return result;
    };
    return mergeFanOut<Album>(activeMusicFolderIds(), fetch,
                              [](const Album& a) { return a.id; });
}

std::vector<Album> SubsonicCore::getAlbumsByYear(int fromYear, int toYear, int size,
                                                 std::string& outError, int pageSize) {
    const int page = size > 0 ? (std::min)(size, pageSize) : pageSize;
    auto fetch = [&](const std::string& folderId) -> std::vector<Album> {
        std::vector<Album> result;
        std::unordered_set<std::string> seen;
        for (int offset = 0;; offset += page) {
            const std::string params = "type=byYear&fromYear=" + std::to_string(fromYear) +
                                       "&toYear=" + std::to_string(toYear) +
                                       "&size=" + std::to_string(page) +
                                       "&offset=" + std::to_string(offset);
            std::string body = httpGet(
                buildURL("getAlbumList2.view", appendMusicFolderParam(params, folderId)), outError);
            if (body.empty()) return {};
            auto root = checkResponse(body, outError);
            if (root.isNull()) return {};

            int pageCount = 0;
            bool anyNew = false;
            for (auto* a : root["albumList2"]["album"].items()) {
                ++pageCount;
                Album al = parseAlbum(*a);
                if (!al.id.empty() && !seen.insert(al.id).second) continue;
                anyNew = true;
                result.push_back(std::move(al));
            }
            if (size > 0 || pageCount < page) break;
            if (!anyNew) {
                NAVIDROME_WARN("API", "getAlbumsByYear: server repeated a page at offset " +
                               std::to_string(offset) + " — stopping at " +
                               std::to_string(result.size()) + " albums");
                break;
            }
        }
        return result;
    };

    auto albums = mergeFanOut<Album>(activeMusicFolderIds(), fetch,
                                     [](const Album& a) { return a.id; });
    if (!outError.empty()) return {};
    NAVIDROME_LOG("API", "getAlbumsByYear " + std::to_string(fromYear) + "-" +
                         std::to_string(toYear) + ": " + std::to_string(albums.size()) + " albums");
    return albums;
}

std::vector<Song> SubsonicCore::getStarredSongs(std::string& outError) {
    auto fetch = [&](const std::string& folderId) -> std::vector<Song> {
        std::string body = httpGet(
            buildURL("getStarred2.view", appendMusicFolderParam("", folderId)), outError);
        if (body.empty()) return {};
        auto root = checkResponse(body, outError);
        if (root.isNull()) return {};

        std::vector<Song> result;
        for (auto* s : root["starred2"]["song"].items()) {
            Song so = parseSong(*s);
            so.starred = true;
            result.push_back(std::move(so));
        }
        return result;
    };
    return mergeFanOut<Song>(activeMusicFolderIds(), fetch,
                             [](const Song& s) { return s.id; });
}

std::vector<Genre> SubsonicCore::getGenres(std::string& outError) {
    std::string body = httpGet(buildURL("getGenres.view"), outError);
    if (body.empty()) return {};
    auto root = checkResponse(body, outError);
    if (root.isNull()) return {};

    std::vector<Genre> result;
    for (auto* g : root["genres"]["genre"].items()) {
        Genre gen = parseGenre(*g);
        if (gen.name.empty()) continue;
        result.push_back(std::move(gen));
    }
    return result;
}

std::vector<Song> SubsonicCore::getSongsForGenre(const std::string& genre, int count,
                                                 std::string& outError) {
    if (genre.empty()) return {};
    const std::string base = "genre=" + enc(genre) + "&count=" + std::to_string(count);
    auto fetch = [&](const std::string& folderId) -> std::vector<Song> {
        std::string body = httpGet(
            buildURL("getSongsByGenre.view", appendMusicFolderParam(base, folderId)), outError);
        if (body.empty()) return {};
        auto root = checkResponse(body, outError);
        if (root.isNull()) return {};

        std::vector<Song> result;
        for (auto* s : root["songsByGenre"]["song"].items())
            result.push_back(parseSong(*s));
        return result;
    };
    return mergeFanOut<Song>(activeMusicFolderIds(), fetch,
                             [](const Song& s) { return s.id; });
}

std::vector<Song> SubsonicCore::getSimilarSongs(const std::string& itemId, int count,
                                                std::string& outError) {
    if (itemId.empty()) return {};
    std::string body = httpGet(
        buildURL("getSimilarSongs2.view", "id=" + enc(itemId) + "&count=" + std::to_string(count)),
        outError);
    if (body.empty()) return {};
    auto root = checkResponse(body, outError);
    if (root.isNull()) return {};

    std::vector<Song> result;
    for (auto* s : root["similarSongs2"]["song"].items())
        result.push_back(parseSong(*s));
    return result;
}

std::vector<Song> SubsonicCore::getSonicSimilarTracks(const std::string& songId, int count,
                                                      std::string& outError) {
    if (songId.empty()) return {};
    std::string body = httpGet(
        buildURL("getSonicSimilarTracks.view", "id=" + enc(songId) + "&count=" + std::to_string(count)),
        outError);
    if (body.empty()) return {};
    auto root = checkResponse(body, outError);
    if (root.isNull()) return {};
    return parseSonicMatchSongs(root);
}

std::vector<Song> SubsonicCore::findSonicPath(const std::string& startSongId,
                                              const std::string& endSongId, int count,
                                              std::string& outError) {
    if (startSongId.empty() || endSongId.empty()) return {};
    std::string body = httpGet(
        buildURL("findSonicPath.view", "startSongId=" + enc(startSongId) +
                 "&endSongId=" + enc(endSongId) + "&count=" + std::to_string(count)),
        outError);
    if (body.empty()) return {};
    auto root = checkResponse(body, outError);
    if (root.isNull()) return {};
    return parseSonicMatchSongs(root);
}

ArtistInfo SubsonicCore::getArtistInfo(const std::string& artistId, std::string& outError) {
    if (artistId.empty()) return {};
    std::string body = httpGet(
        buildURL("getArtistInfo2.view", "id=" + enc(artistId) + "&count=20"), outError);
    if (body.empty()) return {};
    auto root = checkResponse(body, outError);
    if (root.isNull()) return {};
    return parseArtistInfo2(root);
}

AlbumInfo SubsonicCore::getAlbumInfo(const std::string& albumId, std::string& outError) {
    if (albumId.empty()) return {};
    std::string body = httpGet(buildURL("getAlbumInfo2.view", "id=" + enc(albumId)), outError);
    if (body.empty()) return {};
    auto root = checkResponse(body, outError);
    if (root.isNull()) return {};
    return parseAlbumInfo(root);
}

std::vector<Song> SubsonicCore::getTopSongs(const std::string& artistName, int count,
                                            std::string& outError) {
    if (artistName.empty()) return {};
    std::string body = httpGet(
        buildURL("getTopSongs.view", "artist=" + enc(artistName) + "&count=" + std::to_string(count)),
        outError);
    if (body.empty()) return {};
    auto root = checkResponse(body, outError);
    if (root.isNull()) return {};

    std::vector<Song> result;
    for (auto* s : root["topSongs"]["song"].items())
        result.push_back(parseSong(*s));
    return result;
}

Lyrics SubsonicCore::getLyrics(const std::string& songId, const std::string& artist,
                              const std::string& title, std::string& outError) {
    const std::string server = m_settings.load().serverUrl;
    bool byIdSupported;
    {
        std::lock_guard<std::mutex> lock(m_lyricsMutex);
        byIdSupported = m_lyricsByIdUnsupportedOn != server;
    }
    ServerInfo caps;
    bool enhanced = false;
    if (byIdSupported && !songId.empty() && capabilities(caps)) {
        if (caps.lacksExtension("songLyrics")) {
            byIdSupported = false;
            NAVIDROME_LOG("Lyrics", "server lacks songLyrics — using getLyrics.view (artist/title)");
        } else if (caps.hasExtensionVersion("songLyrics", 2)) {
            enhanced = true;
        }
    }
    if (!songId.empty() && byIdSupported) {
        std::string err;
        std::string query = "id=" + enc(songId);
        if (enhanced) query += "&enhanced=true";
        std::string body = httpGet(buildURL("getLyricsBySongId.view", query), err);
        if (!body.empty()) {
            auto root = checkResponse(body, outError);
            if (root.isNull()) return {};
            auto all = parseLyricsList(root);
            NAVIDROME_LOG("Lyrics", "song " + songId + ": " + std::to_string(all.size()) +
                          " lyric set(s)" + (all.empty() ? "" : all[0].synced
                              ? (all[0].wordTimed.empty() ? ", synced" : ", synced (word timing)")
                              : ", plain"));
            return all.empty() ? Lyrics{} : std::move(all[0]);
        }
        if (m_lastError.http != 404) { outError = err; return {}; }
        {
            std::lock_guard<std::mutex> lock(m_lyricsMutex);
            m_lyricsByIdUnsupportedOn = server;
        }
        NAVIDROME_WARN("Lyrics", "getLyricsBySongId.view not supported by this server — "
                       "using getLyrics.view (artist/title) for the rest of the session");
    }
    if (artist.empty() || title.empty()) return {};
    std::string body = httpGet(
        buildURL("getLyrics.view", "artist=" + enc(artist) + "&title=" + enc(title)), outError);
    if (body.empty()) return {};
    auto root = checkResponse(body, outError);
    if (root.isNull()) return {};
    Lyrics l = parseLegacyLyrics(root);
    NAVIDROME_LOG("Lyrics", "legacy lookup '" + artist + " - " + title + "': " +
                  std::to_string(l.lines.size()) + " line(s)");
    return l;
}

std::vector<Song> SubsonicCore::getRandomSongs(int count, std::string& outError) {
    const auto folderIds = activeMusicFolderIds();
    const int perFolder = folderIds.empty()
        ? count
        : (std::max)(1, count / static_cast<int>(folderIds.size()) + 1);

    auto fetch = [&](const std::string& folderId) -> std::vector<Song> {
        std::string body = httpGet(
            buildURL("getRandomSongs.view",
                     appendMusicFolderParam("size=" + std::to_string(perFolder), folderId)),
            outError);
        if (body.empty()) return {};
        auto root = checkResponse(body, outError);
        if (root.isNull()) return {};

        std::vector<Song> result;
        for (auto* s : root["randomSongs"]["song"].items())
            result.push_back(parseSong(*s));
        return result;
    };

    auto merged = mergeFanOut<Song>(folderIds, fetch, [](const Song& s) { return s.id; });
    if (!folderIds.empty() && static_cast<int>(merged.size()) > count)
        merged.resize(count);
    return merged;
}

std::vector<Song> SubsonicCore::getAllSongs(std::string& outError, int pageSize, long long expected,
                                            std::vector<std::string>* pages) {
    auto pageURL = [&](const std::string& folderId, int offset) {
        const std::string params = "query=&artistCount=0&albumCount=0&songCount=" +
                                   std::to_string(pageSize) +
                                   "&songOffset=" + std::to_string(offset);
        return buildURL("search3.view", appendMusicFolderParam(params, folderId));
    };
    auto fetch = [&](const std::string& folderId) -> std::vector<Song> {
        std::vector<HttpResult> ahead;
        if (folderId.empty() && expected > pageSize) {
            const int count = static_cast<int>((expected + pageSize - 1) / pageSize);
            ahead.resize(count);
            for (int start = 0; start < count; start += kParallelPages) {
                std::vector<std::thread> workers;
                for (int i = start; i < (std::min)(count, start + kParallelPages); ++i)
                    workers.emplace_back([&, i] { ahead[i] = getWithRetry(pageURL(folderId, i * pageSize)); });
                for (auto& w : workers) w.join();
            }
        }
        std::vector<Song> result;
        std::unordered_set<std::string> seen;
        for (int offset = 0, page = 0;; offset += pageSize, ++page) {
            std::string body;
            if (page < static_cast<int>(ahead.size())) {
                m_lastError = ahead[page].error;
                if (!ahead[page].error.ok()) {
                    outError = ahead[page].error.message;
                    return {};
                }
                body = std::move(ahead[page].body);
            } else {
                body = httpGet(pageURL(folderId, offset), outError);
            }
            if (body.empty()) return {};
            auto root = checkResponse(body, outError);
            if (root.isNull()) return {};

            int pageCount = 0;
            bool anyNew = false;
            for (auto* s : root["searchResult3"]["song"].items()) {
                ++pageCount;
                Song so = parseSong(*s);
                if (!so.id.empty() && !seen.insert(so.id).second) continue;
                anyNew = true;
                result.push_back(std::move(so));
            }
            if (pages) pages->push_back(std::move(body));
            if (pageCount < pageSize) break;
            if (!anyNew) {
                NAVIDROME_WARN("API", "getAllSongs: server repeated a page at offset " +
                               std::to_string(offset) + " — stopping at " +
                               std::to_string(result.size()) + " songs");
                break;
            }
        }
        return result;
    };

    auto songs = mergeFanOut<Song>(activeMusicFolderIds(), fetch,
                                   [](const Song& s) { return s.id; });
    if (!outError.empty()) return {};
    NAVIDROME_LOG("API", "getAllSongs: " + std::to_string(songs.size()) + " songs");
    return songs;
}

std::vector<Song> SubsonicCore::songsFromPages(const std::vector<std::string>& pages, std::string& outError) {
    std::vector<Song> songs;
    std::unordered_set<std::string> seen;
    for (const auto& body : pages) {
        auto root = checkResponse(body, outError);
        if (root.isNull()) return {};
        for (auto* s : root["searchResult3"]["song"].items()) {
            Song so = parseSong(*s);
            if (!so.id.empty() && !seen.insert(so.id).second) continue;
            songs.push_back(std::move(so));
        }
    }
    return songs;
}

std::string SubsonicCore::songSnapshotKey() const {
    const SubsonicSettings s = m_settings.load();
    return s.serverUrl + "|" + s.username + "|" + (s.libraryFilter ? s.libraryIdsCsv : std::string("*")) + "|" +
           std::to_string(kAllSongsPageSize);
}

std::vector<Song> SubsonicCore::getAllSongsCached(const std::string& snapshotFile, bool useSnapshot,
                                                  bool& fromSnapshot, std::string& outError) {
    fromSnapshot = false;
    const std::string key = songSnapshotKey();

    if (useSnapshot) {
        {
            std::lock_guard<std::mutex> data(m_songsDataMutex);
            if (m_songsDataKey == key && !m_songsData.empty()) {
                fromSnapshot = true;
                return m_songsData;
            }
        }
        SongSnapshot snapshot;
        if (readSongSnapshot(snapshotFile, snapshot) && snapshot.key == key) {
            std::string parseError;
            auto songs = songsFromPages(snapshot.pages, parseError);
            if (parseError.empty() && !songs.empty()) {
                {
                    std::lock_guard<std::mutex> data(m_songsDataMutex);
                    m_songsDataKey = key;
                    m_songsDataStamp = snapshot.stamp;
                    m_songsData = songs;
                }
                fromSnapshot = true;
                NAVIDROME_LOG("API", "getAllSongs: " + std::to_string(songs.size()) +
                              " songs from the snapshot of " + snapshot.stamp);
                return songs;
            }
        }
    }

    std::lock_guard<std::mutex> load(m_songsLoadMutex);
    std::string statusError;
    const ScanStatus status = getScanStatus(statusError);
    const std::string stamp = statusError.empty() && !status.scanning && !status.lastScan.empty()
        ? status.lastScan + "|" + std::to_string(status.count) : std::string();

    {
        std::lock_guard<std::mutex> data(m_songsDataMutex);
        if (m_songsDataKey == key && !m_songsData.empty() && !stamp.empty() && m_songsDataStamp == stamp)
            return m_songsData;
    }
    if (!stamp.empty()) {
        SongSnapshot snapshot;
        if (readSongSnapshot(snapshotFile, snapshot) && snapshot.key == key && snapshot.stamp == stamp) {
            std::string parseError;
            auto songs = songsFromPages(snapshot.pages, parseError);
            if (parseError.empty() && !songs.empty()) {
                std::lock_guard<std::mutex> data(m_songsDataMutex);
                m_songsDataKey = key;
                m_songsDataStamp = stamp;
                m_songsData = songs;
                return songs;
            }
        }
    }

    std::vector<std::string> pages;
    auto songs = getAllSongs(outError, kAllSongsPageSize, statusError.empty() ? status.count : 0, &pages);
    if (!outError.empty()) return songs;
    if (!stamp.empty()) writeSongSnapshot(snapshotFile, { key, stamp, std::move(pages) });
    {
        std::lock_guard<std::mutex> data(m_songsDataMutex);
        m_songsDataKey = key;
        m_songsDataStamp = stamp;
        m_songsData = songs;
    }
    return songs;
}

std::vector<Song> SubsonicCore::getAllSongsMemo(std::string& outError) {
    bool fromSnapshot = false;
    return getAllSongsCached(std::string(), true, fromSnapshot, outError);
}

bool SubsonicCore::setStarred(bool starred, const std::string& itemId, StarKind kind,
                              std::string& outError) {
    if (itemId.empty()) return false;
    std::string params = std::string(starParamName(kind)) + "=" + enc(itemId);
    std::string body = httpGet(buildURL(starred ? "star.view" : "unstar.view", params), outError);
    if (body.empty()) return false;
    return !checkResponse(body, outError).isNull();
}

bool SubsonicCore::setRating(int rating, const std::string& songId, std::string& outError) {
    if (songId.empty()) return false;
    if (rating < 0) rating = 0;
    if (rating > 5) rating = 5;
    std::string params = "id=" + enc(songId) + "&rating=" + std::to_string(rating);
    std::string body = httpGet(buildURL("setRating.view", params), outError);
    if (body.empty()) return false;
    return !checkResponse(body, outError).isNull();
}

bool SubsonicCore::getSong(const std::string& songId, Song& out, std::string& outError) {
    if (songId.empty()) return false;
    std::string body = httpGet(buildURL("getSong.view", "id=" + enc(songId)), outError);
    if (body.empty()) return false;
    auto root = checkResponse(body, outError);
    if (root.isNull()) return false;
    auto songs = root["song"].items();
    if (songs.empty()) return false;
    out = parseSong(*songs.front());
    return true;
}

std::vector<Playlist> SubsonicCore::getPlaylists(std::string& outError) {
    std::string body = httpGet(buildURL("getPlaylists.view"), outError);
    if (body.empty()) return {};
    auto root = checkResponse(body, outError);
    if (root.isNull()) return {};

    std::vector<Playlist> result;
    for (auto* p : root["playlists"]["playlist"].items())
        result.push_back(parsePlaylist(*p));
    return result;
}

std::vector<Song> SubsonicCore::getPlaylistSongs(const std::string& playlistId, std::string& outError) {
    std::string body = httpGet(buildURL("getPlaylist.view", "id=" + enc(playlistId)), outError);
    if (body.empty()) return {};
    auto root = checkResponse(body, outError);
    if (root.isNull()) return {};

    std::vector<Song> result;
    for (auto* s : root["playlist"]["entry"].items())
        result.push_back(parseSong(*s));
    return result;
}

std::string SubsonicCore::createPlaylist(const std::string& name,
                                         const std::vector<std::string>& songIds,
                                         std::string& outError) {
    if (name.empty()) return "";
    constexpr std::size_t kChunk = kPlaylistChunkSize;

    std::size_t first = (std::min)(kChunk, songIds.size());
    std::string params = "name=" + enc(name);
    for (std::size_t i = 0; i < first; ++i) params += "&songId=" + enc(songIds[i]);

    std::string body = httpGet(buildURL("createPlaylist.view", params), outError);
    if (body.empty()) return "";
    auto root = checkResponse(body, outError);
    if (root.isNull()) return "";

    std::string playlistId;
    auto created = root["playlist"].items();
    if (!created.empty()) playlistId = jId(*created[0], "id");

    if (playlistId.empty()) {
        if (songIds.size() > kChunk) {
            outError = trf("Playlist created, but the server returned no id — "
                           "only the first {0} tracks were added", { std::to_string(kChunk) });
        }
        return "";
    }

    if (songIds.size() <= kChunk) return playlistId;

    std::vector<std::string> rest(songIds.begin() + kChunk, songIds.end());
    if (!addToPlaylist(playlistId, rest, outError)) return "";
    return playlistId;
}

bool SubsonicCore::addToPlaylist(const std::string& playlistId,
                                 const std::vector<std::string>& songIds,
                                 std::string& outError) {
    if (playlistId.empty() || songIds.empty()) return false;
    constexpr std::size_t kChunk = kPlaylistChunkSize;
    const std::size_t chunks = (songIds.size() + kChunk - 1) / kChunk;
    NAVIDROME_LOG("Playlist", "add " + std::to_string(songIds.size()) + " ids to " +
                  playlistId + " in " + std::to_string(chunks) + " chunk(s)");

    for (std::size_t i = 0, c = 1; i < songIds.size(); i += kChunk, ++c) {
        std::string upd = "playlistId=" + enc(playlistId);
        for (std::size_t j = i; j < (std::min)(i + kChunk, songIds.size()); ++j)
            upd += "&songIdToAdd=" + enc(songIds[j]);
        std::string body = httpGet(buildURL("updatePlaylist.view", upd), outError);
        if (body.empty() || checkResponse(body, outError).isNull()) {
            NAVIDROME_ERR("Playlist", "add: chunk " + std::to_string(c) + "/" +
                          std::to_string(chunks) + " failed after " + std::to_string(i) +
                          "/" + std::to_string(songIds.size()) + " ids: " + outError);
            return false;
        }
    }
    return true;
}

bool SubsonicCore::removeFromPlaylist(const std::string& playlistId,
                                      const std::vector<int>& indexes,
                                      std::string& outError) {
    if (playlistId.empty() || indexes.empty()) return false;
    constexpr std::size_t kChunk = kPlaylistChunkSize;

    std::vector<int> sorted = indexes;
    std::sort(sorted.begin(), sorted.end(), std::greater<int>());
    const std::size_t chunks = (sorted.size() + kChunk - 1) / kChunk;
    NAVIDROME_LOG("Playlist", "remove " + std::to_string(sorted.size()) +
                  " index(es) from " + playlistId + " (highest-first) in " +
                  std::to_string(chunks) + " chunk(s)");

    for (std::size_t i = 0, c = 1; i < sorted.size(); i += kChunk, ++c) {
        std::string upd = "playlistId=" + enc(playlistId);
        for (std::size_t j = i; j < (std::min)(i + kChunk, sorted.size()); ++j)
            upd += "&songIndexToRemove=" + std::to_string(sorted[j]);
        std::string body = httpGet(buildURL("updatePlaylist.view", upd), outError);
        if (body.empty() || checkResponse(body, outError).isNull()) {
            NAVIDROME_ERR("Playlist", "remove: chunk " + std::to_string(c) + "/" +
                          std::to_string(chunks) + " failed after " + std::to_string(i) +
                          "/" + std::to_string(sorted.size()) + " indexes: " + outError);
            return false;
        }
    }
    return true;
}

bool SubsonicCore::renamePlaylist(const std::string& playlistId, const std::string& name,
                                  std::string& outError) {
    if (playlistId.empty() || name.empty()) return false;
    std::string params = "playlistId=" + enc(playlistId) + "&name=" + enc(name);
    std::string body = httpGet(buildURL("updatePlaylist.view", params), outError);
    if (body.empty()) return false;
    return !checkResponse(body, outError).isNull();
}

bool SubsonicCore::deletePlaylist(const std::string& playlistId, std::string& outError) {
    if (playlistId.empty()) return false;
    std::string body = httpGet(buildURL("deletePlaylist.view", "id=" + enc(playlistId)), outError);
    if (body.empty()) return false;
    return !checkResponse(body, outError).isNull();
}

std::vector<RadioStation> SubsonicCore::getRadioStations(std::string& outError) {
    std::string body = httpGet(buildURL("getInternetRadioStations.view"), outError);
    if (body.empty()) return {};
    auto root = checkResponse(body, outError);
    if (root.isNull()) return {};

    std::vector<RadioStation> result;
    for (auto* s : root["internetRadioStations"]["internetRadioStation"].items())
        result.push_back(parseRadioStation(*s));
    return result;
}

std::string SubsonicCore::createRadioStation(const std::string& streamUrl, const std::string& name,
                                             const std::string& homePageUrl, std::string& outError) {
    if (streamUrl.empty() || name.empty()) return "";
    std::string params = "streamUrl=" + enc(streamUrl) + "&name=" + enc(name);
    if (!homePageUrl.empty()) params += "&homePageUrl=" + enc(homePageUrl);

    std::string body = httpGet(buildURL("createInternetRadioStation.view", params), outError);
    if (body.empty()) return "";
    if (checkResponse(body, outError).isNull()) return "";
    return "";
}

bool SubsonicCore::updateRadioStation(const std::string& id, const std::string& streamUrl,
                                      const std::string& name, const std::string& homePageUrl,
                                      std::string& outError) {
    if (id.empty() || streamUrl.empty() || name.empty()) return false;
    std::string params = "id=" + enc(id) + "&streamUrl=" + enc(streamUrl) + "&name=" + enc(name);
    if (!homePageUrl.empty()) params += "&homePageUrl=" + enc(homePageUrl);
    std::string body = httpGet(buildURL("updateInternetRadioStation.view", params), outError);
    if (body.empty()) return false;
    return !checkResponse(body, outError).isNull();
}

bool SubsonicCore::deleteRadioStation(const std::string& id, std::string& outError) {
    if (id.empty()) return false;
    std::string body = httpGet(buildURL("deleteInternetRadioStation.view", "id=" + enc(id)), outError);
    if (body.empty()) return false;
    return !checkResponse(body, outError).isNull();
}

std::vector<PodcastChannel> SubsonicCore::getPodcastChannels(std::string& outError) {
    std::string body = httpGet(buildURL("getPodcasts.view"), outError);
    if (body.empty()) return {};
    auto root = checkResponse(body, outError);
    if (root.isNull()) return {};

    std::vector<PodcastChannel> result;
    for (auto* c : root["podcasts"]["channel"].items())
        result.push_back(parsePodcastChannel(*c));
    return result;
}

std::vector<PodcastEpisode> SubsonicCore::getPodcastEpisodes(const std::string& channelId,
                                                              std::string& outError) {
    if (channelId.empty()) return {};
    std::string params = "id=" + enc(channelId) + "&includeEpisodes=true";
    std::string body = httpGet(buildURL("getPodcasts.view", params), outError);
    if (body.empty()) return {};
    auto root = checkResponse(body, outError);
    if (root.isNull()) return {};

    std::vector<PodcastEpisode> result;
    for (auto* c : root["podcasts"]["channel"].items())
        for (auto* e : (*c)["episode"].items())
            result.push_back(parsePodcastEpisode(*e));
    return result;
}

std::string SubsonicCore::createPodcastChannel(const std::string& url, std::string& outError) {
    if (url.empty()) return "";
    std::string body = httpGet(buildURL("createPodcastChannel.view", "url=" + enc(url)), outError);
    if (body.empty()) return "";
    if (checkResponse(body, outError).isNull()) return "";
    return "";
}

bool SubsonicCore::deletePodcastChannel(const std::string& id, std::string& outError) {
    if (id.empty()) return false;
    std::string body = httpGet(buildURL("deletePodcastChannel.view", "id=" + enc(id)), outError);
    if (body.empty()) return false;
    return !checkResponse(body, outError).isNull();
}

std::vector<NowPlayingEntry> SubsonicCore::getNowPlaying(std::string& outError) {
    std::string body = httpGet(buildURL("getNowPlaying.view"), outError);
    if (body.empty()) return {};
    auto root = checkResponse(body, outError);
    if (root.isNull()) return {};

    std::vector<NowPlayingEntry> result;
    for (auto* e : root["nowPlaying"]["entry"].items())
        result.push_back(parseNowPlayingEntry(*e));
    return result;
}

std::vector<Bookmark> SubsonicCore::getBookmarks(std::string& outError) {
    std::string body = httpGet(buildURL("getBookmarks.view"), outError);
    if (body.empty()) return {};
    auto root = checkResponse(body, outError);
    if (root.isNull()) return {};

    std::vector<Bookmark> result;
    for (auto* b : root["bookmarks"]["bookmark"].items()) {
        Bookmark bm;
        if (parseBookmark(*b, bm)) result.push_back(std::move(bm));
    }
    return result;
}

bool SubsonicCore::createBookmark(const std::string& songId, double positionMs,
                                  const std::string& comment, std::string& outError) {
    if (songId.empty()) return false;
    std::string params = "id=" + enc(songId) +
                         "&position=" + std::to_string(static_cast<long long>(positionMs));
    if (!comment.empty()) params += "&comment=" + enc(comment);
    std::string body = httpGet(buildURL("createBookmark.view", params), outError);
    if (body.empty()) return false;
    return !checkResponse(body, outError).isNull();
}

bool SubsonicCore::deleteBookmark(const std::string& songId, std::string& outError) {
    if (songId.empty()) return false;
    std::string body = httpGet(buildURL("deleteBookmark.view", "id=" + enc(songId)), outError);
    if (body.empty()) return false;
    return !checkResponse(body, outError).isNull();
}

bool SubsonicCore::getPlayQueue(PlayQueue& out, std::string& outError) {
    out = PlayQueue{};
    std::string body = httpGet(buildURL("getPlayQueue.view"), outError);
    if (body.empty()) return false;
    auto root = checkResponse(body, outError);
    if (root.isNull()) return false;
    out = parsePlayQueue(root["playQueue"]);
    return true;
}

bool SubsonicCore::savePlayQueue(const std::vector<std::string>& songIds, const std::string& currentId,
                                 double positionMs, std::string& outError) {
    if (songIds.empty()) { outError = tr("Play queue is empty"); return false; }
    std::string params;
    for (const auto& id : songIds) {
        if (!params.empty()) params += "&";
        params += "id=" + enc(id);
    }
    if (!currentId.empty()) params += "&current=" + enc(currentId);
    if (positionMs > 0) params += "&position=" + std::to_string(static_cast<long long>(positionMs));
    std::string body = httpGet(buildURL("savePlayQueue.view", params), outError);
    if (body.empty()) return false;
    return !checkResponse(body, outError).isNull();
}

ScanStatus SubsonicCore::startScan(std::string& outError) {
    std::string body = httpGet(buildURL("startScan.view"), outError);
    if (body.empty()) return {};
    auto root = checkResponse(body, outError);
    if (root.isNull()) return {};
    return parseScanStatus(root);
}

ScanStatus SubsonicCore::getScanStatus(std::string& outError) {
    std::string body = httpGet(buildURL("getScanStatus.view"), outError);
    if (body.empty()) return {};
    auto root = checkResponse(body, outError);
    if (root.isNull()) return {};
    return parseScanStatus(root);
}

ScanStatus SubsonicCore::runLibraryScan(const std::function<void(const ScanStatus&)>& onProgress,
                                        std::string& outError) {
    ScanStatus status = startScan(outError);
    if (!outError.empty()) {
        NAVIDROME_WARN("API", "startScan failed: " + outError);
        return status;
    }
    NAVIDROME_LOG("API", "library scan started");
    while (status.scanning) {
        m_http.sleepMs(kScanPollIntervalMs);
        std::string pollErr;
        ScanStatus polled = getScanStatus(pollErr);
        if (!pollErr.empty()) {
            NAVIDROME_WARN("API", "getScanStatus failed, stop polling: " + pollErr);
            break;
        }
        status = polled;
        if (onProgress) onProgress(status);
    }
    status.scanning = false;
    NAVIDROME_LOG("API", "library scan done, count=" + std::to_string(status.count));
    return status;
}

bool SubsonicCore::scrobble(const std::string& songId, bool submission, std::string& outError) {
    if (songId.empty()) return false;
    std::string params = "id=" + enc(songId) + "&submission=" + (submission ? "true" : "false");
    std::string body = httpGet(buildURL("scrobble.view", params), outError);
    if (body.empty()) return false;
    return !checkResponse(body, outError).isNull();
}

bool SubsonicCore::reportPlayback(const std::string& songId, std::int64_t positionMs, const char* state,
                                  bool ignoreScrobble, std::string& outError) {
    if (songId.empty() || !state) return false;
    if (positionMs < 0) positionMs = 0;
    std::string params = "mediaId=" + enc(songId) + "&mediaType=song&positionMs=" +
                         std::to_string(positionMs) + "&state=" + state;
    if (ignoreScrobble) params += "&ignoreScrobble=true";
    std::string body = httpGet(buildURL("reportPlayback.view", params), outError);
    if (body.empty()) return false;
    return !checkResponse(body, outError).isNull();
}

bool SubsonicCore::submitScrobbles(const std::vector<PendingScrobble>& items, std::string& outError) {
    std::string params;
    for (const auto& p : items) {
        if (p.id.empty()) continue;
        params += "id=" + enc(p.id) + "&time=" + std::to_string(p.timeMs) + "&";
    }
    if (params.empty()) return true;
    params += "submission=true";
    std::string body = httpGet(buildURL("scrobble.view", params), outError);
    if (body.empty()) return false;
    return !checkResponse(body, outError).isNull();
}
}
