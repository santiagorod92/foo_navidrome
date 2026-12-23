---
paths:
  - "src/platform/mac/**"
---

# macOS platform layer

- `NavidromePlugin.mm` — macOS registration: main prefs page, `library_viewer` factory, Media Library page, the two `ui_element_mac`s. Each other prefs page is its own controller + page factory: `NavidromeRadioPrefsController.mm`, `NavidromeLibrariesPrefsController.mm`, `NavidromeBrowserSectionsPrefsController.mm`, `NavidromeAudioMusePrefsController.mm` (mirrors the Windows `*PrefsWin.cpp` files).
- `src/platform/mac/NavidromeBrowserController.*` — browser `NSViewController`, in two implementation files: `NavidromeBrowserController.mm` (view setup, tree, loading, enqueue, outline data source/delegate) and `NavidromeBrowserController+Actions.mm` (category `(Actions)`: star/rate, bookmarks, playlist upload/CRUD, downloads, radio, podcasts, the menu's `-menuNeedsUpdate:`, the NSAlert prompts). `NavidromeBrowserController+Private.h` holds the class extension — **with explicit ivars**, because a category in another TU can't see auto-synthesized `_ivars` — plus the category's method list and the shared `NBCStr()`/`NBCBrowserClient()`. A new private method used across the two files goes in that header (ARC makes an undeclared selector an error). The controller is mounted 3 ways (prefs sub-page, standalone window, dockable `ui_element_mac_navidrome`);
- `src/platform/mac/NavidromePreferencesController.*` — main prefs page (server, custom headers editor, streaming, rescan, diagnostics).
- **Embedded browser: three mount points, one `NSViewController` class**, each mount creating a fresh instance (Cocoa requires one superview per NSView). Data sharing happens at the model layer (`SubsonicClient` singleton), not the VC.
- Every `SubsonicClient.h` model class needs a matching `@implementation` in `SubsonicClient.mm`, even if empty — an `@interface` alone compiles but fails at **link** time (`Undefined symbols ... _OBJC_CLASS_$_...`), not compile time.
- **No unified "Library viewers" list page on foobar2000 v2 Mac** — each `library_viewer` registers its own `preferences_page` parented to `guid_media_library` to get an entry point there. `library_viewer.get_preferences_page()` must return that Media-Library-parented GUID, not the Tools-parented one.
- **`init_stage_callback`/`FB2K_ON_INIT_STAGE` never dispatches on macOS** — silent no-op, no error, no console output. Use `initquit::on_init` instead (fires both platforms; playlists are already loaded by then).
- **`NSViewController` multi-mount pattern:** foobar's Mac prefs pages and `ui_element_mac::instantiate()` both just take a `fb2k::wrapNSObject`-wrapped `NSViewController`. Never share one VC instance across mount points (Cocoa: one superview per view) — each mount creates its own; data sharing is at the model layer. `ui_element_mac` may call `instantiate()` more than once per session (dock/undock/split) — never cache a VC across calls.
- ObjC `NavidromeNode` is a thin view-model over the shared C++ browser core, bridged via `+wrapCoreNode:`/`-coreNode`; `NavidromeNodeType`/`NavidromeCategoryKind` must stay declared in the same order as the C++ enums (bridged by cast).
