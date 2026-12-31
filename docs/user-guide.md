# foo_navidrome user guide

Settings, everyday use, lyrics, the Media Library, Instant Mix and AudioMuse-AI, updates and bug reports.

## Updates

Once a day, shortly after foobar2000 starts, the component looks for new releases of Panels UI, JS
Panel and Navidrome (the ones you have installed) and shows what changed. **Yes** downloads each
release, checks it against the SHA-256 checksum GitHub publishes for it, and leaves it for
foobar2000 to install at its next start; then it offers to restart foobar2000. *Don't remind me
about these versions* skips those releases until a newer one comes out. *File › Navidrome › Check
for updates...*, or the **Check for updates...** button under Logs and Troubleshooting on the
Preferences › Tools › Navidrome page, checks right away, and *Check for updates automatically* in
that menu turns the daily check off (for all three components). It works on Windows (x86, x64,
ARM64) and macOS, for components installed from foobar2000's Components page; a development build
doesn't check by itself.

## Configuration

1. Open **Preferences › Tools › Navidrome**
2. Enter your server URL (e.g. `http://navidrome.local:4533/`)
3. Enter your username and password
4. Click **Test Connection** — you should see "Connected!"

To use more than one server, click **Add…** next to **Server:**, give it a
name, and fill in its URL and login: each server keeps its own URL, username,
password, custom headers and library selection. Pick a server in the **Server:**
list to switch to it; open browsers reload. **Remove** deletes the selected
server's saved login. The server you had configured before upgrading shows up
under its host name. Tracks already in your playlists don't record which server
they came from: they play from the selected server, so tracks from another
server play again once you switch back to it.

Instead of a password you can authenticate with a **Navidrome API key**. These
are revocable, per-player keys added in **Navidrome 0.65**: open your Navidrome
account › **Players**, create a key and paste it into the **API key** field. It
is an alternative to the password, not an addition — the Subsonic protocol
rejects sending both — so while the field holds a key the user name and password
are ignored and greyed out. Clear the field to go back to password login. The
key is masked like the password and never appears in the log or Copy
Diagnostics. It round-trips with each server profile.

foo_navidrome follows foobar2000's own proxy setting (**Preferences ›
Networking › Proxy server**), on Windows and macOS: **No proxy** connects
directly, **Use system proxy settings** (the default) uses the system's proxy,
and **Specify proxy address** sends every request through that HTTP proxy,
`hostname:port` or `username:password@hostname:port` for a proxy that asks for a
login. A change applies to the next request, with no restart. Copy Diagnostics
reports which of the three is in use, never the address or the login.

## Local playback

Tracks are normally streamed from the server. **Preferences › Tools › Navidrome ›
Local Playback** makes them play from files this PC can reach (a local disk, or
an SMB share mounted as a drive letter), while tags, ratings, play counts,
scrobbling, cover art and lyrics still come from Navidrome. Local playback reads
the stored file, so a **Stream as** transcoding setting is bypassed on purpose.

1. In Navidrome's web UI open *Settings › Players*, find the player named
   `foo_navidrome` and turn on **Report Real Path** (or set
   `ND_SUBSONIC_DEFAULTREPORTREALPATH=true`, so new players start with it on).
2. In foobar2000 open *Preferences › Tools › Navidrome › Local Playback* and tick
   **Play from local files when available**.
3. Add one line per library: the server path Navidrome reports, then `=`, then
   the matching folder as this PC sees it. For example:

```
/music=D:\Music
```

Servers that report paths relative to their music folder, such as LMS and gonic
(`album1/song1.flac` for `/media/music/album1/song1.flac`), need no Report Real
Path: add a line with nothing before the `=`, followed by that music folder as
this PC sees it, e.g. `=D:\Music` (on macOS `=/Volumes/Music`). It applies to
relative paths only. Navidrome without Report Real Path also sends relative paths,
but in its own naming rather than the real layout, so turn the setting on instead.

Lines starting with `#` are ignored, blank lines are skipped, and LF or CRLF line
endings both work. A trailing separator on either side is optional. The server
path must end at a directory boundary, and the longest matching prefix wins, so
`/music2` is used before `/music` and `/musicvideo` does not match `/music`.

The mapping must point at the same files, not just at a path that happens to
exist: a mapped file that is a different recording plays the wrong track. Tracks
whose mapped file exists play from disk; tracks with no mapping or no file keep
streaming, and every fallback is logged. DSD files are handed to foobar2000's
DSF input like any other local file, so whether they play as native DSD depends
on foobar2000's output settings, not on this component. The setting is off by
default.

Local playback still needs the server: the real path of each track comes from
Navidrome, so with the server unreachable tracks don't play from disk either.
On macOS a mapping looks like `/music=/Volumes/Music`. If the log says Navidrome
sent a relative path that no mapping covers, **Report Real Path** is still off for
the `foo_navidrome` player.

## Usage

Three ways to open the browser:
- **File › Open Navidrome Browser**
- **Preferences › Media Library › Library viewers › Navidrome › Activate**
- As a panel in your layout, always open: on Windows (Default UI) enable *View › Layout › Enable layout editing mode*, right-click an element › *Replace UI Element…* (or add a splitter first) and pick **Navidrome Browser** under *Media Library Viewers*; with Columns UI turn on *Live layout editing* (toolbar button, or *Preferences › Columns UI › Layout*), right-click a panel › *Add before/after* › *Panels* › **Navidrome Browser**; on macOS open *View › Layout › Edit Layout…* and add a `navidrome` line where you want the panel (names are case-insensitive)

Then:
- Expand an artist to see albums, expand an album to see songs
- Expand a smart list (★ Starred, Recently Added, Most Played, Recently Played, Random Albums), **Decades**, **Genres** or **Playlists** to browse without digging through artists
- Select one or more items (Ctrl/Shift+click; Cmd/Shift on macOS) and click **Add to Playlist** or **Play Now**
- Select **All Songs** and click **Add to Playlist** to load the whole library
- Double-click a song to play it immediately (replaces the active playlist, like Play Now)
- Use the search field to search across your library; **×** or **Esc** clears it
- Right-click for **Star / Unstar**, a **Rating** submenu (None, 1-5 stars), **Send Active Playlist to Navidrome** and **Download Original Files…**

Any of those actions work on whole albums or artists too — the component expands
the selection to tracks for you. Ratings apply to songs only, which is what
Subsonic supports.

The list keeps itself current: reopening a browser window that has been closed
for more than 30 minutes reloads it from the server, and if **Add to Playlist** /
**Play Now** finds nothing because the server rescanned its library since the list
loaded (old artist/album ids), the list reloads by itself and asks you to select
again. Whenever Add/Play can't load some or all of the tracks, an error window
explains what happened, shows the server's error and suggests **Refresh**, which
still reloads the list on demand.

### Play queue sync

Subsonic keeps one play queue per user on the server, which phone and desktop clients use to
hand playback over to each other. **File › Save Play Queue to Navidrome** saves the playlist
that's playing (or the active one, with its focused track, when nothing plays) together with
the position in the current track. Items that aren't Navidrome tracks are skipped, and a
playlist longer than 100 tracks is saved as the 100 starting at the current one.

**File › Restore Play Queue from Navidrome** reads the saved queue, puts it in a playlist
called *Navidrome Play Queue* (replaced each time) and starts playing the saved track at the
saved position. Tracks added this way carry the same tags as tracks added from the browser.

Tracks added before this version don't have the new tags (album artist, disc, genre,
ReplayGain, bitrate, sample rate, …) in their playlist entry; add them again from the browser to pick them up.

### Showing ratings in the playlist

The server-side rating and favorite flag travel with the track into foobar's
playlist, as the title-formatting fields `%navidrome_rating%` (1-5) and
`%navidrome_starred%` (`1` when starred). Add a column for them under
*Preferences › Display › Playlist View › Custom Playlist Columns*:

| Name | Pattern |
| --- | --- |
| Navidrome Rating | `$if(%navidrome_rating%,$repeat(★,%navidrome_rating%),)` |
| Navidrome Starred | `[%navidrome_starred%]` |

Both fields are absent for unrated / unstarred tracks, so `$if()` and
`[%navidrome_rating%]` behave as you would expect. They are deliberately not
called `%rating%` — that name belongs to foobar2000's own Playback Statistics,
which stores a separate local rating.

Playlist entries follow the server. The value in the playlist is refreshed in
place — same entry, no duplicate — whenever the component learns a newer one:

- **you rate or star a track** from the browser's right-click menu
- **you open the album** in the browser (or search, or expand a playlist or
  genre) — the browse response already carries the current values, so this costs
  no extra request
- **the track starts playing** — one lookup per played track. This is how a
  rating you changed in the Navidrome web UI reaches a playlist you never
  browsed.

- **foobar2000 starts** — a full refresh of every playlist, so a rating column
  can be sorted on rather than being right only for the tracks you happened to
  play. This is grouped by album: one request per distinct album across all
  playlists, not one per track. An album-shaped playlist costs a handful of
  requests; one spanning your whole library costs as many as it has albums, so
  it can be turned off under *Preferences › Advanced › Tools › Navidrome:
  refresh ratings on startup*.

**Upgrading:** tracks that were already in a playlist before this version don't
carry the album id the startup refresh groups by, so that one pass skips them
and says how many it skipped. They are not stuck — the other three triggers
still reach them, and opening their album in the browser updates them
immediately, no re-adding needed. Re-adding a track is only needed if you want
that entry to take part in the *startup* pass as well, since the album id is
written into the URI when the track is added.

### Showing play counts in the playlist

The server's play count and last-played date are exported the same way, as
`%navidrome_play_count%` and `%navidrome_last_played%`
(`YYYY-MM-DD HH:MM:SS`, your local time; the date needs a server that reports
OpenSubsonic's `played` field, as current Navidrome does). Both are absent for tracks never played. Add them as custom
columns, e.g. `[%navidrome_play_count%]`, in any UI: the Default UI's playlist
view, Columns UI, or a skin.

They are refreshed by the same triggers as ratings (opening the album or
searching, the track starting to play, the startup pass), and once more right
after a play is scrobbled, so the count includes the play you just made.
Rating or starring a track keeps the counts it already shows.

These are separate from foobar2000's own `%play_count%` / `%last_played%`
(Playback Statistics): another component can't write those, so both sets live
side by side. Plays made in foobar2000 are scrobbled to Navidrome (when
scrobbling is on), so the Navidrome count includes them. The counts aren't
written into the track's URI, so a forced *Reload info* clears them until the next
refresh.

### Managing server playlists

The right-click menu edits the playlists stored on Navidrome, not just foobar's
local ones:

- **Add to Navidrome Playlist ▸** lists every playlist on the server; pick one to
  append the selection to it, or **New Playlist…** to create one from the
  selection.
- **Remove from Playlist** works on song rows sitting inside a **Playlists ›
  <name>** node — that's where a track has a position on the server to remove.
- **Rename Playlist…** / **Delete Playlist…** act on a selected playlist row.
  Deleting removes it for every client; the tracks themselves are untouched.

### Streaming quality

*Preferences › Tools › Navidrome* has two settings that apply to every track:

- **Stream as** — `Server default` leaves it to Navidrome's own transcoding
  rules, `Original (no transcoding)` always sends the stored file, or pick a
  target format to have the server transcode on the fly: MP3, Opus, AAC,
  FLAC or WAV. While a track plays, the codec foobar2000 shows is the one
  actually streamed (e.g. Opus), on the first play and on replays alike.
- **Max bitrate** — a kbps ceiling the server may not exceed. Ignored when the
  stream isn't being transcoded, and when the target is lossless.

> **The server has to be able to produce the format you pick.** Navidrome ships
> transcodings for MP3, Opus and AAC only. To use **FLAC** or **WAV**, add a
> matching transcoding under *Navidrome › Settings › Transcoding* first —
> otherwise the server ignores the request and sends the original file.
>
> Lossless targets aren't about saving bandwidth (WAV is bigger than almost any
> source): they're for playing formats foobar2000 can't decode itself, by having
> the server convert them without quality loss.

Both take effect on the next track; nothing needs restarting. **Download
Original Files…** ignores them by design — downloads are always the file as
stored on the server.

Plays are reported to the server as you listen (`scrobble.view`): "now playing"
when a track starts, then a play once half of it — or four minutes, whichever
comes first — has been heard. Turn it off with **Report plays to Navidrome
(scrobbling)** in *Preferences › Tools › Navidrome*. When the server can't be
reached, the play is saved in `foo_navidrome-scrobbles.tsv` in the foobar2000
profile (up to 2000 plays, oldest dropped first) and sent with the time it was
heard once the server answers again: at the next start, or when the next track
reports "now playing".

Tracks land in the playlist as `navidrome://track/<id>?...` URIs. The component resolves these to the current HTTP stream when playback starts, so your playlists keep working if you change credentials or move the server.

### Offline playback

Every Navidrome track is checked against a local cache before it is streamed:
when a copy is there, it plays from disk, seeks instantly and needs no server.
The cache lives in the foobar2000 profile, under `foo_navidrome-cache/`, in two
parts:

- **Pinned copies** (`pinned/`) — right-click songs, albums, artists or
  playlists in the browser, or tracks in a foobar2000 playlist (right-click ›
  *Navidrome*), and pick **Make Available Offline**. The original files are
  downloaded (`download.view`, like *Download Original Files…*) with a progress
  window you can abort. They stay until you pick **Remove Offline Copy** on the
  same tracks; nothing ever evicts them. On Windows, the copy of a track that's
  playing can't be deleted while it's open: it's removed right away from
  foo_navidrome's point of view and deleted from disk when that track stops.
- **Prefetch** (`prefetch/`) — off by default. Turn it on in *Preferences ›
  Advanced › Tools › Navidrome: prefetch the next track to a local cache*.
  While a track plays, the next two are downloaded in the background, in the
  current *Stream as* format, so they start without buffering and survive a
  dropped connection. The next tracks are known when foobar2000 plays in order:
  the playback queue, then the following playlist entries with the *Default* or
  *Repeat (playlist)* order (shuffle and random orders can't be predicted, so
  nothing is prefetched there). *Navidrome: prefetch cache size (MB)* (default
  1024) caps this part; the oldest files go first, and the two newest are always
  kept. Turning prefetch off empties it at the next start.
- **Warm-up** — on by default. *Preferences › Advanced › Tools › Navidrome:
  warm up the next track for an instant start*. When prefetch is off, the first
  part of the next track (about 1 MB) is fetched in the background a little
  before it is needed. This primes the server's transcode and keeps the
  connection warm, so the track starts almost instantly without downloading it
  whole. It predicts the next track the same way prefetch does, and does nothing
  for a track that already has an offline or prefetched copy. When full prefetch
  is on it is not needed, since prefetch already fetches the whole track.

Ratings still need the server. Plays of an offline track are reported once the
server is reachable again (see scrobbling above). *Copy Diagnostics*
reports how many files each part holds and their size, and whether warm-up is on.

### Language

The component's windows, menus, preferences and messages are in **English**, **Spanish**,
**Portuguese** (Brazilian), **Chinese** (Simplified), **Japanese**, **French**, **German** or
**Russian**. By default it follows the system language (macOS: the first
preferred language; Windows: the display language). To pick one, set
*Preferences › Tools › Navidrome › Language* and restart foobar2000. Log lines
and *Copy Diagnostics* stay in English, since they're pasted into bug reports.

### Last.fm API key

*Artist Info* shows the biography Navidrome gets from last.fm. Navidrome asks
last.fm by the exact artist name, so an artist stored as *Jackson, Michael* or
*Beatles, The* comes back with "No biography available.". With a last.fm API
key in *Preferences › Tools › Navidrome › Last.fm API key*, foo_navidrome then
asks last.fm itself, with the stored name and last.fm's name correction first,
then as *Michael Jackson* / *The Beatles*.

The key is free: sign in to last.fm, open
[last.fm/api/account/create](https://www.last.fm/api/account/create), fill in an
application name and contact email, and paste the **API key** it shows (not the
shared secret). The field is masked like the password, and the key never
appears in the log or in Copy Diagnostics. With the field empty nothing is sent to last.fm. With a key, only
the artist name and the UI language are sent, from your computer; your server's
custom headers never are. *Top Songs* and *Similar Artists* still come from the
server.

## Lyrics (Windows)

foo_navidrome has its own **Navidrome Lyrics** panel on Windows:

1. Add it to your layout: Default UI — *View › Layout › Enable layout editing mode*, right-click › *Replace UI Element…* › **Navidrome Lyrics**; Columns UI — *Live layout editing*, right-click › *Add after* › *Panels* › **Navidrome Lyrics**.
2. Play a track that foo_navidrome added (a `navidrome://track/<id>` URI). The panel follows the now-playing track: with synced lyrics the current line is bold and kept centred (scroll by hand and it waits a few seconds before following again), otherwise the lyrics show as plain text. Right-click › **Copy lyrics** puts them on the clipboard. It uses foobar2000's colours and font and follows Dark Mode.

The lyrics come from the same lookup as the macOS panel below. If you'd rather use [ESLyric](https://github.com/ESLyric/release), that keeps working too:

### ESLyric (optional)

foo_navidrome can also feed lyrics into [ESLyric](https://github.com/ESLyric/release), a separate foobar2000 component that displays synced/plain lyrics panels. For ESLyric, foo_navidrome generates the config + lookup script ESLyric needs to talk to your Navidrome server.

1. Download the latest ESLyric release from **https://github.com/ESLyric/release** and install it the same way as foo_navidrome (drag the `.fb2k-component` onto foobar2000). Match the architecture to your foo_navidrome install (x64 / ARM64EC).
2. Open **Preferences › Tools › Navidrome** once and click **OK**/**Apply** — even with no changes, this is what makes foo_navidrome (re)generate the ESLyric config/script for your current server + credentials. It also runs automatically on every foobar2000 startup once ESLyric is detected, and again whenever you save Custom Headers.
3. Add the ESLyric panel to your layout (Default UI / Columns UI element picker).
4. Play a track that foo_navidrome added (a `navidrome://track/<id>` URI). ESLyric calls Navidrome's `getLyricsBySongId.view` for that song, falling back to the classic artist/title `getLyrics.view` lookup on servers that don't support by-id lookup. Synced lyrics are converted to LRC timing when the server provides them.

Generated files live under your foobar2000 profile:

```
%APPDATA%\foobar2000-v2\eslyric-data\scripts\lib\foo_navidrome\config.js   # server URL + Subsonic token — never your raw password
%APPDATA%\foobar2000-v2\eslyric-data\scripts\searcher\navidrome.js        # the lyrics-fetching script
```

Don't hand-edit them — they're overwritten on the next config save/startup. If ESLyric isn't installed, foo_navidrome silently skips this step (check **View › Console** for a one-line "not detected" note on startup).

## Lyrics (macOS)

ESLyric doesn't exist on macOS, so foo_navidrome ships its own lyrics panel:

1. **View › Layout › Edit Layout…** → add a `navidrome-lyrics` line wherever you want the panel.
2. Play a track that foo_navidrome added (a `navidrome://track/<id>` URI). The panel follows the now-playing track.

Lyrics come from Navidrome's `getLyricsBySongId.view` (embedded or sidecar `.lrc` lyrics on the server). When the server has timings, the current line is highlighted and kept centred as the song plays; otherwise the lyrics show as plain text. On servers without that endpoint it falls back to the classic artist/title `getLyrics.view` lookup. Lyrics are cached for the session, so replaying a track doesn't refetch. Windows' panel works the same way.

Other components can read the same lyrics through the `navidrome_lyrics_api` service (both platforms). [foo_ui_panels](https://github.com/santiagorod92/foo_ui_panels)' lyrics panel uses it, so Panels UI skins show your server's lyrics on Windows and macOS.

## Lyrics in any player that reads tags

Besides the **Navidrome Lyrics** panel and the ESLyric bridge, foo_navidrome can expose a track's lyrics as ordinary metadata: `%syncedlyrics%` when the text is time-stamped, `%lyrics%` otherwise. The panel and ESLyric each ask Navidrome for the lyrics themselves; here they travel with the track, so any player that renders lyrics from a track's metadata shows them without a lookup of its own. Nothing is written to your audio files or their tags.

The text comes from Navidrome's `getLyricsBySongId.view`, the same source the panel uses (embedded or sidecar `.lrc` lyrics on the server). When the server offers the OpenSubsonic `songLyrics` v2 enhanced set, word-level timings survive as `<mm:ss.xx>` stamps inside each line, and a server translation (`kind: translation`, e.g. from a TTML source) is added to the lyrics. **Translations:**, just below that switch, sets where it goes. *Under the original line (same timestamp)*, the default, is the layout bilingual `.lrc` files use, and suits viewers that show lines sharing a timestamp together. *At the next line's timestamp* puts each translation just before the next original line, with that line's time (the last one a second past the end of the track), so a viewer that shows every line on its own doesn't highlight the translation together with its original. Pick whichever your lyrics viewer shows correctly; a change applies the next time a track is played.

A `navidrome://` track has no file of its own, so its info is built when it is opened for playback. **Preferences › Tools › Navidrome › Add Navidrome lyrics to the track's metadata** is off by default: turn it on and a track's lyrics are attached to its metadata when it starts playing. The lyrics of the next track are fetched while the current one plays; a track started by hand whose lyrics aren't known yet waits up to a second for them. If the server doesn't answer, foo_navidrome stops waiting for a minute so playback isn't slowed down. The lyrics stay in the track's info until it's played again with the switch off. Nothing is written to your audio files.

## Navidrome in the Media Library

foobar2000 2.26.4, on Windows and macOS, lets the Media Library's network location dialog take the URL of a component's own network filesystem ([asked for on Hydrogenaudio](https://hydrogenaudio.org/index.php/topic,130284.0.html)), and foo_navidrome provides one for `navidrome://`. The server's songs then become part of foobar2000's own Media Library, like a local music folder: Album List, the library search, autoplaylists and anything else that reads the library sees them.

1. **Preferences › Media Library**: on Windows the **+ Network** button beside *Music folders*; on macOS *Music Folders*, the **⋯** button › **Add Network Location…**
2. Address: `navidrome://` followed by any name, e.g. `navidrome://navidrome.example.local`. The name is only a label: the songs always come from the server set in *Preferences › Tools › Navidrome*, and the user name and password fields of that dialog aren't used.
3. **Add**. foobar2000 scans the folder: one request per 500 songs, then each song's tags are read from foo_navidrome's own data, without downloading anything.

The folder is laid out as *Album artist / Album / `01. Title.flac`* (on a multi-disc album every track carries its disc, `1-01. …`, `2-01. …`, so sorting by path keeps the discs in order), so Album List's *by folder structure* view reads like a local collection. To use the path the server reports for each song instead (`getSong`'s `path`: your own folder layout on LMS and gonic, Navidrome's own naming, or the real file path with **Report Real Path** on), set **Preferences › Tools › Navidrome › Library paths** to **Server path** and rescan the folder; a song the server sends no path for keeps the *Album artist / Album* name. Playing, rating, lyrics and scrobbling work as for any Navidrome track. foo_navidrome keeps the list behind those names in `foo_navidrome-library.tsv` in the foobar2000 profile, so the library survives a restart without asking the server.

- **Refresh by hand.** foobar2000 doesn't watch a network folder: after adding or removing music on the server, use *Library › Rescan folders* on Windows, or select the folder in *Music Folders* and use **⋯ › Rescan** on macOS (and Navidrome's own **Rescan** first, if the server hasn't scanned yet). The first scan of a large library takes a minute or two before Album List shows it.
- **One Navidrome folder.** Adding a second `navidrome://` folder with another name would list the same server again, so each scan keeps only the folder scanned last; remove the old one from the list.
- **One source of truth.** Once the Media Library has the Navidrome folder, [Panels UI](https://github.com/santiagorod92/foo_ui_panels) and [JS Panel](https://github.com/santiagorod92/foo_js_panel) take the server's songs from it and stop adding the server's list on their own, so every song shows up once. The Navidrome Browser, Instant Mix, the biography and the lyrics panels keep talking to the server.

## Instant Mix and AudioMuse-AI

[AudioMuse-AI](https://github.com/NeptuneHub/AudioMuse-AI) analyses your Navidrome library's audio and answers "songs like this" questions. foo_navidrome uses it two ways.

**Instant Mix** (right-click a playlist track › **Navidrome › Instant Mix**, or a song, album or artist in the Navidrome browser) asks Navidrome for similar songs (`getSimilarSongs2.view`) and plays them in a playlist called *Instant Mix*: the song you picked first, then the similar ones. Each new mix replaces that playlist, so your own playlists are never touched. If the song you picked is already playing, it keeps playing and the mix follows it. It needs no extra setup. With the [AudioMuse-AI Navidrome plugin](https://github.com/NeptuneHub/AudioMuse-AI-NV-plugin) installed (and `audiomuseai` listed first in `ND_AGENTS`), Navidrome answers from AudioMuse's sonic similarity. Otherwise it answers from last.fm, if configured, which often has nothing for less-played tracks. When Navidrome returns no similar songs for a song or artist and an AudioMuse-AI server URL is set (below), Instant Mix asks AudioMuse-AI directly, so it works without the Navidrome plugin too.

The other three features talk to the AudioMuse-AI server directly. Set it up under **Preferences › Tools › Navidrome › AudioMuse-AI**:

| Field | What to enter |
|---|---|
| Server URL | AudioMuse-AI's address, e.g. `http://audiomuse:8000` |
| API token | Only if AudioMuse-AI has authentication enabled: an API token created in AudioMuse-AI |
| Server name | Only if AudioMuse-AI serves several media servers: the name it uses for this Navidrome |
| Tracks | How many songs each mix or playlist gets (default 50, up to 500). It also sizes Instant Mix. |
| Keep the mix going | On by default. When a Smart Fade playlist playing in *Default* order gets to its last two songs, foo_navidrome asks AudioMuse for songs similar to the last one, ordered for Smart Fade, and adds them to the end (songs already in the playlist are left out), so the mix never runs dry. |
| Even out loudness between songs | On by default: applies AudioMuse's per-song loudness levelling in the Smart Fade DSP. It's skipped anyway while foobar2000's ReplayGain is on. |
| Crossfade when AudioMuse-AI has no transition | Off (0) by default, up to 30 s. When AudioMuse can't work out a transition, Navidrome Smart Fade crossfades the two songs over this many seconds. Leave it at 0 to let a crossfading DSP placed before it in the chain (Crossfader, Crossmix…) handle those songs, like every other track. |

Then:

- **File › AudioMuse-AI › Text Search…**: describe the sound ("calm piano with rain"). Uses AudioMuse's CLAP search (`/api/clap/search`), which must be enabled on the AudioMuse side.
- **File › AudioMuse-AI › Instant Playlist…**: ask AudioMuse's AI assistant for a playlist ("90s road trip rock"). Uses `/chat/api/chatPlaylist` and the AI provider configured in AudioMuse-AI. Expect this one to take a minute.
- **Song Alchemy**: right-click tracks in a playlist (**Navidrome › Song Alchemy (AudioMuse-AI)**), or songs/artists in the Navidrome browser. AudioMuse blends them (`/api/alchemy`) into songs that sit between them.
- **Smart Fade**: right-click one track (**Navidrome › Smart Fade (AudioMuse-AI)**), or a song in the Navidrome browser. AudioMuse finds the recordings that sound closest to it (`/api/recording_search/by_track`), puts them in an order where each one flows into the next (`/api/recording_search/smart_fade`) and says where each song should start and end. The playlist (*AudioMuse Smart Fade: …*) plays each song only between those two points, fading in over its first 4 seconds and out over its last 4. Select several tracks instead of one and Smart Fade orders just those (the first one stays first). foobar2000 plays one track at a time, so on its own you hear a fade out, then a fade in. A song AudioMuse hasn't fingerprinted plays whole, at the end. Needs an AudioMuse-AI release with Smart Fade (November 2026) and its recording search index built.
- **Smart Fade beat-matched mix**: to hear the transitions the way AudioMuse-AI's own player plays them, add **Navidrome Smart Fade (AudioMuse-AI)** in *Preferences › Playback › DSP Manager*, last in the chain. A crossfading DSP (Crossfader, Crossmix…) can stay, placed before it: Navidrome Smart Fade only steps in on the song changes AudioMuse planned a mix for, and every other change (local files, other playlists, a Smart Fade song AudioMuse hasn't answered for yet) is left to that crossfader. While a Smart Fade song plays, foo_navidrome asks AudioMuse how to hand over to the next one (`/api/recording_search/transition`, a few seconds to half a minute of work on the AudioMuse server, done while the song plays) and plays exactly what it answers. With AudioMuse-AI 3.7.3 or newer that is a DJ-style transition: when the beats lock (*beat mix*), both songs play together for 15-20 s, the tempo glides from one to the other (pitch moves with it, like a turntable), and the highs, mids and bass pass from one song to the other one band after the other; when the next song is much louder (*beat rise*) its bass comes in through an opening high-pass; every other pair gets a volume crossfade of about 10 s. AudioMuse also levels every song to the same loudness; foo_navidrome applies that only when foobar2000's ReplayGain is off, since ReplayGain already does it. AudioMuse-AI 3.7.2 answers with a shorter equal-power mix of 8 beats, which still works. When AudioMuse doesn't answer, the crossfader before it takes over, or Navidrome Smart Fade crossfades the songs itself if you set a length on the AudioMuse-AI page; when the next song isn't the one the playlist planned (shuffle, a song picked by hand) or has a different sample rate, it fades. If your library mixes sample rates (44.1 kHz and 96 kHz files, say), add a **Resampler** before Navidrome Smart Fade in the DSP chain so every song reaches it at one rate. Transitions are worked out two songs ahead, so you can seek anywhere in a song and it still mixes into the next one; a seek into the transition itself picks the mix up from that point. Only Smart Fade playlists are affected; everything else passes through the DSP untouched, and the DSP does nothing at all without an AudioMuse-AI URL. If the transitions don't mix, `foo_navidrome.log` says why.

Each result opens in a new foobar2000 playlist named after the request (e.g. *AudioMuse: rainy jazz*) and starts playing. A progress window with **Abort** shows while it runs. Songs AudioMuse knows about but Navidrome no longer has are skipped; the console says how many. The playlist is an ordinary foobar2000 playlist and stays until you delete it. To also have it on the server, use the browser's **Send Active Playlist to Navidrome**.

## Troubleshooting and bug reports

foo_navidrome keeps its own log, `foo_navidrome.log`, in your foobar2000 profile
folder. It records warnings and errors by default. To get more detail while you
reproduce a problem, tick **Verbose logging (for bug reports)** under *Logs and
Troubleshooting* in *Preferences › Tools › Navidrome* (on Windows, click **Apply**;
the same switch is also in *Preferences › Advanced › Tools*). It takes effect right
away, no restart needed, and you can turn it back off afterwards.

When you report a bug, open *Preferences › Tools › Navidrome* and click **Copy
Diagnostics**, then paste the result into the issue. It contains the component,
foobar2000 and OS versions, your server's type and version, the relevant settings
and the last part of the log. Credentials and custom header values are never
included, and your server's address is replaced by `<server>`. **Open Log Folder**
(**Show Log in Finder** on macOS) shows the whole file.

[Open a bug report](https://github.com/santiagorod92/foo_navidrome/issues/new?template=bug_report.yml):
the form walks you through these steps and has a field for the diagnostics.
