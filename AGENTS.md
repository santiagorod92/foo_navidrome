# foo_navidrome

## Overview

foobar2000 v2 component: browse/stream from Navidrome / Subsonic-compatible servers. Cross-platform: macOS (shipped) and Windows x86/x64/ARM64EC (shipped). One `.fb2k-component` carries all platforms. Two entry points on macOS: **File › Open Navidrome Browser** and **Preferences › Media Library › Library viewers › Navidrome**.

## Working rule: every change is cross-platform

Any feature/fix touching shared or platform code must land on **both** macOS and Windows, not one — put logic in a shared file (`SubsonicTypes.h`, `SubsonicCore.h/.cpp`, `NavidromeBrowserModel.h/.cpp`, the SDK-glue `.cpp`s in `src/core/`) so both platforms consume the same implementation; only widget/wiring code stays platform-side. Checklist for any non-trivial change:
- **Both platforms**: implement/wire on macOS (`src/platform/mac/`) and Windows (`src/platform/win/`) — don't ship one-sided.
- **UI text**: every user-visible string goes through `tr()`/`trf()` (core), `trw()`/`trfw()` (Windows, `WinUi.h`) or `NDTr()`/`NDTrf()` (macOS, `MacI18n.h`), with a row in `src/core/I18nTable.cpp` carrying its text in every language — `make test`/`mac-test` fail on a missing one (`make i18n-missing [ARGS=<code>]`). Log lines and Copy Diagnostics stay English.
- **Logging**: add `NAVIDROME_LOG`/`WARN`/`ERR` calls (see `docs/agents/rules/code.md`) at meaningful steps (request sent, error, decision taken) — `scrubAuth()` any URL.
- **Tests**: add/extend a `TEST_CASE` in the matching `tests/*.cpp` topic file for any shared/SDK-free logic — all three toolchains run the whole folder. Then **actually run `make test`** (or `scripts/run-unit-tests.sh win`) after any logic change — shared or platform-side — before calling it done, not just after adding a new case. A change that "should still pass" is unverified until the suite says so.
- **Runtime check covers every platform from the host you're on — don't ask, just do it.** Any logic change gets tested on macOS *and* Windows before it's called done, picking the route by host: **on the Mac** = macOS natively (`make mac-test` + install into the local foobar2000 with it quit, `mac-dev-build.sh`) and Windows in the Win11 ARM VM (`make win11-arm-up`, `win11-arm-deploy`, `win11-arm-test`, driven with `win11-arm-fb2k`/`-shot`/`-log`); **on Linux** = Windows through Wine + the Win11 VM, macOS through the macOS VM (below). Wine isn't needed when working on the Mac: it only stands in for Windows on Linux, and the ARM VM is real Windows.
- **Runtime UI smoke on both platforms**: `make win-build-launch && make win-ui-smoke` (Wine) and `make mac-vm-smoke` (macOS VM, builds in the guest with the debug log). For Windows GUI behaviour Wine can't show (Dark Mode, DPI scaling, native control theming) also run `make win11-smoke` / `make win11-ui ARGS='prefs …'` (real Windows 11 VM, `../windows-devbox`). These drive the real foobar2000 through a fixed scenario: open the browser, expand an artist, Enter on an album, then assert on the debug log, the process and crash reports, and save screenshots under `build/ui-test/`. All three platforms run through **one script, `scripts/ui-test.sh <wine|win11|mac> <scenario>`**: each scenario (`smoke`, `playqueue`, `search`, `cui`, `prefs`) is written once over a small per-platform driver (`<platform>_restart/key/cmd/log_from/shot/cfg_sql/…`). `make ui-compare ARGS='playqueue wine win11'` (add `mac`; `PARALLEL=1` runs them at once) prints a step-by-step matrix with `*` on rows where the platforms differ — run it for anything Windows-side, because Wine is an emulation and real Windows behaves differently in places (see `docs/agents/rules/testing.md`). When a change adds UI or a new code path, add a scenario step there (once, for every platform) and exercise the changed feature itself, not just "it loads". Anything that couldn't be checked goes in the PR.
- **Make/scripts**: if a new build/test/deploy step is needed, wire it into the `Makefile` + the relevant script (`run-unit-tests.sh`, `win-build-local.sh`, `mac-dev-build.sh`, etc.), not just run ad hoc. Same for any command reached for more than once that's long or easy to forget the flags of (a build+launch combo, a multi-step VM flow, a symbolizer invocation) — turn it into a `make` target instead of re-typing/re-deriving it each time.
- **Docs**: update the README or the `docs/` guide when user-facing (AGENTS.md: see Shared conventions › Code style).
- **No code comments**: `src/`, `tests/`, `scripts/`, `tools/`, the `Makefile` and `.github/workflows/` carry no comments (stripped 2026-10-09) — don't add any when writing or changing code: no `//`, `/* */`, `#`, `<!-- -->`, doc blocks or trailing notes, including inside code embedded in heredocs/strings (generated headers, `bash -c` bodies). A non-obvious *why* goes in the commit message; script help goes in its `usage()` heredoc. String-literal data (e.g. the ESLyric JS in `EsLyricScript.h`) and the markdown `##` headings inside `.github/ISSUE_TEMPLATE/` form values aren't comments — leave them.

## Cross-compatibility with other same-author components

Some standard foobar2000 SDK paths don't fit `navidrome://` tracks — there's no real file
backing them, so e.g. a `metadb_io_v2` tag write fails with "Tagging of this file format is not
supported". Where another of this author's components needs to do something to a Navidrome track
that only this repo can do correctly, the pattern is: expose a small `service_base`-derived
interface here (GUID + pure-virtual contract only, `FB2K_MAKE_SERVICE_INTERFACE_ENTRYPOINT`,
implementation in `NavidromeServices.cpp` or a dedicated `.cpp`), and the other component vendors a copy of
just the contract header (GUID must match byte-for-byte) and finds it via
`service_enum_t<T>` at runtime. No build-time coupling, no-op if the other component isn't
installed.

- **`navidrome_rating_api`** (`NavidromeRatingService.h`) — lets another component set a rating
  on a navidrome:// track (`set_rating_async`, preserves starred state, syncs the change back to
  matching playlist entries) without hitting the tag-write error above. First (only) consumer:
  [foo_ui_panels](https://github.com/santiagorod92/foo_ui_panels) — its star-rating widgets
  (`src/core/skin_actions.cpp`'s `set_rating()`/`TAG:SET:rating:`) route through this service instead
  of the standard file-tag path when the track is one of ours; its rating *display* also reads
  `NAVIDROME_RATING` as a fallback field (see this repo's own "Don't name an exported field
  `rating`" gotcha below — that's exactly why a separate read path is needed on the consumer side
  too). Vendored copies: `foo_ui_panels/src/core/navidrome_rating_api.h`,
  `foo_js_panel/src/core/navidrome_rating_api.h` (identical; JS Panel's
  `FbMetadbHandleList.UpdateFileInfoFromJSON` rates `navidrome://` tracks through it).

- **`navidrome_library_api`** (`NavidromeLibraryService.h`, both platforms: service in `NavidromeServices.cpp` over
  the seams in `NavidromeLibraryPlatform.h` — `libraryCore`/`libraryClient`/`libraryFetchCover`,
  defined in `src/platform/win/NavidromeLibraryServiceWin.cpp` and `src/platform/mac/MacSubsonicBrowserClient.mm`;
  album walk = shared `listLibraryAlbums()`, tested in `tests/LibraryServiceTests.cpp`) — publishes the server's albums (streamed through a caller-implemented
  `library_album_sink`, plain `const char*`/`int` so nothing crosses the DLL boundary in a
  std/pfc container), cover-art bytes (`fetch_cover`, thumbnails cached under `<id>@<size>`) and a
  `play_album` action. `navidrome_library_api_v2` (own GUID, derives from v1, reached with
  `service_query_t`) adds `list_albums_v2` + `library_album_sink_v2`, which also passes the
  album's Subsonic `created` date (ISO-8601) for "recently added"; v1 stays for older consumers,
  and a consumer falls back to v1 when the query fails (older foo_navidrome). `navidrome_library_api_v3`
  (own GUID, derives from v2) adds `list_tracks` (every song as a `metadb_handle`, info hinted, through
  `library_track_sink`) and `artist_info` (artist name → `getArtists` match, case-insensitive, then
  `artistInfoForDisplay` with its Last.fm fallback; `artist_info_sink` gets id, biography, the largest
  image URL and the Last.fm URL). `navidrome_library_api_v4` (own GUID, derives from v3) adds `search`
  (`libraryClient().search()`, i.e. `search3` over the active music folders; `library_search_sink` gets
  artists, albums with their `created` date, and songs as hinted `metadb_handle`s, made by the same
  `track_handle` helper as `list_tracks`). `list_albums`/`fetch_cover`/`list_tracks`/`artist_info`/`search`
  block — worker thread only. Consumers: foo_ui_panels' album grid (`src/panels/album_list.cpp`), `library_tree`
  (v3 `list_tracks` for the tracks under each album), `quick_search` (v4 `search`) and `biography` (v3 `artist_info`),
  and foo_js_panel's
  `navidrome` script object (`src/core/panel.cpp`: albums/artists on a worker thread, play/add,
  `GetArtistInfoAsync`), `fb.GetLibraryItems()` (v3 `list_tracks`) and `navidrome.SearchAsync` (v4).
  Vendored copies: `foo_ui_panels/src/core/navidrome_library_api.h`,
  `foo_js_panel/src/core/navidrome_library_api.h` (identical to each other).

- **`navidrome_lyrics_api`** (`NavidromeLyricsService.h`, both platforms: service in `NavidromeServices.cpp` over
  `navidrome::lyricsForTrackURI()` + `libraryClient()`) — a navidrome:// track's lyrics, streamed
  line by line through a caller-implemented `lyrics_sink` (`on_begin(synced, count)` then
  `on_line(startMs, text)`, `startMs` = -1 when unsynced). `get_lyrics` blocks on a cache miss, so call it from a
  worker thread only. Shares the session `lyricsCache()` with the macOS lyrics panel. Consumer:
  foo_ui_panels' `lyrics_panel` and foo_js_panel's `navidrome.GetLyricsAsync` (vendored copies:
  `foo_ui_panels/src/core/navidrome_lyrics_api.h`, `foo_js_panel/src/core/navidrome_lyrics_api.h`, identical).

- **JS Panel's tracks pasteboard type** (macOS drag and drop, not a service: `navidrome::kTrackDragPasteboardType`
  = `com.santiagorod92.foo-js-panel.tracks`, one `0\t<uri>` line per track from `trackDragLines()`, both in
  `NavidromeBrowserModel.h`) — the Navidrome Browser's drag source writes it so a JS Panel playlist takes the
  dragged tracks. The type and line format are foo_js_panel's (its macOS drop target); a change there lands here in
  the same round.

- **`js_panel_notify_api`** (not this repo's: foo_js_panel's `src/core/js_panel_api.h`, vendored in
  foo_ui_panels) — Panels UI skins → JS Panel scripts (`JSPANEL:` actions, skin variable changes).
  Listed here so the cross-component list stays complete; see Shared conventions › Hosting.
- **`js_panel_windowless_api`** (not this repo's: the same `js_panel_api.h`) — Panels UI draws a
  JS Panel into its own frame for `panel.<name>.windowless = 1`; see Shared conventions ›
  Windowless panels.

Adding a new cross-component interface: follow the same shape, and add a bullet here naming the
interface, what it's for, and every known consumer — keeps both repos' AGENTS.md honest about
who depends on what without needing to grep across machines.

## Shared conventions (foo_ui_panels ⇄ foo_navidrome ⇄ foo_js_panel)

foo_ui_panels (Panels UI), foo_navidrome and foo_js_panel (JS Panel) are sister components,
sibling checkouts under one parent (`../foo_ui_panels`, `../foo_navidrome`, `../foo_js_panel`).
They're developed together, installed together and tested in the same foobar2000. **This section
is identical in all three repos' AGENTS.md** and holds only what's true for more than one;
anything repo-specific stays in the repo's own sections.
- **Editing it:** change all three copies in the same round, keep the subsection order below, one
  terse bullet per fact (`**Topic:** fact`), no narrative or session logs. Check they match:
  `for r in foo_navidrome foo_js_panel; do diff <(awk '/^## Shared conventions/{f=1} /^## /&&!/^## Shared/{f=0} f' ../foo_ui_panels/AGENTS.md) <(awk '/^## Shared conventions/{f=1} /^## /&&!/^## Shared/{f=0} f' ../$r/AGENTS.md); done`.
- **What goes here:** a rule, tool, layout or gotcha that's useful in more than one repo (SDK,
  build layout, versioning, logging, release, test environments, troubleshooting). If it's useful
  in only one repo, it goes in that repo's own sections.

### How they work together
- **Contracts:** foo_navidrome publishes `service_base` interfaces, and foo_ui_panels vendors a
  GUID-matched copy of the contract header and finds it with `service_enum_t` at runtime. There's
  no build coupling, and the feature is a no-op when the other component is missing. foo_navidrome's
  "Cross-compatibility with other same-author components" section is the full list: each
  interface, its consumers and its vendored copies.
- **Current links:** `navidrome_rating_api` drives Panels UI's star ratings on `navidrome://`
  tracks, which also read the `NAVIDROME_RATING` field. `navidrome_library_api` feeds the
  Panels UI album grid (`album_list`), `library_tree` (its tracks too), `quick_search` (the
  server's search) and `biography` (`artist_info`), and JS Panel's `navidrome` script object.
  `navidrome_lyrics_api` feeds Panels UI's `lyrics_panel` and JS Panel's `navidrome.GetLyricsAsync`.
- **Shared source:** foo_js_panel compiles foo_ui_panels' `src/gfx/canvas.h` and its backends
  (`src/platform/win/gdi_canvas.*`, `src/platform/mac/mac_canvas.*`), `src/mcp/` and the Windows
  preferences page's dark mode (`src/platform/win/dark_mode.*`) from the sibling checkout (`PANELS_UI_SRC`); its CI checks foo_ui_panels out next to it. A change to those
  files is built in both repos in the same round, and foo_ui_panels is pushed first.
- **Self-update:** foo_ui_panels' `src/update/` (`update_core`, SDK-free, tested in its
  `tests/test_update.cpp`; `updater`, the fb2k glue: daily check 30 s after start, popup, menu
  commands) is compiled by foo_js_panel from the sibling checkout and copied byte-identical, with
  `src/mcp/json.*` and miniz, into foo_navidrome's `third_party/panels_ui/` (same relative layout;
  `conventions-check.py` compares them). Each component defines `pui::update::host()`. One check
  covers every installed sibling (shared `santiagorod92.updates.*` configStore keys): GitHub
  `releases/latest`, the asset's SHA-256 `digest`, the platform part (`mac/`, `x64/`, `arm64ec/`,
  root = x86) staged into `<user-components>/pending/<name>/`, which foobar2000 applies at its next
  start (opening a `.fb2k-component` with foobar2000 doesn't install it on macOS). Pre-release
  versions never check by themselves.
- **MCP servers:** foo_ui_panels (skins, port 41760+) and foo_js_panel (panel scripts, port 41750+)
  each serve MCP on 127.0.0.1, off by default, a Bearer token on every request, *View › <component>
  › MCP server* and the Preferences page's MCP tab (token masked behind an eye button, *Copy command*
  per client from `client_setups`: Claude Code, Codex, Gemini CLI, Cursor, VS Code, Claude Desktop).
  The SDK-free core is foo_ui_panels' `src/mcp/` (`pui::mcp`: JSON, HTTP, JSON-RPC,
  listener, PNG, `on_thread`, the file tools with per-component roots, check and after-write hooks),
  tested in foo_ui_panels' `tests/test_mcp.cpp`; each component only adds its tools and lifecycle.
  `scripts/mcp-check.sh` (curl) in each repo drives every tool in a real foobar2000.
- **Hosting:** Panels UI hosts JS Panel like any foreign UI element, by name
  (`$panel(<name>,JS Panel,…)`), and hands it the skin's `panel.<name>.script` through the
  `js_panel_api.h` contract (foo_js_panel's original, vendored byte-identical in foo_ui_panels):
  Windows = the element's `ui_element_config` data (UTF-8 path), macOS = the `instantiate()`
  dictionary key `script`. The wizard's `albums-js` layout needs it.
- **Skin → script:** the same header carries `js_panel_notify_api`, published by JS Panel: Panels
  UI calls `notify(name, info)` for a `JSPANEL:<name>[:<info>]` action and
  `variable_changed(name, value)` from `save_pvars` for each changed skin variable (not the `_`
  ones); JS Panel hands them to every panel as `on_notify_data` / `on_panelsui_variable_changed`.
  `js_panel_notify_api_v2::state_changed(name, value)` (`mini_mode`, `zoom`, `panel.<name>` =
  `x,y,w,h` or empty when hidden; sent after a render that changed them; a receiver ignores names it
  doesn't know, so a new state needs no new interface) becomes `on_panelsui_mini_mode` /
  `on_panelsui_zoom` / `on_panelsui_panel_changed`.
- **Windowless panels:** `js_panel_windowless_api` (same header, published by JS Panel) creates a
  JS Panel with no window of its own for a `panel.<name>.windowless = 1` skin panel. Panels UI
  calls `paint(pargb, w, h, scale)` at the `$panel` call's place in the frame, with the skin drawn
  so far in the caller's buffer, and puts the result back, so later skin drawing lands on top. It
  forwards mouse, wheel, focus and the native key event (`MSG*` / `NSEvent*`, so the VK mapping
  stays JS Panel's) and answers the panel through `js_panel_windowless_host` (invalidate, cursor,
  tooltip, `to_native` for menus). Drag and drop is `js_panel_windowless_v2::drag(kind, x, y,
  keys, effects, native)`: Panels UI's main window is the drop target (Windows: an OLE
  `IDropTarget` passing the `IDataObject*`, which hands drops outside a windowless panel on as
  `WM_DROPFILES`; macOS: the root view also registers `js_panel::drag_type_tracks` and passes the
  `NSDraggingInfo`) and JS Panel inserts the tracks.
- **Script → skin panels:** `panels_ui_api_v2` (queried from the v1 service) names a hosted JS
  Panel's slot from its native view (HWND / NSView), gives panel rects and, for a
  `panel.<name>.transparent = 1` panel, the skin pixels beneath it (`get_backdrop`, PARGB into the
  caller's buffer, so no allocation crosses the DLLs), the skin's colours and fonts for
  `window.GetColour*`/`GetFont*` (`get_colour`/`get_font`, Default UI kind numbers) and
  `eval` (titleformat through the skin's hook, drawing into a throwaway canvas), and
  `get_value`/`set_value` (unsaved values the skin reads with `$getvalue`; fb2k's own `$get` never
  reaches the hook). While Panels UI creates an embedded panel, `panel_name` answers with that
  panel's name, so a script's top-level code already sees `panelsui.PanelName`.
  `panelsui.ShowPanel`/`MovePanel`/… are `PANEL:` actions sent through `run_action`.
- **Changing a contract:** a change to a contract header (GUID, vtable order, sink signatures)
  lands in both repos in the same round, and the vendored copy stays byte-identical to the
  original. A new interface also gets a bullet in foo_navidrome's cross-compatibility list.
- **Runtime check:** test a feature that crosses the boundary with both DLLs installed (Wine,
  macOS VM). Also check that each side still works with the other component missing:
  `ui-test.sh <platform> solo` in either repo moves the other component out of the profile for
  the run (restored after) and runs that repo's smoke steps.

### SDK
- **Source:** `reupen/foobar2000-sdk-unmodified`, tags `SDK-YYYY-MM-DD`. Don't use the
  `marc2k3` or `razielanarki` mirrors: they're stale and missing `helpers-mac/`.
- **Location:** one checkout, shared by all three repos: `../foobar2000/{SDK,helpers,helpers-mac,
  shared,foobar2000_component_client}` + `../pfc`. A bump therefore affects every repo at once. CI
  checks out the tag pinned next to `repository: reupen/foobar2000-sdk-unmodified` (`ref:`).
- **In use: SDK-2026-12-03-v2.** foobar2000 v2.26; C++20 is required (since 2026-09-16).
- **Bump procedure:**
  1. Clone the tag into a scratch dir.
  2. Run `diff -rq` against the sibling SDK folders.
  3. Read foobar2000.org/changelog-sdk.
  4. `git grep` every repo for every symbol the diff touches.
  5. Copy the changed files into the siblings.
  6. Build every leg of every repo and run every test suite.
  7. Update the version in "In use" above (all copies), in each repo's `docs/development.md` table and in
     the CI `ref:` of every repo (Renovate's PR does the `ref:`).
- **Sync history:**
  - 2026-09-16: C++20 is required. pfc now redirects to `shared.dll` through
    `wrap_pfc_hooks.h`, and the ARM64EC link needed the hooks. `skipTrack.h` was added.
  - 2026-10-01: pfc's ARM64EC `/alternatename` is fixed (`#` names). `now_playing_album_art_notify`
    may now pass null data.
  - 2026-12-03 (v2): pfc's `cpuid.cpp` calls `_xgetbv`, which clang-cl lacks on ARM64EC: stubbed in
    `arm64ec_compat.h` (foo_ui_panels, foo_js_panel). `win32_op.cpp` moved from libPPUI to pfc.
- **Upstream breakage:** a sync can break a build with no change on our side (a renamed
  target, a new required integration step). Diff the live upstream files and read the SDK
  changelog before debugging our code.

### Build, version, release
- **Toolchain:** local Windows builds are done on Linux with clang-cl + lld-link + xwin (splat
  `--arch x86,x86_64,aarch64`), static `/MT` CRT, x64 + x86. Release builds also include ARM64EC:
  foo_ui_panels and foo_js_panel build it with clang-cl, foo_navidrome with MSBuild in CI. macOS ships as a
  universal bundle, and the x86_64 slice must stay (the VM guest is Intel).
- **Dev setup:** `mise run setup` = `make setup` = `scripts/dev-setup.sh` (same file in every repo,
  per-repo flags in the Makefile's `setup`: `--siblings`, `--wtl`, `--xcode`), then `make hooks`.
  `mise.toml` pins cmake, ninja, python and, on Linux only, xwin (no macOS asset: Homebrew there).
  LLVM comes from Homebrew/pacman/apt/dnf (no mise backend for clang-cl). It lays out what the
  build scripts already look for: xwin splat in `~/.local/share/xwin/sdk`, the SDK at the CI tag
  in `~/.local/share/foo_navidrome-sdk` (macOS) or the sibling layout (Linux). A new build
  dependency is added there in the same change.
- **macOS CI runner:** the release-path mac jobs (foo_js_panel/foo_ui_panels `build-mac` on push +
  `release-mac`, foo_navidrome's `build-mac`) run on the owner's MacBook, labels `[self-hosted, macOS,
  ARM64, mac-local]`: hosted macOS arm64 runners often went unassigned for 15 min and got cancelled.
  PRs stay on `macos-latest`, and fork PR workflows need approval for every external contributor, since
  a PR runs its own workflow and could target the Mac. foo_navidrome's `scripts/mac-runner.sh
  install|status|remove` sets it up: a hidden `ghrunner` user (no admin, so no `sudo` in a job; Xcode via
  `DEVELOPER_DIR`), one runner per repo as a LaunchDaemon. Jobs wipe the persistent workspace first. A
  job waits while the Mac is off or asleep.
- **Version:** `scripts/version.sh` is the same resolver in every repo: env override
  (`PUI_VERSION` / `NAVIDROME_VERSION` / `JSP_VERSION`) → `git describe` against `v*` → `version.txt`
  (`export-subst`). No version is kept by hand. CI checks out with `fetch-depth: 0`. Run
  `git fetch --tags` after each release.
- **Release:** semantic-release with Conventional Commits (`feat` = minor;
  `fix`/`perf`/`refactor` = patch; `chore`/`docs`/`ci`/`style`/`test` = no release). Releases
  are pushed straight to `main` (the owner bypasses the PR rule) and nothing is committed back.
  `notify-n8n` publishes to foobar2000.org. If the head commit is non-releasing, dispatch the
  workflow by hand.
- **Changelog = release notes:** `CHANGELOG.md` is kept by hand: the release commit adds
  `## [X.Y.Z](compare link) (date)` with `### Highlights`/`Added`/`Fixed`/`Changed`, written for
  users. `scripts/release-notes.sh X.Y.Z` (same file in every repo) prints that section with
  wrapped lines joined; it is the GitHub release body (`generateNotesCmd`) and therefore what
  foobar2000.org gets. `verifyReleaseCmd` runs it first, so a release whose version has no
  section fails before tagging: predict the next version from the commits and write it.
- **Release asset:** one `<component>_<version>.fb2k-component` per release, labelled
  `<component> <version> (macOS + Windows x86/x64/ARM64)`. Every place that uploads it
  (`.releaserc.json`, any `gh release upload --clobber` re-upload) uses that same label.
- **Commits:** author Santiago Rodriguez only, no AI trailers. Push only at the end of an
  iteration.
- **Renovate:** each repo's `renovate.json` extends foo_navidrome's `renovate/shared.json` (Mend
  Renovate GitHub app, weekly, `chore(deps)` commits so a merge never releases, no Dependency
  Dashboard issue). PRs: the SDK tag, GitHub Actions, runner images, semantic-release, LLVM, xwin,
  and the vendored `third_party/` libraries (QuickJS-ng, miniz, bzip2, Columns UI SDK), whose PR,
  labelled `vendored`, only bumps the recorded version: the new upstream files are committed onto
  that branch by hand. Not tracked: WTL (SourceForge), lodash 3 and smp_docs (frozen on purpose).
- **CI path filters:** files that aren't part of the component don't trigger CI builds:
  `**.md`, issue forms, `LICENSE`, `.gitignore`, and local-only dev/test scripts and tools. The
  `paths-ignore` lists live in foo_ui_panels' and foo_js_panel's `build.yml` (push + PR; a new
  PR push cancels the superseded run) and in foo_navidrome's `release.yml` (push). A new
  local-only script or tool is added to that list in the same change. Anything CI builds, tests or packages with stays off
  it. A release-worthy commit that only touches ignored paths doesn't release; dispatch the
  workflow by hand.
- **CI tests:** unit tests run on PRs and manual dispatch, not on pushes to `main` (foo_navidrome:
  `tests.yml`, since its release workflow is push-only). Run `make test` (foo_navidrome: `make
  mac-test`) before pushing to `main`.

### Code style and working rules
- **Cross-platform:** every feature or fix lands on Windows and macOS. Logic goes in shared,
  SDK-free code covered by unit tests; only the wiring is per-platform.
- **No code comments:** none in `src/`, `tests/`, `scripts/`, `tools/`, the `Makefile` or the
  workflows. The *why* goes in the commit message.
- **AGENTS.md:** not updated with every change or session. Add one terse bullet only for a rule or
  gotcha that reading the code won't reveal; history and detail go in the commit message.
- **Agent instructions:** `AGENTS.md` is the project rules file for every coding agent. Claude Code
  reads it directly (since 2.1.277) as long as no `CLAUDE.md` exists in the repo or a parent folder,
  so don't add one. Notes for one area live in `docs/agents/rules/` (each one's `paths:` says which
  files it covers; open it before touching them) and workflows in `docs/agents/skills/`. `.claude/`
  stays untracked: `make hooks` links `.claude/rules` and `.claude/skills` there, so Claude Code
  still loads them by path.
- **Conventions check:** `scripts/conventions-check.py` (same file in every repo) checks what can
  be checked mechanically: one final newline, no trailing whitespace or invisible Unicode, no code
  comments (C++ raw strings and `tests/` script fixtures are data), Conventional Commit subjects
  without AI attribution, a `CHANGELOG.md` section for the next version once a releasing commit
  exists, `paths-ignore` against the files CI really uses, and the shared files against the sibling
  checkouts (this section, `release-notes.sh`, `version.sh`, the vendored contract header).
  `make hooks` (once per clone) installs the git hooks in `.githooks/` (pre-commit, commit-msg,
  pre-push) and Claude Code's hooks from `docs/agents/claude-settings.json` (an edit is checked
  as it's made, a commit is blocked until the git hooks are in). `make conventions-check` runs it
  all; CI's `conventions.yml` runs it on every push and PR without the sibling checks. Shared
  files changed in one repo fail the others' pre-push until they get the same change.
- **README and docs:** the README keeps only what a new user needs (what it is, install, first
  steps, links); everything else lives in `docs/`. Every user-visible change updates the README or
  the `docs/` guide that covers it in the same change. The MCP servers embed some `docs/` files
  (JS Panel: `api.md`, `web-ui.md`; Panels UI: `skin-configuration.md`, `features.md`,
  `js-panel-and-navidrome.md`), so renaming one means changing its `CMakeLists.txt` entry.
- **Make targets:** a command run more than once, or with easy-to-forget flags, becomes a
  `make` target.
- **Code graph:** `make graph` builds `graphify-out/` (gitignored) with graphify's tree-sitter pass
  (`graphify extract . --code-only`, no LLM; `.graphifyignore` leaves `third_party/` out). Ask it
  with `graphify query "<question>"`, `graphify explain "<name>"` or `graphify path "A" "B"`. It
  isn't refreshed on its own: run `make graph` again after changes it should see.

### Logging and diagnostics
- **Log file:** `<profile>/<component>.log` (`foo_ui_panels.log`, `foo_navidrome.log`,
  `foo_js_panel.log`). Shape:
  - WARN+ by default; INFO when the component's verbose toggle is on.
  - Rotates to `.1` past 2 MB.
  - Each session opens with an always-written NOTE banner (component, foobar2000, OS, arch,
    Wine versions).
  - Lines from before the log path is known are buffered.
- **Copy Diagnostics:** an in-memory ring of recent lines feeds the Copy Diagnostics report in
  Preferences (JS Panel: *View › JS Panel*), on both platforms. The text is pasted into public issues, so it is always
  redacted: home → `~`, user name, server host, auth/URLs (`scrubAuth`). Issue forms live in
  `.github/ISSUE_TEMPLATE/`.
- **Keep the logging matched:** a new logging or diagnostics feature (level, field, redaction,
  rotation) is mirrored in the other repos unless there's a stated reason not to.

### Test environments
- **Wine:** `~/.foobar2000` (fb2k v2.26 x64), with the components in
  `profile/user-components-x64/<name>/`. Each repo's `win-build`/`deploy` installs its own DLL,
  and the others stay as last installed. `tools/wclick.c` (originally from foo_ui_panels) posts
  clicks and keys without touching the host pointer.
- **Linux Wine on a Mac:** foo_navidrome's `scripts/wine-linux.sh` runs Arch's wine-staging and
  the AUR `foobar2000` in a container (colima profile `foo-wine`, vz + Rosetta; local Docker on
  Linux) with `win11-arm.sh`'s commands: on a Mac `ui-test.sh wine` re-runs itself inside it, and
  every repo has `make wine` / `wine-<cmd>`. Rosetta runs no 32-bit Windows code (x64 only) and
  now and then aborts a start (`xsave` assertion): rerun. Xvfb needs `-noreset` or it loses the
  RandR mode. WebView2 is the Fixed Version cab, registered under EdgeUpdate `Clients` and
  `ClientState`. As on Arch, there's no Segoe UI and Wine's builtin MSVC DLLs load: its
  `msvcp140_atomic_wait` aborts foobar2000 on a failed HTTP request.
- **macOS VM:** `../macos-devbox` (`mvm`, dockur/macos, Intel guest). **Windows 11 VM:**
  `../windows-devbox` (`wvm`, dockur/windows), for Dark Mode, DPI and native theming that Wine
  fakes. Never `docker prune`/`rm`/`rmi`.
- **macOS VM on a Mac (terminal-mac):** foo_navidrome's `scripts/terminal-mac.sh` over
  github.com/govijr/terminal-mac (VM `default`, latest macOS, user `dev`). Files, config and
  logs go over ssh (Remote Login on in the guest, key put there by `provision`); screenshots
  and input go through terminal-mac's guest helper, in screen points. It has `mvm`'s commands, so
  on a Mac `MVM` and `ui-test.sh mac` (foo_ui_panels, foo_navidrome) and foo_js_panel's
  `ui-test.sh mac-vm` use it, and this Mac's own foobar2000 and desktop stay untouched.
  `provision` also makes Panels UI the UI module and puts two silent tracks in the default
  playlist; `seed` copies foo_navidrome's settings. Its drag is one atomic action, too quick for
  an `NSDraggingSession`. "No guest display is available" = the guest's display slept, which
  also locks the session: `provision` sets `pmset displaysleep 0 sleep 0` so it doesn't, and a
  locked session is unlocked by hand from `terminal-mac open`/`view`. Its menu bar ignores a
  click right after foobar2000 launches, so the mac drivers wait for `lsappinfo front` and retry.
- **Windows 11 ARM VM (Apple Silicon Mac):** foo_navidrome's `scripts/win11-arm.sh` (QEMU +
  HVF, launchd jobs). Every repo drives it with the same `make win11-arm*` targets; foo_ui_panels
  and foo_js_panel point at `../foo_navidrome/scripts/win11-arm.sh` (`WIN11_ARM=`). `deploy <dll>` installs into
  `user-components-arm64ec/<dll name>`, `push` copies a folder in, `COMPONENT=` picks the log
  `fb2k log` reads, `make win11-arm-test` runs each repo's unit tests in the guest. Windows
  ignores the QEMU tablet, so `click [X Y]` and `tap 'X,Y;wait,MS;key,VK'` click from inside
  the desktop session (scheduled task + `SetCursorPos`/`mouse_event`); `tap` runs a whole
  sequence in one go so a popup menu stays open for the next click.
- **All three Windows builds run in that one VM:** ARM64EC natively, x64 in the same ARM
  foobar2000 (an ARM64EC process loads x64 DLLs), x86 in a portable 32-bit foobar2000 at
  `C:\fb2k-x86` (`FB2K_ARCH=x86`, foo_ui_panels and foo_js_panel: `ARCH=x86`; `provision` installs it once and
  seeds its profile from the ARM one). `fb2k stop` closes whichever build is running.
- **UI tests:** every repo drives the real foobar2000 with one script,
  `scripts/ui-test.sh <platform> <scenario>` (foo_ui_panels and foo_navidrome: `wine|win11|mac`;
  foo_js_panel so far: `mac` = this Mac's foobar2000, `mac-vm`, `win11-arm`): each scenario is written once over a small
  per-platform driver and asserts on the component log, the process and crash reports.
  `ui-test.sh compare <scenario> [platforms]` prints a step matrix that marks where platforms
  differ (`PARALLEL=1` runs them at once; one test agent per platform works the same way).
  Run Windows changes on Wine *and* the Win11 VM: Wine is an emulation and real Windows
  differs (dark-mode theming, popups, focus). Check the screenshots, not only the log.

### Troubleshooting
- **DLL fails to load** ("No access to memory location"; fb2k falls back to the Default UI):
  usually a foobar2000 object created at static init. Create it lazily.
- **Is the DLL loaded under Wine?** `grep -i foo_ /proc/$(pgrep -f 'foobar2000[.]exe')/maps`.
  Check the component log for a new session banner.
- **`pkill -f`/`pgrep -f`:** a pattern that also appears in your own command line kills your
  shell. Use `'foobar2000[.]exe'`.
- **No debugger:** logging is the diagnostic channel. Add log lines at decision points instead
  of guessing.
- **Build breaks right after an SDK sync:** see SDK › "Upstream breakage" before touching our
  code.

## Architecture

Shared C++ core + per-platform UI/HTTP layers, laid out like foo_ui_panels:

```
src/core/            shared by both platforms: SDK-free logic + SDK glue (main.cpp + one .cpp per topic) + stdafx.h prefix header
                     + cross-component service contracts. Anything a platform could share goes here.
src/platform/mac/    macOS only: ObjC++ transport/settings adapters, service registration, AppKit UI
src/platform/win/    Windows only: WinHTTP/ATL adapters, registration, Win32 UI, foo_navidrome.vcxproj
third_party/wtl/     vendored WTL headers (Windows builds; CI wires it via Directory.Build.targets)
third_party/columns_ui-sdk/  vendored Columns UI SDK (0BSD): the CUI panel's uie::window contract
tests/               SDK-free unit tests over src/core
```
Includes are relative, foo_ui_panels-style: platform files use `"../../core/X.h"`, tests use `"../src/core/X.h"`, siblings in the same folder use bare names. `version_generated.h` stays at the repo root (every toolchain has the repo root on its include path: Xcode `$(SRCROOT)`, vcxproj `../../..`, clang-cl `-I $REPO`). The Xcode project/workspace stay at the repo root (the workspace's `../SDK/...` refs assume it); their groups point into `src/`. File bullets below use bare names — `src/core/` unless the name says otherwise:

## Development

`Makefile` wraps scripts as `make` targets (`make help`). `<os>-<action>` scheme. E.g. `make test` (fast Linux clang-cl+wine unit tests), `make mac-test`, `make win-build`/`win-install`, `make win-build-launch` (build+install+relaunch Wine foobar), `make mac-build`/`mac-release`, `make win11-arm-*`, `make mac-vm-*`.

### Build layout (siblings required)
```
foobar2000/
  SDK/, helpers/, shared/, foobar2000_component_client/
  foo_navidrome/        ← this repo
pfc/                    ← sibling of foobar2000/
```

### macOS
Open `foo_navidrome.xcworkspace` (not the bare xcodeproj) → build `foo_navidrome` scheme → `./scripts/install-macos.sh` → restart foobar2000.

### Windows
VS 2026 (toolset v145), `src/platform/win/foo_navidrome.vcxproj` (update `<ProjectReference>` GUIDs to local SDK). Build Release|x64, copy `.dll` to `%APPDATA%\foobar2000\user-components\foo_navidrome\`.

### Versioning + dev loop
One resolver: `scripts/version.sh` → `version_generated.h` (gitignored) → `DECLARE_COMPONENT_VERSION`, i.e. what foobar2000 shows under *Preferences › Components* (read from the binary at load — nothing to update inside foobar, just swap the DLL/bundle and restart). Order: `$NAVIDROME_VERSION` (releases pass semantic-release's version — the tag doesn't exist yet while they build; an explicit `--patch/--minor/--major` bump too) → `git describe` against the last `v*` tag (`1.21.2` on a clean tag, `1.21.2-dev.3+2a46400[.dirty]` after it) → `version.txt`, only read in a tree without `.git`: in the repo it's a `$Format:%(describe…)$` placeholder that `git archive` (GitHub source zips) expands (`.gitattributes` `export-subst`), so no version number is ever maintained by hand — releases are the `v*` tags. Every build path calls it: `win-build-local.sh`, `win-build-mac.sh`, Xcode's "Generate Version Header" phase, `mac-dev-build.sh`/`mac-ci-build.sh` (as the `NAVIDROME_VERSION` build setting), `mac-vm-build.sh` (resolved on the host: the guest copy and `mac-dev-build.sh`'s SDK-tree copy have no `.git`), `build-windows.yml` (`fetch-depth: 0` so dispatch builds see tags). **Run `git fetch --tags` after a release merges** or local builds describe against the previous tag. Check what a guest actually loaded: `make win11-ui ARGS='prefs components'`.
```bash
./scripts/mac-dev-build.sh                # build, install (no bump)
./scripts/mac-dev-build.sh --patch/--minor/--major/--no-install/--new-release   # bump = last tag + 1; --new-release needs one
```
`win-build-local.sh` mirrors this (same bump flags, default no bump). A bump counts from the last release tag (`version.sh --base`) and is only stamped, never written to the tree. Symmetric `make {win,mac}-build-{patch,minor,major}` targets.

## Where the rest lives
- Subsystem decisions and gotchas load with the files they cover, from `docs/agents/rules/`: `code.md`
  (any source file), `subsonic.md`, `tracks.md`, `browser.md`, `enrichment.md`, `smart-fade.md`,
  `settings.md`, `platform-win.md`, `platform-mac.md`, `build.md`, `testing.md`.
- VM testing and the release pipeline are the `vm-testing` and `release-pipeline` skills.

## Decisions & Constraints

- Linux is intentionally unsupported (no foobar2000 Linux build).

- **License: MIT for our code only.** SDK + PFC are under the foobar2000 author's own terms, not committed here.

- Subsonic salt stored in `cfg_salt`, default `"fb2k_navidrome"`.

- GUIDs live in `NavidromeGuids.h` (`navidrome::guids::*`). Regenerate when forking.

## Gotchas

- **Release builds are warning-free on both platforms; keep them that way so a new warning stands out.** SDK-side noise is silenced, never our own: `scripts/mac-workspace.xcconfig` (passed with `-xcconfig` by `mac-ci-build.sh`/`mac-dev-build.sh`, applies to every workspace target) defines `NDEBUG` in Release (pfc-lite.h's `#pragma message` otherwise fires in every TU), adds `-Wno-documentation-deprecated-sync` (SDK/playlist.h's `\deprecated` doc comments without an attribute), and `-Wno-unused-variable` for the `foobar2000_SDK` project only (keyed by `$(PROJECT_NAME)`). Real use of a deprecated SDK API still warns: `FB2K_DEPRECATED` is `[[deprecated]]` (`shared.h`), and nothing of ours triggers it today. Our ObjC blocks name `self->_ivar` explicitly (`CLANG_WARN_OBJC_IMPLICIT_RETAIN_SELF` is on). Windows: our sources are clean under clang-cl `/W3` (the local build uses `/w`; every warning at `/W3` comes from SDK headers); CI's msbuild prints warnings (`/clp:WarningsOnly;ErrorsOnly;Summary`).
