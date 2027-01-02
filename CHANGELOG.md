## [1.56.1](https://github.com/santiagorod92/foo_navidrome/compare/v1.56.0...v1.56.1) (2027-01-02)

### Fixed
- **windows:** album artwork now loads when signing in with an **API key** instead of a user name
  and password. The cover-art request was still using the old password-based authentication, so
  after switching to an API key and clearing the user name and password, covers came back empty
  ([#68](https://github.com/santiagorod92/foo_navidrome/issues/68)).
- **windows:** the ESLyric searcher script also works with API-key sign-in now. It was sending the
  old password-based authentication too, so it found no lyrics when only an API key was configured.
  Restart foobar2000 after changing credentials for the searcher to pick them up.

## [1.56.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.55.0...v1.56.0) (2026-12-31)

### Highlights
- **Streamed tracks start almost instantly.** A new **warm up the next track** switch (*Preferences ›
  Advanced › Tools*, on by default) fetches the beginning of the next track in the background a
  little before it is needed, so the server's transcode is ready and the connection is warm when the
  track starts — no download of the whole file. It predicts the next track like prefetch does, and
  does nothing for a track that already has an offline or prefetched copy. When full prefetch is on
  it isn't needed, since prefetch already fetches the whole track.

### Added
- **offline:** prefetch now downloads the next **two** tracks instead of one, so skipping ahead
  still plays from the local cache.

### Changed
- **offline:** *Copy Diagnostics* now also reports whether warm-up is on.

### Performance
- **subsonic:** the full song listing is cached in memory and shared by the browser and the library
  API, so repeated listings are instant and no longer re-scan the server; concurrent listings
  collapse into one request, and a changed server scan refreshes the cache.

## [1.55.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.54.0...v1.55.0) (2026-12-30)

### Highlights
- **Sign in with a Navidrome API key.** On *Preferences › Tools › Navidrome* you can paste a
  revocable, per-player **API key** instead of a password (create one in your Navidrome account ›
  Players; needs **Navidrome 0.65** or newer). It's one or the other: while a key is set the user
  name and password are greyed out and ignored. The key is masked and never appears in the log or
  Copy Diagnostics.
- **Sonic Path.** Select two or more Navidrome tracks, right-click › *Navidrome › Sonic Path*, and
  get a new playlist that moves gradually from the first track to the last through audio-similar
  songs. It needs a server with audio analysis (the OpenSubsonic `sonicSimilarity` extension, e.g.
  the AudioMuse-AI plugin) and tells you when the server can't build one.

### Added
- **browser:** **Instant Mix** from a single song now uses the server's audio-similarity engine
  (`getSonicSimilarTracks`, OpenSubsonic `sonicSimilarity`) when the server advertises it, for
  closer matches, and falls back to the previous behaviour otherwise.
- **tracks:** classical **movement number and total** are exported (`movementnumber` /
  `movementtotal`) alongside the movement name.
- **browser:** songs that already have an offline copy are marked with a `⤓` prefix in the browser
  tree.

### Changed
- **scrobble:** when the server supports it (**Navidrome 0.62+**, OpenSubsonic `playbackReport`),
  *now playing* is reported through `reportPlayback`, so Navidrome shows a live position and
  play/pause/stop state while you listen. The play count is unchanged, and the whole thing follows
  the *Report plays to Navidrome* switch.

## [1.54.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.53.0...v1.54.0) (2026-12-30)

### Added
- Preferences › Tools › Navidrome shows the installed version (`Version: X.Y.Z`) under the author line, above
  the GitHub link, on Windows and macOS.

## [1.53.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.52.0...v1.53.0) (2026-12-30)

### Added
- **browser:** drag songs, albums, artists or a whole selection from the Navidrome Browser onto a
  playlist. On Windows it works with any foobar2000 playlist; on macOS with a
  [JS Panel](https://github.com/santiagorod92/foo_js_panel) playlist, or a single song as a URL
  (foobar2000 for Mac's own playlist doesn't take tracks dragged from a component).
- **browser:** the browser remembers where you were: the row you selected last is expanded to and
  selected again when the browser opens, after **Refresh** and after clearing a search.
- **browser:** keyboard shortcuts: Enter plays, Shift+Enter adds to the playlist, F5 (Cmd+R on macOS)
  refreshes and Ctrl+F (Cmd+F) jumps to the search field. The right-click menu shows them next to
  **Play Now** and **Add to Playlist**.

### Changed
- **browser:** when an album, artist or list can't be loaded, the tree shows an error row with the
  reason instead of an empty node; double-click it or press Enter to try again (collapsing and
  expanding the node retries too).
- **art:** cover art is kept in a disk cache (`foo_navidrome-covers` in the foobar2000 profile, up to
  256 MB, oldest dropped first), so after a restart it shows without asking the server again.
- **windows:** requests to the server reuse one connection and ask for compressed responses (gzip,
  HTTP/2 where Windows has it), as macOS already did: browsing is quicker on a remote server.

## [1.52.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.51.3...v1.52.0) (2026-12-29)

### Highlights
- **Updates install themselves.** Once a day, shortly after foobar2000 starts, the component
  looks for new releases of Panels UI, JS Panel and Navidrome (the ones you have installed),
  shows what changed and, if you say yes, downloads them, checks their SHA-256 checksum and has
  foobar2000 install them when it restarts, on Windows and macOS. *File › Navidrome › Check for
  updates...*, or the button of the same name under Logs and Troubleshooting on the Preferences ›
  Tools › Navidrome page, checks right away; *Check for updates automatically* turns the daily
  check off.

## [1.51.3](https://github.com/santiagorod92/foo_navidrome/compare/v1.51.2...v1.51.3) (2026-12-28)

### Fixed
- **WMA tracks play on Windows.** A `.wma` track from the server failed with *IWMReader::Open failed*,
  whether it came from the browser, a playlist or the Media Library folder: foobar2000's Windows
  Media decoder doesn't read network streams. The stream is now handed to it like a local file.

## [1.51.2](https://github.com/santiagorod92/foo_navidrome/compare/v1.51.1...v1.51.2) (2026-12-28)

### Fixed
- **Media Library tracks always go to the Navidrome decoder** ([#67](https://github.com/santiagorod92/foo_navidrome/pull/67)).
  A track from the `navidrome://` folder keeps its file extension, so when Navidrome sat below
  another decoder in **Preferences › Playback › Decoding**, foobar2000 could hand the track to the
  decoder matching that extension (Windows' WMA decoder, for one) and playback failed. Navidrome's
  decoder now takes these tracks whatever the order.

## [1.51.1](https://github.com/santiagorod92/foo_navidrome/compare/v1.51.0...v1.51.1) (2026-12-24)

### Fixed
- **The Media Library folder can use the server's own file paths** ([#64](https://github.com/santiagorod92/foo_navidrome/issues/64)).
  The `navidrome://` folder always named tracks *Album artist / Album / `01. Title`*. A new
  **Preferences › Tools › Navidrome › Library paths** setting picks **Server path** instead: each track
  is then named after the `path` the server reports (your own folder layout on LMS and gonic,
  Navidrome's own naming, or the real file path with Report Real Path on). Rescan the folder after
  changing it. A song the server sends no path for keeps the *Album artist / Album* name.
- **Local playback works with servers that send relative paths.** LMS and gonic report a song's path
  relative to their music folder, which Local Playback used to ignore. A mapping line with nothing
  before the `=`, e.g. `=D:\Music`, now places those paths under that folder; mappings for absolute
  paths work as before.

## [1.51.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.50.3...v1.51.0) (2026-12-23)

### Added
- **Fields with several names are split into separate values** ([#66](https://github.com/santiagorod92/foo_navidrome/issues/66)).
  A track with two artists, album artists or composers used to carry them as one combined value
  (`Anberlin • Stephen Christian`), so ReFacets and other facet browsers listed the pair as a single
  entry. Now they are multi-value fields, one value per name, like a local file's tags: **artist**,
  **album artist**, **composer** and the other credits the server knows (**lyricist**, **producer**,
  **performer** with its instrument, **conductor**, …), plus **mood**, **grouping**, **work** and
  **movementname**. Genres were already split. Needs an OpenSubsonic server such as Navidrome. Tracks
  already in a playlist keep the combined value until they're added again; rescan the Media Library
  so its `navidrome://` folder picks up the new values.

## [1.50.3](https://github.com/santiagorod92/foo_navidrome/compare/v1.50.2...v1.50.3) (2026-12-22)

### Fixed
- **foobar2000's proxy setting is followed** ([#65](https://github.com/santiagorod92/foo_navidrome/issues/65)).
  foo_navidrome's own connections to the server ignored *Preferences › Networking › Proxy server*: on
  Windows they used WinHTTP's machine-wide proxy, usually none, so behind a proxy *Test Connection*
  failed (`winhttp err=12175`). Now all three choices work on Windows and macOS: **No proxy** connects
  directly, **Use system proxy settings** uses the system's proxy, and **Specify proxy address** sends
  every request through that proxy, including `username:password@hostname:port` for a proxy that asks
  for a login. A change applies to the next request, no restart needed. A wrong proxy login shows
  `HTTP 407`, and Copy Diagnostics now has a `Proxy:` line (the mode only, never the address).

## [1.50.2](https://github.com/santiagorod92/foo_navidrome/compare/v1.50.1...v1.50.2) (2026-12-21)

### Fixed
- **Multi-disc albums from the Media Library folder play in order.** In the `navidrome://` Media
  Library folder the first disc's tracks were named `01. …` and the second disc's `2-01. …`, so
  anything that sorts by path (ReFacets, Album List's folder view) put the whole second disc between
  tracks 1.02 and 1.03. Every track of a multi-disc album now carries its disc (`1-01. …`,
  `2-01. …`). Rescan the Media Library after updating so foobar2000 picks up the new names.

## [1.50.1](https://github.com/santiagorod92/foo_navidrome/compare/v1.50.0...v1.50.1) (2026-12-16)

### Changed
- **The server's song list loads much faster.** foo_navidrome keeps the last list it read
  (`foo_navidrome-songs.snapshot` in the profile) and uses it at once while the server hasn't scanned
  since, refreshing play counts and ratings in the background. When the list has to be read again, its
  pages are asked for four at a time instead of one after the other. JS Panel's `fb.GetLibraryItems()`
  and Web UI templates (Gatefold) get the server's songs in a fraction of the time.

## [1.50.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.49.1...v1.50.0) (2026-12-16)

### Added
- **Your server as a Media Library folder.** foobar2000 2.26.4 (Windows and macOS) lets the Media
  Library's network location dialog (*Preferences › Media Library*: **+ Network** on Windows,
  *Music Folders › ⋯ › Add Network Location…* on macOS) take a component's own URL, and foo_navidrome
  now answers for `navidrome://`: add `navidrome://` followed by any name (e.g.
  `navidrome://navidrome.example.local`) and the server's songs become part of foobar2000's own
  Media Library, so Album List, the library search and autoplaylists see them. The name is only a
  label: the songs come from the server set in *Preferences › Tools › Navidrome*, and the dialog's
  user name and password aren't used. The folder is laid out as *Album artist / Album /
  `01. Title.flac`*, and nothing is downloaded while foobar2000 scans it. foobar2000 doesn't watch
  network folders, so rescan the library after the server's music changes. Keep a single
  `navidrome://` folder. With Panels UI and JS Panel installed, once the folder is there they take
  the server's songs from the Media Library and stop adding them on their own, so every song shows
  up once. See
  [Navidrome in the Media Library](https://github.com/santiagorod92/foo_navidrome/blob/main/docs/user-guide.md#navidrome-in-the-media-library).

## [1.49.1](https://github.com/santiagorod92/foo_navidrome/compare/v1.49.0...v1.49.1) (2026-12-05)

### Fixed
- **Lyrics translations in viewers that don't group lines** ([#62](https://github.com/santiagorod92/foo_navidrome/pull/62#issuecomment-7430589874), thanks @chu-shen):
  a server translation written under its original line with the same timestamp was highlighted
  together with it in lyrics viewers that show every line on its own. A new **Translations:** option
  under *Preferences › Tools › Navidrome › Add Navidrome lyrics to the track's metadata* chooses
  where it goes: *Under the original line (same timestamp)* (default, for viewers that show lines
  sharing a timestamp together) or *At the next line's timestamp* (each translation just before the
  next original line, the last one a second past the end of the track). A change applies the next
  time a track is played.

## [1.49.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.48.0...v1.49.0) (2026-12-04)

### Added
- **Lyrics in the track's metadata** ([#62](https://github.com/santiagorod92/foo_navidrome/pull/62), thanks @chu-shen):
  *Preferences › Tools › Navidrome › Add Navidrome lyrics to the track's metadata* (off by default)
  attaches a track's lyrics as `%syncedlyrics%` (time-stamped) or `%lyrics%` (plain) when it starts
  playing, so lyrics panels and scripts that read those fields show your server's lyrics without
  ESLyric or a lookup of their own. With a server offering OpenSubsonic `songLyrics` v2, word timings
  are kept as `<mm:ss.xx>` stamps and a server translation is written under each original line with
  the same timestamp. In *Default* or *Repeat (playlist)* order the next track's lyrics are fetched
  while the current one plays; a track started by hand whose lyrics aren't known yet waits up to a
  second, and an unreachable server stops those waits for a minute. The lyrics stay in the track's
  info until it's played again with the switch off. Nothing is written to your audio files.

## [1.48.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.47.0...v1.48.0) (2026-12-02)

### Added
- **Local playback** ([#60](https://github.com/santiagorod92/foo_navidrome/pull/60), thanks @chu-shen):
  *Preferences › Tools › Navidrome › Local Playback* plays tracks from the same files on a local
  disk or a mounted share (SMB on Windows, `/Volumes/…` on macOS) instead of streaming them, so they
  play in their original format with instant seeking (DSD and hi-res included). Navidrome still
  provides the tags, ratings, play counts, scrobbling, cover art and lyrics, and a *Stream as*
  transcoding setting is bypassed on purpose. Turn on **Report Real Path** for the `foo_navidrome`
  player in Navidrome's *Settings › Players*, then add one `server path=local path` line per
  library, e.g. `/music=D:\Music` or `/music=/Volumes/Music`. A track whose file is missing, or whose
  path has no mapping, keeps streaming; an offline copy still wins over a mapped file, and prefetch
  pauses while local playback is on. The server must still be reachable, since it supplies each
  track's real path. If the log says the server sent no real path, Report Real Path is still off.

## [1.47.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.46.1...v1.47.0) (2026-11-25)

### Added
- **Smart lists name the artist** ([#59](https://github.com/santiagorod92/foo_navidrome/issues/59)):
  album rows in *Recently Added*, *Most Played*, *Recently Played* and *Random Albums* now read
  *Artist — Album* with the year, the same as *Decades*, on Windows and macOS.
- **Song rows name the artist on Windows** ([#59](https://github.com/santiagorod92/foo_navidrome/issues/59)):
  in *★ Starred*, playlists, genres, bookmarks, *Now Playing* and search results a song reads
  *Title — Artist*. Songs under their own album or an artist's *Top Songs* stay as they were, and
  the title written to the playlist doesn't change. macOS already showed the artist in its second
  column.

## [1.46.1](https://github.com/santiagorod92/foo_navidrome/compare/v1.46.0...v1.46.1) (2026-11-23)

### Fixed
- **Navidrome Smart Fade no longer switches off the crossfader before it**
  ([#58](https://github.com/santiagorod92/foo_navidrome/issues/58)): with a crossfading DSP such as
  Crossfader or Crossmix placed before *Navidrome Smart Fade (AudioMuse-AI)*, songs stopped
  crossfading, local files included, because the DSP asked foobar2000 to mark every song change,
  which flushes the DSPs before it. It now asks only for the song changes it actually mixes, so the
  crossfader handles everything else: local files, other playlists, and Smart Fade songs AudioMuse-AI
  has no transition for yet.
- **Crossfade when AudioMuse-AI has no transition** is now off (0) by default, so those songs go to
  your crossfader; set a length on *Preferences › Tools › Navidrome › AudioMuse-AI* to have
  Navidrome Smart Fade crossfade them itself. The setting starts again at 0 after this update.

## [1.46.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.45.2...v1.46.0) (2026-11-21)

### Added
- **Smart Fade keeps the mix going** ([#58](https://github.com/santiagorod92/foo_navidrome/issues/58)):
  when a Smart Fade playlist playing in *Default* order gets to its last two songs, foo_navidrome
  asks AudioMuse-AI for songs similar to the last one, ordered for Smart Fade, and adds them to the
  end, leaving out songs already in the playlist. On by default; switch it off under
  *Preferences › Tools › Navidrome › AudioMuse-AI › Keep the mix going*.
- **More Smart Fade settings** on the same page: **Even out loudness between songs** (AudioMuse's
  loudness levelling, still skipped while ReplayGain is on) and **Crossfade when AudioMuse-AI has
  no transition** (10 s by default, 0 to 30; 0 fades instead). *Tracks* already sets how many
  songs a Smart Fade playlist gets (up to 500).

### Fixed
- **Seeking in a Smart Fade song still mixes into the next one**: transitions are now worked out
  two songs ahead, so the next one is usually known before you seek, and a seek into the
  transition itself picks the mix up from that point instead of squeezing the whole mix into what
  was left of the song.
- When two songs have different sample rates the log now suggests adding a Resampler before
  Navidrome Smart Fade in the DSP chain, which lets them mix.

## [1.45.2](https://github.com/santiagorod92/foo_navidrome/compare/v1.45.1...v1.45.2) (2026-11-20)

### Fixed
- **Smart Fade mixes with AudioMuse-AI 3.7.3** ([#58](https://github.com/santiagorod92/foo_navidrome/issues/58)):
  AudioMuse-AI 3.7.3 changed how it describes a transition, so with 1.45 every transition failed
  (`missing mix_at` in the log) and songs only played one after the other. The **Navidrome Smart
  Fade (AudioMuse-AI)** DSP now plays the new plans exactly: on a *beat mix* both songs play
  together for 15-20 s while the tempo glides from one to the other and the highs, mids and bass
  pass from one song to the other one band after the other; on a *beat rise* the louder next
  song's bass comes in through an opening high-pass; other pairs get a crossfade of about 10 s.
  AudioMuse's per-song loudness levelling is applied too, unless foobar2000's ReplayGain is on.
  When AudioMuse doesn't answer, the songs now crossfade over 10 s instead of only fading.
  AudioMuse-AI 3.7.2 keeps working with its shorter mix. An answer foo_navidrome can't read is
  now quoted in the log, and so is a next song that is the same song again (playback queue).

## [1.45.1](https://github.com/santiagorod92/foo_navidrome/compare/v1.45.0...v1.45.1) (2026-11-20)

### Fixed
- **Smart Fade explains in the log why it didn't mix** ([#58](https://github.com/santiagorod92/foo_navidrome/issues/58)):
  with the **Navidrome Smart Fade (AudioMuse-AI)** DSP on, `foo_navidrome.log` now always says
  why a song faded instead of mixing: a Smart Fade playlist made before 1.45.0 (create it again),
  no AudioMuse-AI URL set, a playback order like Shuffle that can't predict the next song, a next
  song that isn't part of the mix, a song that ended before AudioMuse-AI had worked out its
  transition, or a change of sample rate. Each transition line also says how long AudioMuse-AI
  took. foobar2000 now waits up to 5 minutes for a transition instead of 2, for slower
  AudioMuse-AI servers.

### Changed
- **The Smart Fade DSP stays out of the way unless it can mix**: it only does anything when an
  AudioMuse-AI URL is set, and even then only around Smart Fade transitions. The rest of the time
  audio passes through untouched and gapless playback of other DSPs is no longer affected.

## [1.45.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.44.0...v1.45.0) (2026-11-19)

### Added
- **Smart Fade beat-matched mix** ([#58](https://github.com/santiagorod92/foo_navidrome/issues/58)):
  a new DSP, **Navidrome Smart Fade (AudioMuse-AI)**, plays Smart Fade playlists the way
  AudioMuse-AI's own player does. Add it in *Preferences › Playback › DSP Manager* and remove any
  other crossfading DSP (Crossfader, crossmix…). While a Smart Fade song plays, foo_navidrome asks
  AudioMuse-AI where it should hand over to the next one on the beat (about 15 seconds of work on
  the AudioMuse server, done in the background). The two songs then overlap for 8 beats with an
  equal-power crossfade, and the next song is time-stretched during the overlap, pitch kept, so its
  beats land on the first one's. When AudioMuse can't match the beat, or the next song isn't the
  one the playlist planned (shuffle, a song picked by hand), it fades instead. Only Smart Fade
  playlists are affected; build them again after updating so their tracks carry the new mark.

### Fixed
- **Offline prefetch picked the wrong next track**: after an automatic track change foobar2000
  could still report the previous track as playing, so the prefetch fetched the song that had just
  started instead of the one after it.

## [1.44.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.43.0...v1.44.0) (2026-11-19)

### Added
- **AudioMuse-AI Smart Fade** ([#58](https://github.com/santiagorod92/foo_navidrome/issues/58)):
  right-click a track in a playlist (**Navidrome › Smart Fade (AudioMuse-AI)**) or a song in the
  Navidrome browser. AudioMuse-AI finds the songs that sound closest to it, orders them so each
  one flows into the next, and the new playlist (*AudioMuse Smart Fade: …*) plays every song only
  between the start and end points AudioMuse picks, fading in over the first 4 seconds and out
  over the last 4. Select several tracks instead and Smart Fade orders just those (the first one
  stays first). The Duration column and the seekbar show the trimmed length. foobar2000 plays one
  track at a time, so on its own you hear a fade out and then a fade in; a crossfading DSP that
  overlaps tracks by about 4 seconds (*Preferences › Playback › DSP Manager*) blends them. Songs
  AudioMuse hasn't fingerprinted play whole, at the end. Needs AudioMuse-AI 3.7.2 or newer with
  its neural fingerprint analysis turned on, and the AudioMuse-AI server URL set in
  *Preferences › Tools › Navidrome › AudioMuse-AI*.

## [1.43.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.42.0...v1.43.0) (2026-11-17)

### Added
- **Verbose logging switch in Preferences** ([#57](https://github.com/santiagorod92/foo_navidrome/issues/57)):
  *Preferences › Tools › Navidrome › Logs and Troubleshooting* now has a **Verbose logging (for bug
  reports)** checkbox, so you no longer have to find it under *Advanced*. It takes effect right
  away (on Windows after **Apply**) and the log notes when it was turned on or off.

### Fixed
- **Preferences page cut off at the bottom** ([#57](https://github.com/santiagorod92/foo_navidrome/issues/57)):
  the main *Navidrome* page had grown taller than the Preferences window, so on Windows **Rescan**,
  **Copy Diagnostics** and **Open Log Folder** could end up out of view with no way to reach them.
  The page now scrolls (scrollbar, mouse wheel, and Tab brings the next control into view), on
  macOS too.

## [1.42.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.41.0...v1.42.0) (2026-11-14)

### Added
- **Bitrate, sample rate, bit depth and channels** ([#56](https://github.com/santiagorod92/foo_navidrome/issues/56)):
  tracks now carry the audio properties the server reports, so `%bitrate%`, `%samplerate%`,
  `%__bitspersample%` and `%channels%` work in playlist columns and *Properties* shows them before
  a track is played. While a track plays, the values of the stream foobar2000 actually receives
  take over, so a transcoded stream shows its own bitrate and sample rate. Tracks already in a
  playlist get them once they are added again from the browser.

## [1.41.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.40.0...v1.41.0) (2026-11-09)

### Changed
- **Browser lists sort in your language's order**: All Songs and a decade's albums sort artists,
  albums and titles the way your system does (Windows: the regional format; macOS: the list sort
  order): Chinese names by Pinyin on a Chinese system, numbers by value (*Vol. 9* before
  *Vol. 10*). Before, non-English names sorted by their character codes.

## [1.40.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.39.0...v1.40.0) (2026-11-06)

### Added
- **Search for other components**: version 4 of the library interface other components use lets
  them search your server (artists, albums and tracks, across the music folders you picked).
  [JS Panel](https://github.com/santiagorod92/foo_js_panel) 1.4 scripts use it as
  `navidrome.SearchAsync(query)`; the tracks come back ready to play or add to a playlist.

## [1.39.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.38.0...v1.39.0) (2026-11-03)


### Features

* **playlist:** your Navidrome play count and last-played date now show in foobar2000, as `%navidrome_play_count%` and `%navidrome_last_played%` (`YYYY-MM-DD HH:MM:SS`, local time) ([#55](https://github.com/santiagorod92/foo_navidrome/issues/55)). Add them as a custom column in any UI, for example under *Preferences › Display › Default User Interface › Playlist View* (`[%navidrome_play_count%]`). They are refreshed like ratings: when you open the album or search in the browser, when the track starts playing, when foobar2000 starts, and right after a play is scrobbled, so the count includes the play you just made. Tracks never played have no value. They are separate fields from foobar2000's own `%play_count%` / `%last_played%`, which another component can't write. The last-played date needs a server that reports it (current Navidrome does).


## [1.38.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.37.0...v1.38.0) (2026-10-31)


### Features

* **library:** version 3 of the library service that other components use. It lists every track on your server as foobar2000 tracks, and looks an artist up by name for its biography, its image and its last.fm page (with the same Last.fm fallback as Artist Info). [JS Panel](https://github.com/santiagorod92/foo_js_panel) 1.1 uses it to put your server's tracks in `fb.GetLibraryItems()` next to the Media Library and to show artist photos, so themes such as Eole browse and play your Navidrome library on Windows and macOS. Components built for the older versions keep working unchanged.


## [1.37.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.36.1...v1.37.0) (2026-10-28)


### Features

* **windows:** **Artist Info** and **Album Info** now have an **Open on Last.fm** button that opens the artist's or album's last.fm page in your browser, as on macOS ([#53](https://github.com/santiagorod92/foo_navidrome/issues/53)). The link used to be plain text in the popup and couldn't be clicked. The button only shows when there is a last.fm page to open.
* **browser:** with a **Last.fm API key** set, Artist Info now finds the last.fm page for artists your server has a biography for but no link to. Many Navidrome servers send the biography without the last.fm link, so the link (and the button above) was missing for most artists. The server's biography is kept as it is, and only the artist's page is asked from last.fm, with the same name matching as before (*Jackson, Michael* still goes to Michael Jackson's page). Without a key nothing changes and nothing is sent to last.fm.


### Bug Fixes

* **prefs:** the **Last.fm API key** field in *Preferences › Tools › Navidrome* is now masked like the password, and the key can no longer end up in `foo_navidrome.log` or in **Copy Diagnostics** when a last.fm request fails.


## [1.36.1](https://github.com/santiagorod92/foo_navidrome/compare/v1.36.0...v1.36.1) (2026-10-27)


### Bug Fixes

* **playback:** with *Stream as* set to a format (e.g. Opus), playing a track **again** (Previous, a replay, or an album played before) showed the original file's format and bitrate as the codec, as if transcoding had been switched off ([#51](https://github.com/santiagorod92/foo_navidrome/issues/51)). The audio was always transcoded: Navidrome serves a replay from its transcoding cache, and only the label was wrong. foobar2000 now shows the codec actually streamed (*Opus*) on every play, and on a first play the track length shows again instead of `?`. With *Original (no transcoding)* the original format shows as before. Nothing to change in your settings or playlists.


## [1.36.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.35.0...v1.36.0) (2026-10-27)


### Features

* **browser:** **Artist Info** now finds a biography for artists stored as *Last, First* or with the article at the end (*Jackson, Michael*, *Beatles, The*, *Rolling Stones, The*) ([#49](https://github.com/santiagorod92/foo_navidrome/issues/49)). Navidrome asks last.fm by the exact artist name, so for these names it had nothing and the window read "No biography available.". When the server has no biography, foo_navidrome now asks last.fm itself: first with the stored name and last.fm's own name correction (the same one that redirects last.fm/music/Jackson,+Michael to Michael Jackson's page), then turned around into *First Last* (*Michael Jackson*, *The Beatles*). Names with two or more commas (*Crosby, Stills, Nash & Young*) are band names and aren't turned around. The biography comes in the UI language when last.fm has it, and the link at the end (on macOS, the **Open on Last.fm** button) goes to the artist's page that was found. Artists the server already has a biography for work exactly as before.
* **prefs:** new **Last.fm API key** field in *Preferences › Tools › Navidrome*, under *Language*. The fallback above only runs when a key is set; with the field empty Artist Info behaves as before and nothing is sent to last.fm. A key is free: create one at [last.fm/api/account/create](https://www.last.fm/api/account/create) while signed in to last.fm (an application name and a contact email are enough), and paste the *API key* (not the shared secret). Only the artist name and the UI language are sent to last.fm, from your computer; the custom headers set for your Navidrome server are never sent there. *Top Songs* and *Similar Artists* still come from the server, so for these artist names they may stay empty.


## [1.35.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.34.0...v1.35.0) (2026-10-26)


### Features

* **browser:** **Album Info** in the Navidrome Browser's right-click menu, under *Artist Info*. On an album row it shows that album's notes from last.fm, and on a song row the notes of the song's album, with the link to the album's last.fm page (on macOS, an **Open on Last.fm** button opens it). The notes come from the server (`getAlbumInfo2.view`), which gets them through its last.fm integration: albums last.fm has no description for, or a server without last.fm, show "No album notes available.". Translated into every UI language.


## [1.34.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.33.0...v1.34.0) (2026-10-26)


### Features

* **i18n:** the component speaks **six more languages**: **Português** (Brazilian), **中文** (Simplified Chinese), **日本語**, **Français**, **Deutsch** and **Русский**, on top of English and Spanish. Windows, menus (File › Open Navidrome Browser, the right-click menus), every Preferences page, the Navidrome Browser, the Lyrics panel, popups and status lines are translated. By default the component follows the system language (Windows: the display language; macOS: the first preferred language), so nothing needs setting up; to pick one, use *Preferences › Tools › Navidrome › Language*, where each language is listed by its own name, and restart foobar2000. Any Chinese locale gets Simplified Chinese (Traditional included) and any Portuguese locale gets Brazilian Portuguese. Log lines and *Copy Diagnostics* stay in English. The new translations are a first pass: corrections from native speakers are welcome in an issue. Note that `foobar2000 /command:` takes the menu name in the language shown; keyboard shortcuts keep working in any language.


### Code Refactoring

* **i18n:** one translation table for every language. The Spanish-only table (`I18nSpanish.cpp`) is replaced by `I18nTable.cpp`, where each row is the English text followed by one string per language, in the order of `kLanguages` (`I18n.h`), the single list of languages (code and native name) that also feeds the Language setting and the system-language detection. Adding a language is a `Language` value, a `kLanguages` entry and one more string per row. `make i18n-check` fails on any missing cell in any language, `make i18n-missing ARGS=<code>` lists one language's gaps, the unit tests check every cell is filled and keeps the key's `{n}` placeholders, and the `i18n` UI scenario takes the language to run in (`ARGS='i18n ja'`).


## [1.33.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.32.0...v1.33.0) (2026-10-23)


### Features

* **browser:** search finds **artists and albums**, not just songs. Results in the Navidrome Browser's search field now come in three groups, **Artists (N)**, **Albums (N)** and **Songs (N)**, already expanded. An artist or album found there expands like it does in the tree (with *Top Songs* and *Similar Artists* under an artist), albums read *Artist — Album* with their year, and Add to Playlist / Play Now on a group queues everything in it. The status line counts all three ("9 artists, 20 albums, 50 songs found"). In Spanish the groups read *Artistas*, *Álbumes* and *Canciones*.
* **scrobble:** plays that couldn't be reported are **no longer lost**. When the server can't be reached (it's down, the connection dropped, or you're playing an offline copy), the play is saved in `foo_navidrome-scrobbles.tsv` in the foobar2000 profile and sent with the time it was heard once the server answers again: at the next start, or when the next track reports "now playing". Up to 2000 plays are kept, oldest dropped first. A wrong password or server address keeps them too, so fixing the login sends them. The console says how many were sent. Nothing to set up: it follows *Report plays to Navidrome (scrobbling)*.
* **settings:** **several Navidrome servers**. *Preferences › Tools › Navidrome* has a new **Server:** list with **Add…** and **Remove**: each server keeps its own URL, username, password, custom headers and library selection, and picking one in the list switches to it (open browsers reload). The server you already had shows up under its host name, so nothing needs re-entering. Tracks in your playlists don't record which server they came from: they play from the selected server, so tracks from another server play again once you switch back to it.


## [1.32.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.31.2...v1.32.0) (2026-10-23)


### Features

* **macOS:** [foo_component_updater_mac](https://github.com/alies-dev/foo_component_updater_mac) can update foo_navidrome straight from its GitHub releases ([#44](https://github.com/santiagorod92/foo_navidrome/issues/44)). The component now names its release source in its `Info.plist`, which the updater trusts over the foobar2000.org catalog. foobar2000 itself ignores it. It works from this release on.


## [1.31.2](https://github.com/santiagorod92/foo_navidrome/compare/v1.31.1...v1.31.2) (2026-10-19)


### Bug Fixes

* **browser:** **All Songs** queues your library in album order ([#37](https://github.com/santiagorod92/foo_navidrome/issues/37)). Add to Playlist / Play Now on the *All Songs* node used to queue tracks in whatever order the server returned them, so an album's tracks came out shuffled (and with several libraries, one library after the other). They're now sorted by album artist, year and album, then disc and track number, the same order the *Decades* section uses. Re-add *All Songs* to get the new order; playlists you already built keep theirs.


## [1.31.1](https://github.com/santiagorod92/foo_navidrome/compare/v1.31.0...v1.31.1) (2026-10-19)


### Bug Fixes

* **browser:** **Play Now** in the Navidrome Browser plays what you picked ([#40](https://github.com/santiagorod92/foo_navidrome/issues/40)). With *Playback › Playback follows cursor* off, it used to restart the track that was playing (or the last one played) instead of the selection, and only added the selection to the end of the playlist. Now Play Now (button, right-click menu), double-click, Enter and Random Mix replace the active playlist with the selection and start from its first track, whatever *Playback follows cursor* is set to. **Add to Playlist** still appends without touching playback. The same fix applies to *File › Restore Play Queue from Navidrome* and the AudioMuse-AI playlists, which started playback the same way.


## [1.30.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.29.0...v1.30.0) (2026-10-18)


### Features

* **windows:** the Navidrome Browser's search field can be cleared in one go ([#38](https://github.com/santiagorod92/foo_navidrome/issues/38)). While there's text in it, a **×** button shows beside the field; click it, or press **Esc** in the field, and the full tree is back right away. With an empty field, Esc keeps its usual meaning (for example, closing Preferences when the browser is shown there). macOS's search field already had its own clear button.


## [1.29.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.28.0...v1.29.0) (2026-10-18)


### Features

* **browser:** a new **Decades** section in the Navidrome Browser, right after *Random Albums* ([#37](https://github.com/santiagorod92/foo_navidrome/issues/37)). Expand it for one entry per decade your library spans (*2020s*, *2010s*, … down to your oldest album), then expand a decade for every album released in it, band by band: sorted by artist and then by year, each shown as *Artist — Album* with its year. Add to Playlist / Play Now on a decade queues all of it. Albums without a year aren't listed, and the library filter (*Preferences › Media Library › Navidrome › Libraries*) applies. Like every section, it can be hidden in *Preferences › Tools › Navidrome › Browser Sections*. In Spanish it reads *Décadas* / *Años 1970*. To browse the covers themselves by decade, [Panels UI](https://github.com/santiagorod92/foo_ui_panels) 1.13.0's album browser adds *Sort by › Decade*.


## [1.28.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.27.0...v1.28.0) (2026-10-17)


### Features

* **offline:** **Make Available Offline** keeps a local copy of Navidrome tracks, which then play and seek from disk without the server. It's in the browser's right-click menu (songs, albums, artists, playlists) and on foobar2000 playlist tracks (right-click › *Navidrome*). The original files are downloaded with a progress window you can abort, and a confirmation says how many tracks were added and how much space they take. Copies live in the foobar2000 profile under `foo_navidrome-cache/pinned/` and are never deleted on their own; **Remove Offline Copy** on the same tracks deletes them. On Windows, the copy of the track that's playing is deleted when that track stops, because Windows can't delete a file that's in use.
* **offline:** optional **prefetch**: while a track plays, the next one is downloaded in the background (in the current *Stream as* format), so it starts without buffering and survives a dropped connection. Turn it on in *Preferences › Advanced › Tools › Navidrome: prefetch the next track to a local cache* (off by default). *Navidrome: prefetch cache size (MB)* (default 1024) caps that cache: the oldest files go first, and the two newest are always kept. The next track can only be predicted from the playback queue or with the *Default* and *Repeat (playlist)* orders, so nothing is prefetched in shuffle or random. Turning prefetch off empties its cache at the next start. Scrobbles, ratings and cover art still need the server.
* **language:** the component is now in **English and Spanish**: windows, menus, preferences, status lines and messages. It follows the system language (macOS: the first preferred language; Windows: the display language). To pick one, use the **Language** setting (*Automatic* / *English* / *Español*) on *Preferences › Tools › Navidrome* and restart foobar2000. In Spanish, menu commands have Spanish names, so a script that runs `foobar2000 /command:"Open Navidrome Browser"` needs the Spanish name; keyboard shortcuts keep working. Log lines and *Copy Diagnostics* stay in English, since they're pasted into bug reports.
* **diagnostics:** *Copy Diagnostics* also reports the UI language and the offline cache: pinned files and their size, and whether prefetch is on and how full its cache is.


## [1.27.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.26.0...v1.27.0) (2026-10-15)


### Features

* **windows:** a native **Navidrome Lyrics** panel, like the one macOS already had, for the Default UI and Columns UI. Add it from *View › Layout › Enable layout editing mode* › right-click › *Replace UI Element…* (Default UI) or *Live layout editing* › right-click › *Add after* › *Panels* (Columns UI). It follows the playing Navidrome track. With synced lyrics, the current line is shown in bold and kept centred; if you scroll by hand, it waits a few seconds before following the song again. Unsynced lyrics show as plain text. Right-click › **Copy lyrics** copies them to the clipboard. The panel uses foobar2000's colours and font and follows Dark Mode. ESLyric keeps working for anyone who prefers it.
* **macOS:** **File › Bookmark Current Position** saves the playing track's position to the server, as it already did on Windows. Bookmarks show up under the browser's **Bookmarks** list on every platform.


### Bug Fixes

* **macOS:** on a fresh install, the server URL field was pre-filled with a developer's own server address; it now starts at `http://localhost:4533/`. Existing settings are not touched.
* **windows:** **Download Original Files…** no longer starts when the selection's tracks can't be loaded from the server; the error is shown in the browser's status line instead.
* **preferences:** the *Navidrome: refresh ratings on startup* switch (*Preferences › Advanced › Tools*) shared an internal identifier with another command. It now has its own; if you had turned it off, turn it off once more.


### Code Refactoring

* nearly all the logic now lives in one implementation shared by macOS and Windows: the browser's server access, the `navidrome://` input, album art, scrobbling, the File menu, the settings and every status text. The platform folders only hold the windows and widgets, so fixes and features now land on both platforms at once. No behaviour change beyond the items above.


## [1.26.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.25.1...v1.26.0) (2026-10-14)


### Features

* **metadata:** tracks now carry the server's full tags: **album artist**, **disc number**, every **genre** (as a multi-value field), **composer**, **BPM** and the **MusicBrainz** recording id (`MUSICBRAINZ_TRACKID`), so compilations and multi-disc albums group and sort properly. Tracks already in your playlists keep their old tags; add them again from the browser to pick up the new ones.
* **replaygain:** the server's track/album gain and peak values reach foobar2000, so *Playback › ReplayGain* evens out the volume of streamed tracks like it does for local files (needs an OpenSubsonic server that reports `replayGain`, such as current Navidrome, and files with ReplayGain tags). Placeholder zeros the server sends for untagged files are ignored.
* **streaming:** seeking now works in transcoded streams. A live transcode can't be seeked by foobar2000, so the track is reopened at the new position (needs the OpenSubsonic `transcodeOffset` extension, which current Navidrome has); a stream that can seek keeps seeking normally.
* **play queue sync:** **File › Save Play Queue to Navidrome** stores the playing (or active) playlist, the current track and its position on the server; **File › Restore Play Queue from Navidrome** loads the queue saved there by any Subsonic client (Symfonium, Feishin, Tempo, …) into a *Navidrome Play Queue* playlist and resumes where it left off. Up to 100 tracks are saved, starting at the current one.


### Bug Fixes

* **bookmarks:** resuming a bookmark no longer risks crashing foobar2000 2.26 (*Bug check*): the "seek when ready" wait called playback functions from a background thread. Found while testing play-queue restore, which uses the same code.
* **windows:** in Dark Mode, the column headers of the *Radio Stations* and *Libraries* preference pages were dark grey on a dark background; they are readable now.


## [1.25.1](https://github.com/santiagorod92/foo_navidrome/compare/v1.25.0...v1.25.1) (2026-10-10)


### Bug Fixes

* **windows:** foobar2000 no longer freezes while the Navidrome Browser shows search results or goes back to the full list after a search is cleared ([#30](https://github.com/santiagorod92/foo_navidrome/issues/30)). Rebuilding the tree used to take seconds on large libraries (2.3 s with 1500 artists); it now takes a few milliseconds. Loading the browser and expanding nodes are faster too.


## [1.25.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.24.0...v1.25.0) (2026-10-10)


### Features

* **instant mix:** when Navidrome has no similar songs for a song or an artist and an AudioMuse-AI server URL is set (*Preferences › Tools › Navidrome › AudioMuse-AI*), Instant Mix now asks AudioMuse-AI directly, so it also works without the AudioMuse-AI Navidrome plugin and for tracks last.fm doesn't know ([#26](https://github.com/santiagorod92/foo_navidrome/issues/26)). When nothing is found, the message explains where Navidrome's answer comes from and how to set AudioMuse-AI up.
* **browser:** choose which top-level sections the browser tree shows ([#27](https://github.com/santiagorod92/foo_navidrome/issues/27)). *Preferences › Tools › Navidrome › Browser Sections* has a checkbox per section (All Songs, Starred, Recently Added, Most Played, Recently Played, Random Albums, Genres, Playlists, Bookmarks, Radio, Podcasts, Now Playing); hidden ones disappear from the tree, leaving your artists (and libraries). Open browsers reload on Apply (Windows) or on each click (macOS). Everything stays visible by default.


## [1.24.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.23.0...v1.24.0) (2026-10-10)


### Features

* **windows:** the Navidrome Browser is now available as a [Columns UI](https://github.com/reupen/columns_ui) panel. Turn on *Live layout editing*, right-click a panel › *Add before/after* › *Panels* › **Navidrome Browser**. Nothing extra is needed on the Columns UI side; tested with Columns UI 3.7.0.


## [1.23.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.22.0...v1.23.0) (2026-10-09)


### Features

* **logging:** release builds now keep a log, `foo_navidrome.log`, in the foobar2000 profile. It records warnings and errors, rotates past 2 MB, and records full detail while *Preferences › Advanced › Tools › Navidrome: verbose logging* is on (applies immediately, no restart). Each session opens with a line giving the component, foobar2000, OS, architecture and Wine versions.
* **diagnostics:** a **Copy Diagnostics** button (Preferences › Tools › Navidrome, both platforms) copies a report for bug reports to the clipboard. It includes versions, the server type, version and OpenSubsonic extensions, the relevant settings and the recent log. Credentials and custom header values are never included, and the server address is replaced by `<server>`. The log file is reachable with **Open Log Folder** (Windows) or **Show Log in Finder** (macOS).
* **server capabilities:** the component reads the server's OpenSubsonic extension list once per session and skips endpoints the server doesn't support. Lyrics on a server without `songLyrics` go straight to the artist/title lookup instead of first waiting for a failed request.
* **browser:** a browse list that has gone stale reloads itself. Reopening a browser window closed for more than 30 minutes reloads it from the server, and an Add/Play that resolves to nothing because the server rescanned since the list loaded reloads the list and asks you to select again.
* **browser:** when Add to Playlist / Play Now can't load some or all of the tracks, an error window explains what failed, quotes the server's error and suggests **Refresh**.
* **macOS:** **Remove Bookmark** in the browser's right-click menu (it was Windows-only).
* **preferences:** the main Navidrome page is grouped under *Navidrome Server Connection*, *Rescan Navidrome Library* and *Logs and Troubleshooting* headings on both platforms. The rescan button is now labelled **Rescan**, and the macOS page no longer carries the "After saving, open File › Open Navidrome Browser" hint.
* **bug reports:** GitHub issue forms for bug reports and feature requests. The bug form walks through verbose logging → reproduce → Copy Diagnostics.


### Bug Fixes

* failures of bookmark removal and of creating, editing or deleting a radio station (browser menu and Radio Stations preferences page) are now written to the log on both platforms instead of only flashing in the status line.


### Code Refactoring

* `SubsonicTypes.h` split into topic headers (`SubsonicModels.h`, `SubsonicErrors.h`, `TrackUri.h`, `LibraryFilter.h`, `Json.h`, `SubsonicParsers.h`) behind the same umbrella include.
* Windows browser split: `BrowserWindow.cpp` keeps the window and tree, server actions move to `BrowserWindowActions.cpp`, the modal prompts to `BrowserPrompts.cpp`, and the Radio Stations and Libraries preference pages to their own files.
* macOS browser split: server actions move into a `NavidromeBrowserController (Actions)` category with a shared private header.
* Comments removed from the code (`src/`, `tests/`, `scripts/`, `tools/`, `Makefile`, workflows): about 3,700 fewer lines with no change in behaviour. Each script's `--help` now prints a built-in usage text.


### Build System

* the local Windows build (`win-build-local.sh`) tracks header dependencies and compile flags, so a header edit or a `--release-log` switch rebuilds exactly what it affects. Previously, a header edit without `--clean` could produce a DLL that crashed at runtime. A no-change build takes about 1.5 s.

## [1.22.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.21.2...v1.22.0) (2026-10-09)


### Features

* Navidrome Browser as a Default UI panel on Windows ([#24](https://github.com/santiagorod92/foo_navidrome/issues/24)) ([14f9586](https://github.com/santiagorod92/foo_navidrome/commit/14f958612b32c25d5034acded710787079154f4d))


### Bug Fixes

* drop libPPUI WIN32_OP from the Default UI element so the MSBuild link succeeds ([a0b1466](https://github.com/santiagorod92/foo_navidrome/commit/a0b1466258514af5abea3c13336c9c374bc9656f))

## [1.21.2](https://github.com/santiagorod92/foo_navidrome/compare/v1.21.1...v1.21.2) (2026-10-08)


### Bug Fixes

* warning-free release builds on macOS and Windows ([#21](https://github.com/santiagorod92/foo_navidrome/issues/21)) ([2a46400](https://github.com/santiagorod92/foo_navidrome/commit/2a4640036a9599e4c9d79764dc2ad9bd70f8e8ee))

## [1.21.1](https://github.com/santiagorod92/foo_navidrome/compare/v1.21.0...v1.21.1) (2026-10-08)


### Bug Fixes

* Windows prefs dark mode, high-DPI layout and garbled text ([#18](https://github.com/santiagorod92/foo_navidrome/issues/18)) ([#20](https://github.com/santiagorod92/foo_navidrome/issues/20)) ([259ba3f](https://github.com/santiagorod92/foo_navidrome/commit/259ba3f56be6a86ac7e7667c7c640f08996ddb3b))

## [1.21.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.20.0...v1.21.0) (2026-10-07)


### Features

* Instant Mix and AudioMuse-AI integration ([#16](https://github.com/santiagorod92/foo_navidrome/issues/16)) ([#19](https://github.com/santiagorod92/foo_navidrome/issues/19)) ([f91b545](https://github.com/santiagorod92/foo_navidrome/commit/f91b545f660e4d38515dd24f8e8e38a9213e0eaa))

## [1.20.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.19.0...v1.20.0) (2026-10-07)


### Features

* lyrics on macOS — Navidrome Lyrics panel and navidrome_lyrics_api ([#17](https://github.com/santiagorod92/foo_navidrome/issues/17)) ([ac90536](https://github.com/santiagorod92/foo_navidrome/commit/ac90536ff8a144720d7161422950a1c0f92cefae))

## [1.19.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.18.0...v1.19.0) (2026-10-02)


### Features

* navidrome_library_api on macOS ([#15](https://github.com/santiagorod92/foo_navidrome/issues/15)) ([fea1636](https://github.com/santiagorod92/foo_navidrome/commit/fea16365ff257e5ebdb6aaeca646d38548491bf7))

## [1.18.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.17.2...v1.18.0) (2026-10-01)


### Features

* All Songs node and multi-select in the browser ([7c3a0c5](https://github.com/santiagorod92/foo_navidrome/commit/7c3a0c55e4d634ca74795b7ec4ab4f57436f7546))

## [1.17.2](https://github.com/santiagorod92/foo_navidrome/compare/v1.17.1...v1.17.2) (2026-09-30)


### Code Refactoring

* split sources into src/core and src/platform/{mac,win} ([7c2bb60](https://github.com/santiagorod92/foo_navidrome/commit/7c2bb605e3200e32d208dcb5346629a566de051d))

## [1.17.1](https://github.com/santiagorod92/foo_navidrome/compare/v1.17.0...v1.17.1) (2026-09-30)


### Bug Fixes

* **build:** require macOS 12 and force the deployment target ([2e6924e](https://github.com/santiagorod92/foo_navidrome/commit/2e6924ee215fa124d376c7d7bff617fae1e63243))
* **mac:** stop the browser looping forever on Similar Artists ([51ff08a](https://github.com/santiagorod92/foo_navidrome/commit/51ff08ae3df75a56be636a922aedc68907e6025c))

## [1.17.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.16.0...v1.17.0) (2026-09-29)


### Features

* auto-skip tracks deleted from the server via fb2k::skipTrack ([adfaf6a](https://github.com/santiagorod92/foo_navidrome/commit/adfaf6a6c66d0d486771eb07880881009ff5425c))
* expose navidrome_library_api for cross-component library browsing ([81732dc](https://github.com/santiagorod92/foo_navidrome/commit/81732dcf668e24820b490eef3ee3f4134a98d30f))


### Bug Fixes

* **build:** predefine _NO_SYS_GUID_OPERATOR_EQ_ in the clang-cl forced-include prefix ([14a7523](https://github.com/santiagorod92/foo_navidrome/commit/14a7523326361cbc82e600498f268c82c3a268c3))

## [1.16.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.15.4...v1.16.0) (2026-09-25)


### Features

* expose navidrome_rating_api for cross-component rating writes ([2437422](https://github.com/santiagorod92/foo_navidrome/commit/2437422ed5c7f13980fa275f7b5a0a558cbda91d))

## [1.15.4](https://github.com/santiagorod92/foo_navidrome/compare/v1.15.3...v1.15.4) (2026-09-22)


### Bug Fixes

* drop u8 prefix from test literals (C++20 char8_t breaking change) ([9956227](https://github.com/santiagorod92/foo_navidrome/commit/995622740f11c068124ceb8d30147db728ad5e73))

## [1.15.3](https://github.com/santiagorod92/foo_navidrome/compare/v1.15.2...v1.15.3) (2026-09-22)


### Bug Fixes

* use printf not echo to patch stdafx.cpp (missing trailing newline) ([d4d3151](https://github.com/santiagorod92/foo_navidrome/commit/d4d31519e58f0cb1a8753f7a8053397e6c915886))

## [1.15.2](https://github.com/santiagorod92/foo_navidrome/compare/v1.15.1...v1.15.2) (2026-09-22)


### Bug Fixes

* work around SDK's missing wrap_pfc_hooks.h include for ARM64EC ([be78524](https://github.com/santiagorod92/foo_navidrome/commit/be78524d419964ec8bfa11c717d24c361d9dac0c))

## [1.15.1](https://github.com/santiagorod92/foo_navidrome/compare/v1.15.0...v1.15.1) (2026-09-22)


### Bug Fixes

* bump to C++20 for the same upstream SDK sync that renamed pfc ([564499c](https://github.com/santiagorod92/foo_navidrome/commit/564499c0fcdaa73ba807313a6ada96734e67a98f))

## [1.15.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.14.0...v1.15.0) (2026-09-22)


### Features

* add Artist Info and Top Songs/Similar Artists browsing ([8e728c1](https://github.com/santiagorod92/foo_navidrome/commit/8e728c151ae75140e3c122370d8956fda807f2d5))


### Bug Fixes

* link against pfc's renamed product (libpfc.a, not libpfc-Mac.a) ([d619942](https://github.com/santiagorod92/foo_navidrome/commit/d619942c673074f8e7c62afd51487ff7f81b423b))
* pin an explicit Xcode scheme so the macOS release build stops relying on autocreation ([71d3437](https://github.com/santiagorod92/foo_navidrome/commit/71d3437c0c93c2700b6569affb2f35732ed1e68f))

## [1.14.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.13.5...v1.14.0) (2026-09-16)


### Features

* add Podcast and Now Playing browsing ([767886c](https://github.com/santiagorod92/foo_navidrome/commit/767886cb1416b1d4870124797db18fc768a665d8))


### Bug Fixes

* log context-menu failures for star/rate/playlist operations ([8111410](https://github.com/santiagorod92/foo_navidrome/commit/811141099795a6527f6a8fec6aa17be94cc3404a))

## [1.13.5](https://github.com/santiagorod92/foo_navidrome/compare/v1.13.4...v1.13.5) (2026-09-15)


### Code Refactoring

* consolidate remaining cross-platform browser/client duplication ([7fe58e8](https://github.com/santiagorod92/foo_navidrome/commit/7fe58e8620ab0a41a62f2b5a4db732bd61d1461c))

## [1.13.4](https://github.com/santiagorod92/foo_navidrome/compare/v1.13.3...v1.13.4) (2026-09-11)


### Code Refactoring

* share the Subsonic client core across Windows and macOS ([#13](https://github.com/santiagorod92/foo_navidrome/issues/13)) ([4b72bbc](https://github.com/santiagorod92/foo_navidrome/commit/4b72bbcbf6eb24a000a37650467ad7372ee05dfe))

## [1.13.3](https://github.com/santiagorod92/foo_navidrome/compare/v1.13.2...v1.13.3) (2026-09-08)


### Code Refactoring

* share the Subsonic client core across Windows and macOS ([8a79d84](https://github.com/santiagorod92/foo_navidrome/commit/8a79d842698ab81c8058a7b0b6b1f9ea8fb01bbf))

## [1.13.2](https://github.com/santiagorod92/foo_navidrome/compare/v1.13.1...v1.13.2) (2026-09-08)


### Code Refactoring

* share the browser tree logic across Windows and macOS ([#12](https://github.com/santiagorod92/foo_navidrome/issues/12)) ([6932aa3](https://github.com/santiagorod92/foo_navidrome/commit/6932aa3618fb569b2482f8ecf94a0dac3109d949))

## [1.13.1](https://github.com/santiagorod92/foo_navidrome/compare/v1.13.0...v1.13.1) (2026-09-07)


### Bug Fixes

* scope artist albums by library and group the browser tree by library ([#11](https://github.com/santiagorod92/foo_navidrome/issues/11)) ([d91e0e4](https://github.com/santiagorod92/foo_navidrome/commit/d91e0e47f863e634b38bc0f92b9453c7fef8719e)), closes [#9](https://github.com/santiagorod92/foo_navidrome/issues/9)

## [1.13.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.12.2...v1.13.0) (2026-09-06)


### Features

* filter browsing by Navidrome library (multi-library support) ([#10](https://github.com/santiagorod92/foo_navidrome/issues/10)) ([b3548ce](https://github.com/santiagorod92/foo_navidrome/commit/b3548ce92f0c38eef39536dc3dbb9e7a88677771)), closes [#9](https://github.com/santiagorod92/foo_navidrome/issues/9)

## [1.12.2](https://github.com/santiagorod92/foo_navidrome/compare/v1.12.1...v1.12.2) (2026-09-06)

## [1.12.1](https://github.com/santiagorod92/foo_navidrome/compare/v1.12.0...v1.12.1) (2026-09-02)


### Bug Fixes

* general logging improvements ([1bf7285](https://github.com/santiagorod92/foo_navidrome/commit/1bf72850d1958c0759a39c7046d179d83e0dd62e))

## [1.12.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.11.0...v1.12.0) (2026-09-02)


### Features

* add Play Similar and Random Mix actions (macOS + Windows) ([949b641](https://github.com/santiagorod92/foo_navidrome/commit/949b641a9035a53c1adfe572bb5ee3ebcd61f62e))
* **debug:** cross-platform NAVIDROME_DEBUG_LOG tracer with make win-logs / mac-logs ([ca6bf80](https://github.com/santiagorod92/foo_navidrome/commit/ca6bf8009968d32d54f6e255186ff105e44bd104))

## [1.11.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.10.0...v1.11.0) (2026-08-26)


### Features

* **scan:** add Rescan Library Now button to preferences ([2a932de](https://github.com/santiagorod92/foo_navidrome/commit/2a932decd3f2dfd1a0877835dd60603d92824134))


### Bug Fixes

* **search:** stop live search from piling up stale results ([30c0f16](https://github.com/santiagorod92/foo_navidrome/commit/30c0f16c530f870cea1a97d6dc7e8d9c282b6e55))

## [1.10.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.9.0...v1.10.0) (2026-08-25)


### Features

* expose the Navidrome rating as a playlist tag and keep it current ([2f502a0](https://github.com/santiagorod92/foo_navidrome/commit/2f502a0f2c78387a82544f5b14e187b85c1bc1b3))
* rate and star from the playlist context menu ([5fc3369](https://github.com/santiagorod92/foo_navidrome/commit/5fc33692a3f518a88f6176444f0c9f7604e8b7dd))

## [1.9.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.8.0...v1.9.0) (2026-08-25)


### Features

* add internet radio station browsing, playback, and CRUD ([2326783](https://github.com/santiagorod92/foo_navidrome/commit/2326783fa77ae189438824a955bdcd509c98af9b))

## [1.8.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.7.0...v1.8.0) (2026-08-24)


### Features

* add ui_element_mac layout panel for macOS browser ([d30fa9b](https://github.com/santiagorod92/foo_navidrome/commit/d30fa9b47189e656294799690715e6296f696258))

## [1.7.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.6.2...v1.7.0) (2026-08-24)


### Features

* add bookmarks / resume playback support ([d647547](https://github.com/santiagorod92/foo_navidrome/commit/d64754714b4f79ebdd4e0f4117afdc54c2e85e00))


### Bug Fixes

* add missing [@implementation](https://github.com/implementation) for SubsonicBookmark ([0d37e00](https://github.com/santiagorod92/foo_navidrome/commit/0d37e00017f05dbd4362bdb9173165019af3cbdb)), closes [#6](https://github.com/santiagorod92/foo_navidrome/issues/6)

## [1.6.2](https://github.com/santiagorod92/foo_navidrome/compare/v1.6.1...v1.6.2) (2026-08-23)


### Bug Fixes

* sync browser colors with foobar's Colours and Fonts scheme ([027c75e](https://github.com/santiagorod92/foo_navidrome/commit/027c75e83a1aef585d4e2ebd066ee07355dd7138)), closes [#4](https://github.com/santiagorod92/foo_navidrome/issues/4)

## [1.6.1](https://github.com/santiagorod92/foo_navidrome/compare/v1.6.0...v1.6.1) (2026-08-14)


### Bug Fixes

* enter action to clear current playlist ([22e91f1](https://github.com/santiagorod92/foo_navidrome/commit/22e91f1152fdd7f9dd38db172253674260ef405c))

## [1.6.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.5.0...v1.6.0) (2026-08-14)


### Features

* browse the library by genre ([63cb4f7](https://github.com/santiagorod92/foo_navidrome/commit/63cb4f7fc171253addf461c5ef2e8c536f280841))
* download original files from the browser ([b879a30](https://github.com/santiagorod92/foo_navidrome/commit/b879a30962f1893faa27507f2690c406b2159f94))
* manage server playlists from the browser ([8224da6](https://github.com/santiagorod92/foo_navidrome/commit/8224da63861efb84d64215b5c82dcaaf02699d18))
* pick the streaming format and bitrate ([2c44673](https://github.com/santiagorod92/foo_navidrome/commit/2c446732acdd45e6c1f7a8bedb6f3379c4dda3da))


### Bug Fixes

* carry the track's codec suffix in navidrome:// URIs on macOS ([6d2065c](https://github.com/santiagorod92/foo_navidrome/commit/6d2065c30e7ac9113b0e27ec8787c6533900e3e9))

## [1.5.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.4.1...v1.5.0) (2026-08-13)


### Features

* add scrobbling, smart lists, favorites/ratings and server playlists ([c52446c](https://github.com/santiagorod92/foo_navidrome/commit/c52446ca5463d852a41bc5ef7deb3dd87e7d3638))


### Bug Fixes

* **build:** resolve the SDK tree in dev-build.sh and stop hiding xcodebuild errors ([11db278](https://github.com/santiagorod92/foo_navidrome/commit/11db27852922f9f0dfa0d33ff9f82eb527a878e1))

## [1.4.1](https://github.com/santiagorod92/foo_navidrome/compare/v1.4.0...v1.4.1) (2026-08-12)


### Bug Fixes

* publish releases to foobar2000.org from self-hosted runner ([ece28b7](https://github.com/santiagorod92/foo_navidrome/commit/ece28b7d34365489997d51663fa01561746ef0c1))

## [1.4.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.3.0...v1.4.0) (2026-08-12)


### Features

* add support to ESLync for Windows ([ef5c7aa](https://github.com/santiagorod92/foo_navidrome/commit/ef5c7aa3011c47084cfab7c243f58b16c99927c8))

## [1.3.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.2.1...v1.3.0) (2026-07-21)


### Features

* right-click context menu and embedded Windows browser ([58305b7](https://github.com/santiagorod92/foo_navidrome/commit/58305b71dbd74a1579dca9d54782faf296215c4a))

## [1.2.1](https://github.com/santiagorod92/foo_navidrome/compare/v1.2.0...v1.2.1) (2026-06-18)


### Bug Fixes

* **windows:** make the Windows release build green ([9e57c75](https://github.com/santiagorod92/foo_navidrome/commit/9e57c75fcdf36faf544c5156cf2f6f9adfacd03b))

## [1.2.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.1.0...v1.2.0) (2026-06-18)


### Features

* add an Enter shortcut to queue, play, and close the browser ([a972e89](https://github.com/santiagorod92/foo_navidrome/commit/a972e89a19dbd5da0d13f2f309e1496018db2618))
* send custom HTTP headers (Cloudflare Access) on every request ([dd6b6c7](https://github.com/santiagorod92/foo_navidrome/commit/dd6b6c7aec414eb9ce5109c153c54a895dbfd647))
* start playback honoring the Playback > Order setting ([4564f65](https://github.com/santiagorod92/foo_navidrome/commit/4564f65cb7c620feb0e6fb70b898516655b3960e))
* **windows:** add a Navidrome page under Preferences > Media Library ([178b767](https://github.com/santiagorod92/foo_navidrome/commit/178b767ba91936e5a8d28cc279dbee2c7304db53))
* **windows:** show album and year in the browser playlist ([3638a9a](https://github.com/santiagorod92/foo_navidrome/commit/3638a9a3aabf68038b17a2f577a42ac4c5e7af53))

## [1.1.0](https://github.com/santiagorod92/foo_navidrome/compare/v1.0.1...v1.1.0) (2026-05-23)


### Features

* general project improvements ([a6c2d89](https://github.com/santiagorod92/foo_navidrome/commit/a6c2d8918f54531f388a27b65453d1c68854f9db))


### Bug Fixes

* buid step ([7572610](https://github.com/santiagorod92/foo_navidrome/commit/75726100ed43f7d339b60b69f49c0d2b32c74dfb))
* build step again ([cd4bd8d](https://github.com/santiagorod92/foo_navidrome/commit/cd4bd8dfb939abfdc2770e0fd8b8dc6bf5f7ebd3))
* ci build ([8243e9b](https://github.com/santiagorod92/foo_navidrome/commit/8243e9b4fa15539f23972177e1aac9b72e4f6496))
* release action ([38a870c](https://github.com/santiagorod92/foo_navidrome/commit/38a870c090ab902b98b6df269f328b876aeaec8d))
* release action issues ([e6fe420](https://github.com/santiagorod92/foo_navidrome/commit/e6fe42012d10852c35f2434983448155cf5915c7))

# Changelog

All notable changes to this project are documented here. The file is regenerated
on every release by [semantic-release](https://semantic-release.gitbook.io/) from
[Conventional Commits](https://www.conventionalcommits.org/) in the git log.

Releases before automation:

## 1.0.10 — 2026-05-23

- Browser refactored from `NSWindowController` to `NSViewController`; mounted
  inline inside *Preferences › Media Library › Navidrome* (no extra window) and
  also wrapped in a standalone window from the File menu.

## 1.0.9 — 2026-05-23

- Cover art works for `navidrome://` URIs (the art extractor matched only the
  legacy `/rest/stream.view` HTTP URLs before).

## 1.0.8 — 2026-05-23

- Fixed `parse_uri` so song IDs are extracted correctly from
  `navidrome://track/<id>` URIs (RFC-3986 puts `track` in the authority, not the
  path).

## 1.0.5 — 2026-05-23

- Browser sub-page appears under *Preferences › Media Library › Navidrome*.

## 1.0.4 — 2026-05-23

- `install-macos.sh` prefers the Release build over a stale Debug build in
  DerivedData.

## 1.0.3 — 2026-05-23

- Single-source-of-truth versioning via `version.txt` + `dev-build.sh`.

## 1.0.1 — 2026-04-10

- Initial macOS release.
