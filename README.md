# foo_navidrome

Browse and play the music on your [Navidrome](https://www.navidrome.org/) server (or any
[Subsonic](http://www.subsonic.org/)-compatible server) right inside
[foobar2000](https://www.foobar2000.org/), on **Windows** (x64, x86, ARM64) and **macOS**.

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/santirod)

## What it does

- **Browse your library** by artist, album, genre, decade, playlists and smart lists (Starred,
  Recently Added, Most Played, Random Mix…), and **search** as you type.
- **Play and queue** whole artists, albums or your entire library in one click.
- **Ratings, favourites and playlists** saved on the server, so they show up in Navidrome's web
  page and on your phone too.
- **Scrobbling**: play counts and *Recently Played* stay in sync.
- **Lyrics** in a panel of its own, synced line by line when the server has timings.
- **Offline playback**, **Instant Mix** of similar songs, radio stations, podcasts and bookmarks.
- Several servers, streaming quality settings, and a UI in 8 languages.

The [full feature list](docs/features.md) has everything.

## Install

1. Download `foo_navidrome_<version>.fb2k-component` from the
   [Releases](https://github.com/santiagorod92/foo_navidrome/releases) page. The one file works on
   every platform.
2. Double-click it (or drag it onto foobar2000) and restart foobar2000.
3. Open **Preferences › Tools › Navidrome**, enter your server's address, user name and password,
   and click **Test Connection**.
4. Open the browser with **File › Open Navidrome Browser**, or add the **Navidrome Browser** panel
   to your layout.

Instead of a password you can paste a **Navidrome API key** (Navidrome 0.65 or newer, from your
account › Players). It's one or the other: while a key is set the user name and password are
ignored, and the fields are greyed out.

The [user guide](docs/user-guide.md) covers every setting, the lyrics panel, offline playback,
showing ratings in the playlist and more.

### Updates

foo_navidrome checks for new versions once a day and asks before installing them. To check right
away, use **File › Navidrome › Check for updates...**.

## With Panels UI and JS Panel

foo_navidrome brings your server's music into foobar2000; it doesn't change how the player looks.
Two optional sister components do that, and both show your Navidrome music next to your local
files:

- **[Panels UI](https://github.com/santiagorod92/foo_ui_panels)** replaces the whole window with a
  skin, such as the classic fooAvA.
- **[JS Panel](https://github.com/santiagorod92/foo_js_panel)** runs panels written in JavaScript,
  which themes like Eole are made of.

Start with Panels UI's [Start here](https://github.com/santiagorod92/foo_ui_panels#start-here)
table. Everything happens inside foobar2000.

## Reporting a problem

Open *Preferences › Tools › Navidrome*, tick **Verbose logging (for bug reports)** under *Logs and
Troubleshooting*, make the problem happen again, then click **Copy Diagnostics** and paste the
result into a [bug report](https://github.com/santiagorod92/foo_navidrome/issues/new?template=bug_report.yml).
Passwords are never included, and your server's address is replaced by `<server>`.

## Documentation

| Guide | What's in it |
|---|---|
| [User guide](docs/user-guide.md) | Settings, everyday use, lyrics, the Media Library, Instant Mix and AudioMuse-AI, troubleshooting |
| [Features](docs/features.md) | Everything foo_navidrome does, and the supported platforms |
| [Development](docs/development.md) | Building on macOS, Windows and Linux, tests, contributing and releasing |

## Support

foo_navidrome is free and open source, and I build it in my spare time. If it's useful to you,
you can buy me a coffee on [Ko-fi](https://ko-fi.com/santirod): it helps me keep testing on every
platform, follow foobar2000 SDK updates and add what the community asks for.

## License

This component's own source code is licensed under the **MIT License**, see the [LICENSE](LICENSE)
file.

It builds against the **foobar2000 SDK** and **PFC**, which are *not* covered by this license: they
are distributed under their own terms by the foobar2000 author and are not included in this
repository (the build fetches them separately, see [Development](docs/development.md)).
Redistribution of the SDK is subject to those terms.
