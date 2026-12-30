---
paths:
  - "src/core/Subsonic*"
  - "src/core/Json.h"
  - "src/core/NavidromeServices.cpp"
  - "src/platform/*/SubsonicClient*"
  - "src/platform/mac/MacSubsonicBrowserClient*"
  - "src/platform/win/WinHttpClient*"
  - "tests/Subsonic*"
  - "tests/JsonParserTests.cpp"
  - "tests/ClientPolicyTests.cpp"
---

# Subsonic client

- `SubsonicCore.h/.cpp` — shared Subsonic API core, SDK-free. Owns every request body: URL/auth assembly, retry loop, status-wrapper check, JSON→`navidrome::parseX`, music-folder cache, multi-library fan-out. Platform fills two seams: `IHttpTransport::getOnce()` (one GET, no retry) and `ISettingsProvider::load()`. Unit-tested (`testSubsonicCore`).
- `SubsonicClient.h/.mm` — macOS adapter over `SubsonicCore`: `MacHttpTransport` (NSURLSession, each GET in an `@autoreleasepool` because core calls come from plain `std::thread`s) + `MacSettingsProvider`, `NavidromeSendSync()` (the one semaphore-wrapped data task), raw byte paths for cover art/download, and ObjC `Subsonic*` wrappers only for what the AppKit prefs/actions still bind to (playlists, music folders, radio stations). Reach anything else through `[client core]` or `navidrome::libraryCore()`, not a new ObjC method.
- `src/platform/win/SubsonicClientWin.h/.cpp` — Windows adapter over `SubsonicCore`: `WinHttpTransport` (WinHTTP) + `WinSettingsProvider`, plus Windows-only `httpGetBinary`/`httpDownloadToFile`. Singleton facade forwarding to `m_core` (`core()` exposes it). Every WinHTTP request goes through `src/platform/win/WinHttpClient.h/.cpp` (`openWinHttpRequest` → `sendWinHttpRequest` → `winHttpStatus`/`readWinHttpBody`; crack/open/connect/headers live there once).
- `SubsonicTypes.h` — umbrella over the SDK-free topic headers, which every consumer still reaches through it: `SubsonicModels.h` (API data types, `PlayStats` from `PlayStats.h`, `StarKind`/`AlbumListType`, `ServerInfo` + OpenSubsonic extensions, `PlayQueue`), `TrackTags.h` (`TrackTags`/`ReplayGain` carried by `Song`, `BrowserNode` and `TrackURI`; `sanitizeReplayGain`, `trackTagMetaFields`), `SubsonicErrors.h` (`ErrorKind`/`Error`, `navidrome::retry`), `TrackUri.h` (URI codec `TrackURI`/`buildTrackURI`/`parseTrackURI`, percent-encode/decode, `resolveArtId`/`rawQueryParam`, `sanitizeFileName`), `LibraryFilter.h` (multi-library fan-out helpers), `Json.h` (`json::Value`/`json::parse()`), `SubsonicParsers.h` (Subsonic mappers `parseSong`/`parseAlbum`/…, lyrics parsers + `lyricsCache()`, `parseSubsonicResponse()`). The umbrella itself keeps the small leftovers: stream/transcode options, `scrobbleSubmitThreshold()`, header-line parsing, `ScrobbleTracker`, `BrokenTrackRegistry`/`brokenTrackRegistry()` (session-scoped dead-track set backing `skipTrack`), `SessionEnv`. Put a new SDK-free helper in the topic header it belongs to (or a new one, `#include`d from the umbrella in dependency order), not in the umbrella.
### Subsonic feature surface (both platforms)

| Feature | Endpoint(s) | Surfaced as |
|---|---|---|
| Scrobbling | `scrobble.view` | `play_callback_static`; `submission=false` on new track, `true` at `min(240s, length/2)`; gated on `cfg_scrobble`. A failed submission is queued and resent later with `time=` (see the `docs/agents/rules/` files) |
| Search | `search3.view` | Search field: results grouped under Artists / Albums / Songs (`searchNodes()`) |
| Server profiles | (none, client-side) | *Preferences › Tools › Navidrome* › **Server:** list + Add…/Remove; one active server |
| Smart lists | `getAlbumList2.view`, `getStarred2.view` | Category nodes above artist list |
| Server playlists | `getPlaylists.view`, `getPlaylist.view` | "Playlists" category node |
| Playlist upload/CRUD | `createPlaylist.view`, `updatePlaylist.view`, `deletePlaylist.view` | Context menu items |
| Genres | `getGenres.view`, `getSongsByGenre.view` | "Genres" category node |
| Decades | `getAlbumList2.view` `type=byYear` (`fromYear`/`toYear`, paged ×500) | "Decades" category node → one node per decade → that decade's albums sorted by artist |
| Favorites | `star.view`/`unstar.view` | Star/Unstar menu, `★` prefix |
| Ratings | `setRating.view`, `getSong.view`, `getAlbum.view` | Rating submenu; exported to playlists as `NAVIDROME_RATING`/`NAVIDROME_STARRED` |
| Play counts | (fields of every song) `playCount`, OpenSubsonic `played` | Exported to playlists as `NAVIDROME_PLAY_COUNT`/`NAVIDROME_LAST_PLAYED` (see the `docs/agents/rules/` files) |
| Transcoding | `stream.view` `format`/`maxBitRate` | Two prefs combo boxes; option lists in `navidrome::streamFormatOptions()`/`maxBitrateOptions()` |
| Download originals | `download.view` | Context menu, folder picker, never transcoded |
| Bookmarks | `getBookmarks.view`, `createBookmark.view`, `deleteBookmark.view` | File-menu bookmark, "Bookmarks" category, resume on play |
| Internet radio | `getInternetRadioStations.view` + CRUD | "Radio" category node + dedicated prefs sub-page |
| Podcasts | `getPodcasts.view` (list + episodes), `createPodcastChannel.view`, `deletePodcastChannel.view` | "Podcasts" category node → channel nodes → episode nodes; Subscribe/Unsubscribe context menu (no update endpoint) |
| Now Playing | `getNowPlaying.view` | "Now Playing" category node, songs annotated with `user · Nm ago` |
| Server capabilities | `ping.view`, `getOpenSubsonicExtensions.view` | `SubsonicCore::capabilities()` (session cache), Copy Diagnostics |
| Library scan | `startScan.view`, `getScanStatus.view` | **Rescan** button under the "Rescan Navidrome Library" heading of the main prefs page, polls every `kScanPollIntervalMs` (1.5s) |
| Instant Mix | `getSonicSimilarTracks.view` (song seed, when the `sonicSimilarity` extension is advertised), else `getSimilarSongs2.view` | Browser context menu (song/album/artist) + foobar playlist context menu (Navidrome › Instant Mix): dedicated "Instant Mix" playlist, replaced each time, seed song first |
| Sonic Path | `findSonicPath.view` (`startSongId`/`endSongId`/`count`) | foobar playlist context menu (Navidrome › Sonic Path), shown with ≥2 Navidrome tracks selected: a new playlist morphing from the first selection to the last through audio-similar tracks. Needs a server with the `sonicSimilarity` extension (reports a helpful error otherwise) |
| AudioMuse-AI | (not Subsonic) `POST /api/clap/search`, `/chat/api/chatPlaylist`, `/api/alchemy`, `/api/recording_search/by_track` + `/smart_fade`, `GET /api/recording_search/transition` (both answer formats) on the AudioMuse server | File › AudioMuse-AI › Text Search… / Instant Playlist…; Song Alchemy and Smart Fade in the playlist + browser context menus; Smart Fade's beat-matched mix is the DSP *Navidrome Smart Fade (AudioMuse-AI)*; *Preferences › Tools › Navidrome › AudioMuse-AI* |
| Random Mix | `getRandomSongs.view` | Context menu item (not a category node — see `browser.md`) |
| Track tags + ReplayGain | (fields of every song) `displayAlbumArtist`/`albumArtists`, `discNumber`, `genres`/`genre`, `displayComposer`, `bpm`, `musicBrainzId`, `replayGain` | Meta fields `album artist`, `discnumber`, `genre` (multi-value), `composer`, `bpm`, `MUSICBRAINZ_TRACKID`; foobar2000 ReplayGain info |
| Audio properties | (fields of every song) `bitRate`, `samplingRate`, `bitDepth`, `channelCount` | Technical info `bitrate`, `samplerate`, `bitspersample`, `channels` (`trackTechInfoFields`); replaced by the stream's own values while playing (`captureStreamInfo`) |
| Seek in transcoded streams | `stream.view` `timeOffset` (OpenSubsonic `transcodeOffset`) | `TrackDecoder::seek` reopens the stream when the decoder can't seek |
| Play queue | `getPlayQueue.view`, `savePlayQueue.view` | File › Save Play Queue to Navidrome / Restore Play Queue from Navidrome (shared `NavidromePlayQueue.cpp`) |
| Local playback | `getSong.view` `path` (needs Report Real Path on the player) | *Preferences › Tools › Navidrome › Local Playback*: `server path=local path` lines; `TrackDecoder::openLocal` plays the mapped file, falls back to the stream |
| Offline copies + prefetch | `download.view` (pinned), `stream.view` (prefetch) | Browser + playlist context menu Make Available Offline / Remove Offline Copy; *Advanced › Tools* prefetch toggle + MB limit; `TrackDecoder` plays the local copy first |
| Last.fm API key | (none, client-side) | *Preferences › Tools › Navidrome › Last.fm API key*: enables the Artist Info last.fm fallback |
| UI language | (none, client-side) | *Preferences › Tools › Navidrome › Language* (Automatic / English / Español / Português / 中文 / 日本語 / Français / Deutsch / Русский), restart to apply |
| Lyrics | `getLyricsBySongId.view` (when `songLyrics` isn't known-absent), fallback `getLyrics.view` | Both: **Navidrome Lyrics** panel (synced line highlight; Mac `ui_element_mac`, Windows DUI element + Columns UI panel). Windows also: ESLyric searcher script. Both: `navidrome_lyrics_api`. Both: lyrics in track metadata (`%syncedlyrics%`/`%lyrics%`) for any player that reads them from tags |
| Artist Info | `getArtistInfo2.view`, fallback last.fm `artist.getinfo` (not Subsonic) | Context menu item on an artist row → modal (biography + last.fm link); an empty server biography is looked up on last.fm directly (`artistInfoForDisplay`) |
| Album Info | `getAlbumInfo2.view` | Context menu item on an album row, or a song row (its album, `albumInfoTarget()`) → modal (last.fm notes + link); text via the shared `formatInfoText()` Artist Info also uses |
| Top Songs / Similar Artists | `getTopSongs.view` (by artist name), `getArtistInfo2.view` | Two synthetic child nodes under every Artist node |
| All Songs | `search3.view` (empty query, `songOffset` paged ×500) | Enqueue-only category node (never expands) — whole library in one Add/Play |
| Hide tree sections | (none, client-side) | *Preferences › Tools › Navidrome › Browser Sections*; `cfg_browser_hidden_categories` |
| Multi-library filter | `getMusicFolders.view`; `musicFolderId` on list endpoints | *Preferences › Media Library › Navidrome › Libraries*; fan-out+merge when filter active |

Playlist mutations chunk **50 ids/request** (`kPlaylistChunkSize`) — Windows' URL buffer is 4096 wchars.

`getGenres.view` reports name in field **`value`**, not `name` — no genre id, so `NavidromeNode.id` for a genre row is the genre string.

Credentials persist via `cfg_string`. Password sent via Subsonic token auth (md5 of password+salt).

- **JSON responses are a real DOM (`navidrome::json`, `SubsonicTypes.h`) — walk the full path**, e.g. `root["searchResult3"]["album"].items()`. No substring key scanning (the old Windows scanner matched a key anywhere in the body, giving false hits through nesting levels). `.items()` unwraps Subsonic's single-element-array-collapsed-to-object. `checkResponse` returns Null on failure (`.isNull()`). Parser rejects trailing content after the top-level value.
- **`songIndexToRemove` is positional, evaluated per request** — send removals highest-index-first, or earlier removals shift later indices (silent wrong-track deletion at >50 removals, where chunking makes it worse).
- `createInternetRadioStation.view` never echoes the new id back — both clients always return `""` on success; callers must check the error output, not treat empty-return as failure.
- **Optional endpoints are gated on `SubsonicCore::capabilities()`, not discovered by error.** `serverInfo()` = `ping.view` (+ `getOpenSubsonicExtensions.view` when `openSubsonic` is true) → `ServerInfo` with `extensions` + `extensionsKnown`; `capabilities()` caches it per server URL for the session (a server switch re-probes; a failed probe caches nothing — unknown, the caller keeps its old trial-and-error path). Use `caps.lacksExtension("x")` (a *known* no) to skip an endpoint, never `!hasExtension` (that is also true while unknown). A plain Subsonic server counts as known-with-none. The first probe per server writes a `NOTE Env server: … ; extensions: …` line, and Copy Diagnostics lists the extensions. Readers: lyrics (`songLyrics`) and seek-by-reopen (`transcodeOffset`, via `canSeekByTimeOffset()`).
- **Proxy = foobar2000's own *Preferences › Networking* setting, read per request** (`ProxySettings.h` parses it, `currentProxyConfig()` in `NavidromeSettings.cpp` reads it). The SDK has no API for it: the core keeps it in two undocumented `configStore` keys, the same on Windows and macOS, found by diffing `config.sqlite` around a change: `cfg_var.2E0D3BBF-…` (int: 0 none, 1 custom, 2 or missing = system) and `cfg_var.39B672B5-…` (`[user:pass@]host:port`). Windows: none → `NO_PROXY`, system → `AUTOMATIC_PROXY` (`DEFAULT_PROXY` is `netsh winhttp`'s setting, not the system's: issue #65), custom → `NAMED_PROXY` plus a 407 answered with `WinHttpSetCredentials` whose scheme is then sent up front. macOS: `NavidromeSessionCache` rebuilds the `NSURLSession` when the setting changes and a delegate answers the proxy challenge; a rejected login cancels the challenge (rejecting it or default handling hang until the 15 s timeout) and `NavidromeProxyAwareError` turns that cancel into `HTTP 407`. Paths through foobar2000's `http_client` (stream, offline cache, Last.fm) already follow the setting. Test with `make test-proxy-up` (tinyproxy, README).
- **Unified HTTP error model:** `navidrome::ErrorKind`/`Error` in `SubsonicTypes.h`. `isRetryable()` covers `Network`/`Timeout`/`RateLimited`/`ServerError`; every retry loop on both platforms shares the same policy via `navidrome::retry` (`kMaxAttempts`=3, `again()`, jittered backoff `backoffMs()` = `300ms·n + jitter[0,200)`) — never reimplement a local max-attempts constant or backoff formula, share the namespace instead. `Auth` outcomes print a once-per-session console warning (`navidrome::warnAuthRejectedOnce()`, `main.cpp`, called from both transports' `onAuthRejected()`). The main JSON request path retries inside `SubsonicCore.cpp`'s loop (jitter from `IHttpTransport::jitterMs()`, a default `std::mt19937` impl neither platform overrides). Outside that path, the two platforms diverge by design: Windows' `httpGetBinary`/`httpDownloadToFile` (WinHTTP, `WinHttpHandle` RAII wrapper) get RAII+logging but no retry — cover art is cached/best-effort, downloads are user-initiated with visible errors; macOS's `-dataForURL:` (the separate bare-byte cover-art fetch) *does* retry, but through the same `navidrome::retry` primitives via the client's own `_transport` — no local reimplementation.
- **Subsonic errors on `stream.view`/`download.view` arrive as HTTP 200 with a JSON (or XML) body**, e.g. code 70 for an unknown id, so a download "succeeds" with a 180-byte error document. `offline::Store::commit` reads the head of every `.part` and refuses anything that looks like a `subsonic-response` (`serverErrorInBody()`, tested), so the cache never holds a non-audio file. Found on the first real run, when every test-server id was unknown to the production server.
