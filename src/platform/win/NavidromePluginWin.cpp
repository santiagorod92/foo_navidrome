#include "stdafx.h"
#include "BrowserWindow.h"
#include "SubsonicClientWin.h"
#include "../../core/MediaEnrichmentLogic.h"
#include "../../core/NavidromePlaylistSync.h"
#include "../../core/NavidromeDebugLog.h"
#include "../../core/NavidromeAudioMuse.h"
#include "../../core/NavidromeDiagnostics.h"
#include "../../core/NavidromeGuids.h"
#include "../../core/NavidromeSettings.h"
#include "../../../third_party/panels_ui/src/update/updater.h"
#include "../../core/NavidromeLibraryPlatform.h"
#include "../../core/LastFm.h"
#include "../../core/LibraryIndex.h"
#include "BrowserPrompts.h"
#include "EsLyricBridge.h"
#include "WinUi.h"
#include <SDK/cfg_var.h>
#include <SDK/album_art.h>
#include <SDK/album_art_helpers.h>
#include <SDK/initquit.h>
#include <SDK/play_callback.h>
#include <algorithm>
#include <memory>
#include <string>
#include <shellapi.h>
#include <cctype>
#include <chrono>
#include <mutex>
#include <set>
#include <thread>
#pragma comment(lib, "winhttp.lib")

namespace {

    void refreshEsLyricBridge() {
        auto ctx = navidrome::SubsonicClientWin::get().snapshot();
        std::string err = navidrome::EsLyricBridge::installOrUpdate(ctx);
        if (!err.empty())
            console::print(navidrome::trf("ESLyric bridge error: {0}", { err }).c_str());
    }
}

void navidrome::serverSettingsChanged() {
    navidrome::CoverCache::instance().clear();
    navidrome::SubsonicClientWin::get().refreshMusicFolders();
    refreshEsLyricBridge();
    BrowserWindow::reloadAllOpen();
}

using navidrome::win::u8ToWide;
using navidrome::win::wToU8;
using navidrome::win::trw;

class NavidromeHeadersWindow : public CWindowImpl<NavidromeHeadersWindow> {
public:
    DECLARE_WND_CLASS(L"foo_navidrome_HeadersWnd")

    static NavidromeHeadersWindow& get() { static NavidromeHeadersWindow inst; return inst; }

    void show() {
        if (!IsWindow()) {
            Create(nullptr, CWindow::rcDefault, trw("Navidrome — Custom HTTP Headers").c_str(),
                   WS_OVERLAPPEDWINDOW, 0);
            const navidrome::win::UiScale s(*this);
            SetWindowPos(nullptr, 0, 0, s(520), s(360),
                         SWP_NOMOVE | SWP_NOZORDER | SWP_SHOWWINDOW);
        } else {
            ShowWindow(SW_SHOW);
            SetForegroundWindow(*this);
        }
        loadText();
    }

    BEGIN_MSG_MAP(NavidromeHeadersWindow)
        MSG_WM_ERASEBKGND(OnEraseBkgnd)
        MSG_WM_CREATE(OnCreate)
        MSG_WM_SIZE(OnSize)
        COMMAND_ID_HANDLER_EX(IDC_CF,     OnCloudflare)
        COMMAND_ID_HANDLER_EX(IDC_SAVE,   OnSave)
        COMMAND_ID_HANDLER_EX(IDC_CANCEL, OnCancel)
    END_MSG_MAP()

    BOOL OnEraseBkgnd(CDCHandle dc) { navidrome::win::eraseLikeDialog(*this, dc); return TRUE; }

private:
    enum { IDC_EDIT = 3001, IDC_CF = 3002, IDC_SAVE = 3003, IDC_CANCEL = 3004, IDC_HINT = 3005 };
    CEdit m_edit;
    int   m_lineH = 16;
    fb2k::CCoreDarkModeHooks m_darkMode;

    LRESULT OnCreate(LPCREATESTRUCT) {
        HFONT f = navidrome::win::uiFont(*this);
        m_lineH = navidrome::win::lineHeight(*this, f);
        auto setFont = [&](HWND h) { navidrome::win::setFont(h, f); };

        HWND hint = CreateWindowW(L"STATIC",
            trw("One header per line, as  Name: Value  (e.g. for a Cloudflare Zero Trust tunnel).").c_str(),
            WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, *this,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_HINT)), nullptr, nullptr);
        setFont(hint);

        m_edit.Create(*this, CWindow::rcDefault, nullptr,
            WS_CHILD | WS_VISIBLE | WS_BORDER | WS_VSCROLL |
            ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN, 0, IDC_EDIT);
        m_edit.SetFont(f);

        auto mkBtn = [&](int id, const wchar_t* label) {
            HWND b = CreateWindowW(L"BUTTON", label, WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                0, 0, 10, 10, *this,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
            setFont(b);
        };
        mkBtn(IDC_CF,     trw("Cloudflare headers").c_str());
        mkBtn(IDC_SAVE,   trw("Save").c_str());
        mkBtn(IDC_CANCEL, trw("Cancel").c_str());
        m_darkMode.AddDialogWithControls(*this);
        return 0;
    }

    LRESULT OnSize(UINT, CSize sz) {
        using navidrome::win::fitWidth;
        const navidrome::win::UiScale s(*this);
        const int pad = s(10), btnH = (std::max)(s(26), m_lineH + s(10)), hintH = m_lineH;
        int w = sz.cx, h = sz.cy;
        ::SetWindowPos(GetDlgItem(IDC_HINT), nullptr, pad, pad, w - 2 * pad, hintH,
                       SWP_NOZORDER);
        m_edit.SetWindowPos(nullptr, pad, pad + hintH + s(4), w - 2 * pad,
                            h - hintH - btnH - 3 * pad - s(4), SWP_NOZORDER);
        int by = h - btnH - pad;
        HWND cf = GetDlgItem(IDC_CF), save = GetDlgItem(IDC_SAVE), cancel = GetDlgItem(IDC_CANCEL);
        int cfW = fitWidth(cf, s, 24, 130), saveW = fitWidth(save, s, 24, 80),
            cancelW = fitWidth(cancel, s, 24, 80);
        ::SetWindowPos(cf,     nullptr, pad, by, cfW, btnH, SWP_NOZORDER);
        ::SetWindowPos(cancel, nullptr, w - pad - cancelW, by, cancelW, btnH, SWP_NOZORDER);
        ::SetWindowPos(save,   nullptr, w - 2 * pad - cancelW - saveW, by, saveW, btnH, SWP_NOZORDER);
        return 0;
    }

    void loadText() {
        std::wstring w = u8ToWide(navidrome::cfg_custom_headers.get().c_str());
        m_edit.SetWindowText(w.c_str());
    }

    std::string editTextU8() {
        int len = m_edit.GetWindowTextLength();
        std::wstring w(len + 1, L'\0');
        m_edit.GetWindowText(&w[0], len + 1);
        w.resize(len);
        return wToU8(w);
    }

    void OnSave(UINT, int, HWND) {
        navidrome::cfg_custom_headers.set(editTextU8().c_str());
        navidrome::CoverCache::instance().clear();
        navidrome::SubsonicClientWin::get().refreshMusicFolders();
        refreshEsLyricBridge();
        ShowWindow(SW_HIDE);
    }

    void OnCancel(UINT, int, HWND) { ShowWindow(SW_HIDE); }

    void OnCloudflare(UINT, int, HWND) {
        std::string text = editTextU8();
        std::string lower = text;
        for (char& c : lower) c = (char)tolower((unsigned char)c);
        auto ensure = [&](const char* headerName) {
            std::string needle = headerName;
            for (char& c : needle) c = (char)tolower((unsigned char)c);
            if (lower.find(needle) != std::string::npos) return;
            if (!text.empty() && text.back() != '\n') text += "\r\n";
            text += headerName;
            text += ": ";
            text += "\r\n";
            lower += needle;
        };
        ensure("CF-Access-Client-Id");
        ensure("CF-Access-Client-Secret");
        m_edit.SetWindowText(u8ToWide(text).c_str());
        m_edit.SetFocus();
    }
};

class NavidromePrefsInstance : public CWindowImpl<NavidromePrefsInstance, CWindow,
                                   CWinTraits<WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS | WS_VSCROLL>>,
                               public preferences_page_instance {
public:
    DECLARE_WND_CLASS(L"foo_navidrome_PrefsWnd")

    explicit NavidromePrefsInstance(preferences_page_callback::ptr cb) : m_cb(cb) {}

    HWND      get_wnd() override { return m_hWnd; }
    t_uint32  get_state() override {
        return preferences_state::dark_mode_supported |
               (m_changed ? preferences_state::changed | preferences_state::resettable : 0);
    }
    void apply()  override {
        saveSettings();
        navidrome::CoverCache::instance().clear();
        navidrome::SubsonicClientWin::get().refreshMusicFolders();
        refreshEsLyricBridge();
        m_changed = false;
        notifyCb();
    }
    void reset()  override {
        SetDlgItemText(IDC_URL,  L"http://localhost:4533/");
        SetDlgItemText(IDC_USER, L"");
        SetDlgItemText(IDC_PASS, L"");
        SetDlgItemText(IDC_APIKEY, L"");
        CheckDlgButton(IDC_SCROBBLE, BST_CHECKED);
        CheckDlgButton(IDC_LYRICS_META, BST_UNCHECKED);
        m_translation.SetCurSel(0);
        m_libraryPath.SetCurSel(0);
        CheckDlgButton(IDC_VERBOSE, BST_UNCHECKED);
        m_format.SetCurSel(0);
        m_bitrate.SetCurSel(0);
        m_language.SetCurSel(0);
        SetDlgItemText(IDC_LASTFM_KEY, L"");
        m_changed = true; notifyCb();
    }

    BEGIN_MSG_MAP(NavidromePrefsInstance)
        MSG_WM_ERASEBKGND(OnEraseBkgnd)
        MSG_WM_CREATE(OnCreate)
        MSG_WM_SIZE(OnSize)
        MSG_WM_VSCROLL(OnVScroll)
        MSG_WM_MOUSEWHEEL(OnMouseWheel)
        MESSAGE_HANDLER(WM_COMMAND, OnChildFocus)
        MESSAGE_HANDLER_EX(WM_CTLCOLORSTATIC, OnCtlColorStatic)
        MESSAGE_HANDLER_EX(WM_TEST_RESULT, OnTestResult)
        MESSAGE_HANDLER_EX(WM_SCAN_STATUS, OnScanStatus)
        MESSAGE_HANDLER_EX(WM_DIAG_READY, OnDiagReady)
        COMMAND_HANDLER_EX(IDC_PROFILE, CBN_SELCHANGE, OnProfileSelected)
        COMMAND_HANDLER_EX(IDC_PROFILE_ADD, BN_CLICKED, OnProfileAdd)
        COMMAND_HANDLER_EX(IDC_PROFILE_REMOVE, BN_CLICKED, OnProfileRemove)
        COMMAND_HANDLER_EX(IDC_URL,  EN_CHANGE, OnChanged)
        COMMAND_HANDLER_EX(IDC_USER, EN_CHANGE, OnChanged)
        COMMAND_HANDLER_EX(IDC_PASS, EN_CHANGE, OnChanged)
        COMMAND_HANDLER_EX(IDC_APIKEY, EN_CHANGE, OnChanged)
        COMMAND_HANDLER_EX(IDC_TEST, BN_CLICKED, OnTest)
        COMMAND_HANDLER_EX(IDC_HEADERS, BN_CLICKED, OnHeaders)
        COMMAND_HANDLER_EX(IDC_SCROBBLE, BN_CLICKED, OnChanged)
        COMMAND_HANDLER_EX(IDC_LYRICS_META, BN_CLICKED, OnChanged)
        COMMAND_HANDLER_EX(IDC_VERBOSE, BN_CLICKED, OnChanged)
        COMMAND_HANDLER_EX(IDC_FORMAT,  CBN_SELCHANGE, OnChanged)
        COMMAND_HANDLER_EX(IDC_BITRATE, CBN_SELCHANGE, OnChanged)
        COMMAND_HANDLER_EX(IDC_LANGUAGE, CBN_SELCHANGE, OnChanged)
        COMMAND_HANDLER_EX(IDC_TRANSLATION, CBN_SELCHANGE, OnChanged)
        COMMAND_HANDLER_EX(IDC_LIBRARY_PATH, CBN_SELCHANGE, OnChanged)
        COMMAND_HANDLER_EX(IDC_LASTFM_KEY, EN_CHANGE, OnChanged)
        COMMAND_HANDLER_EX(IDC_RESCAN, BN_CLICKED, OnRescan)
        COMMAND_HANDLER_EX(IDC_DIAG, BN_CLICKED, OnCopyDiagnostics)
        COMMAND_HANDLER_EX(IDC_LOGDIR, BN_CLICKED, OnOpenLogFolder)
        COMMAND_HANDLER_EX(IDC_UPDATES, BN_CLICKED, OnCheckUpdates)
    END_MSG_MAP()

    BOOL OnEraseBkgnd(CDCHandle dc) { navidrome::win::eraseLikeDialog(*this, dc); return TRUE; }

    void OnSize(UINT, CSize sz) {
        if (!m_credit[0]) return;
        using namespace navidrome::win;
        const UiScale s(*this);
        const int lineH = lineHeight(*this, uiFont(*this));
        const int pad = s(8);
        const int creditY = (std::max)(m_minCreditY, static_cast<int>(sz.cy) - pad - 3 * lineH);
        m_contentH = creditY + 3 * lineH + pad;
        scrollTo(m_scrollY);
        int y = creditY - m_scrollY;
        for (HWND h : m_credit) {
            ::SetWindowPos(h, nullptr, pad, y, textWidth(h) + s(4), lineH, SWP_NOZORDER);
            y += lineH;
        }
    }

    void scrollTo(int pos) {
        CRect rc;
        GetClientRect(&rc);
        pos = (std::max)(0, (std::min)(pos, m_contentH - rc.Height()));
        SCROLLINFO si{ sizeof(si), SIF_RANGE | SIF_PAGE | SIF_POS };
        si.nMax = (std::max)(0, m_contentH - 1);
        si.nPage = static_cast<UINT>(rc.Height());
        si.nPos = pos;
        SetScrollInfo(SB_VERT, &si, TRUE);
        if (pos == m_scrollY) return;
        const int dy = m_scrollY - pos;
        m_scrollY = pos;
        ScrollWindowEx(0, dy, nullptr, nullptr, nullptr, nullptr, SW_SCROLLCHILDREN | SW_INVALIDATE | SW_ERASE);
    }

    int scrollStep() {
        return navidrome::win::lineHeight(*this, navidrome::win::uiFont(*this)) * 2;
    }

    void OnVScroll(UINT code, UINT, CScrollBar) {
        CRect rc;
        GetClientRect(&rc);
        SCROLLINFO si{ sizeof(si), SIF_TRACKPOS };
        switch (code) {
            case SB_LINEUP:        scrollTo(m_scrollY - scrollStep()); break;
            case SB_LINEDOWN:      scrollTo(m_scrollY + scrollStep()); break;
            case SB_PAGEUP:        scrollTo(m_scrollY - rc.Height()); break;
            case SB_PAGEDOWN:      scrollTo(m_scrollY + rc.Height()); break;
            case SB_TOP:           scrollTo(0); break;
            case SB_BOTTOM:        scrollTo(m_contentH); break;
            case SB_THUMBTRACK:
            case SB_THUMBPOSITION: GetScrollInfo(SB_VERT, &si); scrollTo(si.nTrackPos); break;
            default: break;
        }
    }

    BOOL OnMouseWheel(UINT, short delta, CPoint) {
        scrollTo(m_scrollY - delta * scrollStep() * 3 / (2 * WHEEL_DELTA));
        return TRUE;
    }

    CRect childRect(HWND child) {
        CRect rc;
        ::GetWindowRect(child, &rc);
        ScreenToClient(&rc);
        return rc;
    }

    void ensureVisible(HWND child) {
        CRect page;
        GetClientRect(&page);
        const CRect rc = childRect(child);
        const int margin = navidrome::win::UiScale(*this)(8);
        if (rc.top < margin)
            scrollTo(m_scrollY + rc.top - margin);
        else if (rc.bottom > page.bottom - margin)
            scrollTo(m_scrollY + rc.bottom - page.bottom + margin);
    }

    void scrollIntoView(HWND child) {
        const int top = childRect(child).top;
        if (HWND next = GetNextDlgTabItem(child, FALSE); next && childRect(next).top > top) ensureVisible(next);
        if (HWND prev = GetNextDlgTabItem(child, TRUE); prev && childRect(prev).top < top) ensureVisible(prev);
        ensureVisible(child);
    }

    LRESULT OnChildFocus(UINT, WPARAM wp, LPARAM lp, BOOL& handled) {
        handled = FALSE;
        const UINT code = HIWORD(wp);
        if (lp && (code == EN_SETFOCUS || code == CBN_SETFOCUS || code == BN_SETFOCUS))
            scrollIntoView(reinterpret_cast<HWND>(lp));
        return 0;
    }

    void refreshScrollbarTheme() {
        bool dark = false;
        if (auto cfg = ui_config_manager::tryGet(); cfg.is_valid()) dark = cfg->is_dark_mode();
        ::SetWindowTheme(*this, dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
    }


    LRESULT OnCtlColorStatic(UINT msg, WPARAM wp, LPARAM lp) {
        LRESULT brush = DefWindowProc(msg, wp, lp);
        const HWND ctrl = reinterpret_cast<HWND>(lp);
        if (std::find(std::begin(m_credit), std::end(m_credit), ctrl) != std::end(m_credit))
            ::SetTextColor(reinterpret_cast<HDC>(wp), ::GetSysColor(COLOR_GRAYTEXT));
        return brush;
    }

private:
    enum { IDC_URL=1001, IDC_USER=1002, IDC_PASS=1003, IDC_TEST=1004, IDC_STATUS=1005,
           IDC_HEADERS=1006, IDC_SCROBBLE=1007, IDC_FORMAT=1008, IDC_BITRATE=1009,
           IDC_RESCAN=1010, IDC_SCAN_STATUS=1011, IDC_DIAG=1012, IDC_LOGDIR=1013,
           IDC_DIAG_STATUS=1014, IDC_LANGUAGE=1015, IDC_PROFILE=1016, IDC_PROFILE_ADD=1017,
           IDC_PROFILE_REMOVE=1018, IDC_LASTFM_KEY=1019, IDC_VERBOSE=1020, IDC_LYRICS_META=1021, IDC_TRANSLATION=1022,
           IDC_LIBRARY_PATH=1023, IDC_UPDATES=1024, IDC_APIKEY=1025 };

    static constexpr UINT WM_TEST_RESULT = WM_USER + 200;
    static constexpr UINT WM_SCAN_STATUS = WM_USER + 201;
    static constexpr UINT WM_DIAG_READY = WM_USER + 202;

    struct ScanProgress {
        bool        ok       = false;
        bool        done     = false;
        long long   count    = 0;
        std::string error;
    };

    LRESULT OnCreate(LPCREATESTRUCT) {
        using namespace navidrome::win;
        const UiScale s(*this);
        const HFONT f = uiFont(*this);
        auto make = [&](const wchar_t* cls, const wchar_t* text, DWORD style, int id = 0) {
            if (std::wcscmp(cls, L"BUTTON") == 0) style |= BS_NOTIFY;
            HWND h = CreateWindowW(cls, text, WS_CHILD|WS_VISIBLE|style, 0,0,0,0, *this,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
            setFont(h, f);
            return h;
        };

        HWND lblProf = make(L"STATIC", trw("Server:").c_str(),      0);
        HWND lblUrl  = make(L"STATIC", trw("Server URL:").c_str(),  0);
        HWND lblUser = make(L"STATIC", trw("Username:").c_str(),    0);
        HWND lblPass = make(L"STATIC", trw("Password:").c_str(),    0);
        HWND lblApiKey = make(L"STATIC", trw("API key:").c_str(),   0);
        HWND lblFmt  = make(L"STATIC", trw("Stream as:").c_str(),   0);
        HWND lblRate = make(L"STATIC", trw("Max bitrate:").c_str(), 0);
        HWND lblLang = make(L"STATIC", trw("Language:").c_str(), 0);
        HWND lblLastFm = make(L"STATIC", trw("Last.fm API key:").c_str(), 0);
        HWND lblTrans = make(L"STATIC", trw("Translations:").c_str(), 0);
        HWND lblLibPath = make(L"STATIC", trw("Library paths:").c_str(), 0);

        const DWORD editSty = WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL;
        HWND url  = make(L"EDIT", L"", editSty, IDC_URL);
        HWND user = make(L"EDIT", L"", editSty, IDC_USER);
        HWND pass = make(L"EDIT", L"", editSty|ES_PASSWORD, IDC_PASS);
        HWND apikey = make(L"EDIT", L"", editSty|ES_PASSWORD, IDC_APIKEY);
        HWND apiKeyHint = make(L"STATIC",
                              trw("Optional. A revocable key from Navidrome 0.65+ (your account › Players), used instead of the user name and password.").c_str(),
                              SS_LEFT|SS_NOPREFIX);

        m_profile.Create(*this, CWindow::rcDefault, nullptr,
            WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST, 0, IDC_PROFILE);
        m_profile.SetFont(f);
        HWND profAdd = make(L"BUTTON", trw("Add…").c_str(), WS_TABSTOP|BS_PUSHBUTTON, IDC_PROFILE_ADD);
        HWND profDel = make(L"BUTTON", trw("Remove").c_str(), WS_TABSTOP|BS_PUSHBUTTON, IDC_PROFILE_REMOVE);

        HWND test   = make(L"BUTTON", trw("Test Connection").c_str(), WS_TABSTOP|BS_PUSHBUTTON, IDC_TEST);
        HWND status = make(L"STATIC", L"", SS_LEFT|SS_ENDELLIPSIS, IDC_STATUS);
        HWND hdr    = make(L"BUTTON", trw("Custom Headers…").c_str(), WS_TABSTOP|BS_PUSHBUTTON, IDC_HEADERS);
        HWND scr    = make(L"BUTTON", trw("Report plays to Navidrome (scrobbling)").c_str(),
                           WS_TABSTOP|BS_AUTOCHECKBOX, IDC_SCROBBLE);
        HWND lyrMeta = make(L"BUTTON", trw("Add Navidrome lyrics to the track's metadata").c_str(),
                            WS_TABSTOP|BS_AUTOCHECKBOX, IDC_LYRICS_META);
        HWND lyrHint = make(L"STATIC",
                            trw("Lyrics panels and scripts that read %syncedlyrics% or %lyrics% can show them. Nothing is written to the audio file.").c_str(),
                            SS_LEFT|SS_NOPREFIX);

        m_translation.Create(*this, CWindow::rcDefault, nullptr,
            WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST, 0, IDC_TRANSLATION);
        m_translation.SetFont(f);
        for (const auto& opt : navidrome::lyricsTranslationLayoutOptions())
            m_translation.AddString(trw(opt.label).c_str());

        m_format.Create(*this, CWindow::rcDefault, nullptr,
            WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST, 0, IDC_FORMAT);
        m_format.SetFont(f);
        for (const auto& opt : navidrome::streamFormatOptions())
            m_format.AddString(trw(opt.label).c_str());

        m_bitrate.Create(*this, CWindow::rcDefault, nullptr,
            WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST, 0, IDC_BITRATE);
        m_bitrate.SetFont(f);
        for (int kbps : navidrome::maxBitrateOptions()) {
            m_bitrate.AddString(kbps == 0
                ? trw("Unlimited").c_str()
                : (std::to_wstring(kbps) + L" kbps").c_str());
        }

        m_language.Create(*this, CWindow::rcDefault, nullptr,
            WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST, 0, IDC_LANGUAGE);
        m_language.SetFont(f);
        for (const auto& opt : navidrome::i18n::languageOptions())
            m_language.AddString(trw(opt.label).c_str());
        HWND langHint = make(L"STATIC", trw("Restart foobar2000 to apply.").c_str(), SS_LEFT|SS_NOPREFIX);
        HWND lastFm = make(L"EDIT", L"", editSty|ES_PASSWORD, IDC_LASTFM_KEY);
        HWND lastFmHint = make(L"STATIC", trw("Optional. Fills in artist biographies the server has none for.").c_str(), SS_LEFT|SS_NOPREFIX);

        m_libraryPath.Create(*this, CWindow::rcDefault, nullptr,
            WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST, 0, IDC_LIBRARY_PATH);
        m_libraryPath.SetFont(f);
        for (const auto& opt : navidrome::libraryPathStyleOptions())
            m_libraryPath.AddString(trw(opt.label).c_str());
        HWND libPathHint = make(L"STATIC", trw("File names in the navidrome:// Media Library folder. Applies at its next rescan.").c_str(), SS_LEFT|SS_NOPREFIX);

        HWND rescan = make(L"BUTTON", trw("Rescan").c_str(), WS_TABSTOP|BS_PUSHBUTTON, IDC_RESCAN);
        HWND scanSt = make(L"STATIC", L"", SS_LEFT|SS_ENDELLIPSIS, IDC_SCAN_STATUS);

        LOGFONTW lf{};
        ::GetObjectW(f, sizeof(lf), &lf);
        lf.lfWeight = FW_BOLD;
        m_sectionFont = ::CreateFontIndirectW(&lf);
        auto makeSection = [&](const wchar_t* title) {
            HWND t = make(L"STATIC", title, SS_LEFT|SS_NOPREFIX);
            setFont(t, m_sectionFont.m_hFont ? m_sectionFont.m_hFont : f);
            HWND line = make(L"STATIC", L"", SS_ETCHEDHORZ);
            return std::make_pair(t, line);
        };
        const auto connSection    = makeSection(trw("Navidrome Server Connection").c_str());
        const auto librarySection = makeSection(trw("Rescan Navidrome Library").c_str());
        const auto logsSection    = makeSection(trw("Logs and Troubleshooting").c_str());

        HWND verbose = make(L"BUTTON", trw("Verbose logging (for bug reports)").c_str(),
                            WS_TABSTOP|BS_AUTOCHECKBOX, IDC_VERBOSE);
        HWND diag    = make(L"BUTTON", trw("Copy Diagnostics").c_str(), WS_TABSTOP|BS_PUSHBUTTON, IDC_DIAG);
        HWND logDir  = make(L"BUTTON", trw("Open Log Folder").c_str(), WS_TABSTOP|BS_PUSHBUTTON, IDC_LOGDIR);
        HWND updates = make(L"BUTTON", trw("Check for updates...").c_str(), WS_TABSTOP|BS_PUSHBUTTON, IDC_UPDATES);
        HWND diagSt  = make(L"STATIC", L"", SS_LEFT|SS_ENDELLIPSIS, IDC_DIAG_STATUS);

        const int lineH = lineHeight(*this, f);
        const int rowH  = (std::max)(s(22), lineH + s(8));
        const int step  = rowH + s(8);
        const int pad = s(8), gap = s(8);
        int labelW = 0;
        for (HWND l : { lblProf, lblUrl, lblUser, lblPass, lblApiKey, lblFmt, lblRate, lblLang, lblLastFm, lblTrans, lblLibPath })
            labelW = (std::max)(labelW, textWidth(l));
        const int x = pad + labelW + gap;
        const int fieldW = s(300), statusW = s(240);
        auto place = [&](HWND h, int px, int py, int w, int hgt) {
            ::SetWindowPos(h, nullptr, px, py, w, hgt, SWP_NOZORDER);
        };
        auto label = [&](HWND l, int rowY) {
            place(l, pad, rowY + (rowH - lineH) / 2, labelW, lineH);
        };
        auto buttonWithStatus = [&](HWND btn, HWND st, int rowY) {
            int w = fitWidth(btn, s, 24, 100);
            place(btn, x, rowY, w, rowH);
            place(st, x + w + gap, rowY + (rowH - lineH) / 2, statusW, lineH);
        };

        auto section = [&](const std::pair<HWND, HWND>& sec, int rowY) {
            const int tw = textWidth(sec.first) + s(4);
            place(sec.first, pad, rowY + (rowH - lineH) / 2, tw, lineH);
            const int lineX = pad + tw + gap;
            place(sec.second, lineX, rowY + rowH / 2, (std::max)(0, x + fieldW - lineX), s(2));
        };

        int y = s(10);
        section(connSection, y);                              y += step;
        label(lblProf, y);  place(m_profile, x, y, s(200), s(220));
        {
            const int addW = fitWidth(profAdd, s, 24, 70), delW = fitWidth(profDel, s, 24, 70);
            place(profAdd, x + s(200) + gap, y, addW, rowH);
            place(profDel, x + s(200) + gap + addW + gap, y, delW, rowH);
        }                                                     y += step;
        label(lblUrl, y);   place(url,  x, y, fieldW, rowH);  y += step;
        label(lblUser, y);  place(user, x, y, fieldW, rowH);  y += step;
        label(lblPass, y);  place(pass, x, y, fieldW, rowH);  y += step;
        label(lblApiKey, y); place(apikey, x, y, fieldW, rowH); y += rowH + s(4);
        {
            CRect pageRect;
            GetClientRect(&pageRect);
            const int hintW = (std::max)(s(300), pageRect.Width() - x - pad);
            place(apiKeyHint, x, y, hintW, lineH * 2);
        }
        y += lineH * 2 + s(8);
        buttonWithStatus(test, status, y);                    y += step;
        place(hdr, x, y, fitWidth(hdr, s, 24, 100), rowH);    y += step;
        place(scr, x, y, fitWidth(scr, s, 24), rowH);         y += rowH + s(4);
        place(lyrMeta, x, y, fitWidth(lyrMeta, s, 24), rowH); y += rowH + s(4);
        {
            CRect pageRect;
            GetClientRect(&pageRect);
            const int hintW = (std::max)(s(300), pageRect.Width() - x - pad);
            place(lyrHint, x, y, hintW, lineH * 2);
        }
        y += lineH * 2 + s(8);
        label(lblTrans, y); place(m_translation, x, y, fieldW, s(220)); y += step;
        label(lblFmt, y);   place(m_format,  x, y, s(240), s(220));  y += step;
        label(lblRate, y);  place(m_bitrate, x, y, s(240), s(220));  y += step;
        label(lblLang, y);  place(m_language, x, y, s(240), s(220));  y += rowH + s(4);
        place(langHint, x, y, textWidth(langHint) + s(4), lineH);       y += lineH + s(8);
        label(lblLastFm, y); place(lastFm, x, y, fieldW, rowH);       y += rowH + s(4);
        place(lastFmHint, x, y, textWidth(lastFmHint) + s(4), lineH);   y += lineH + s(8);
        label(lblLibPath, y); place(m_libraryPath, x, y, s(240), s(220)); y += rowH + s(4);
        {
            CRect pageRect;
            GetClientRect(&pageRect);
            place(libPathHint, x, y, (std::max)(s(300), pageRect.Width() - x - pad), lineH * 2);
        }
        y += lineH * 2 + s(8);
        y += s(6);
        section(librarySection, y);                           y += step;
        buttonWithStatus(rescan, scanSt, y);                  y += step + s(6);
        section(logsSection, y);                              y += step;
        place(verbose, x, y, fitWidth(verbose, s, 24), rowH); y += step;
        {
            const int diagW = fitWidth(diag, s, 24, 100);
            place(diag, x, y, diagW, rowH);
            const int logW = fitWidth(logDir, s, 24, 100);
            place(logDir, x + diagW + gap, y, logW, rowH);
            const int updW = fitWidth(updates, s, 24, 100);
            place(updates, x + diagW + gap + logW + gap, y, updW, rowH);
            place(diagSt, x + diagW + gap + logW + gap + updW + gap, y + (rowH - lineH) / 2, statusW, lineH);
        }

        m_credit[0] = make(L"STATIC", trw(navidrome::kPrefsAuthorLine).c_str(), SS_LEFT|SS_NOPREFIX);
        m_credit[1] = make(L"STATIC", u8ToWide(navidrome::prefsVersionLine(navidrome::componentVersion())).c_str(), SS_LEFT|SS_NOPREFIX);
        m_credit[2] = make(L"STATIC", pfc::stringcvt::string_wide_from_utf8(navidrome::kSourceCodeUrl), SS_LEFT|SS_NOPREFIX);
        m_minCreditY = y + step + s(4);

        loadSettings();
        loadProfiles();
        m_darkMode.AddDialogWithControls(*this);
        refreshScrollbarTheme();
        return 0;
    }

    void OnHeaders(UINT, int, HWND) { NavidromeHeadersWindow::get().show(); }

    void loadProfiles() {
        const navidrome::ServerProfileState state = navidrome::currentServerProfiles();
        m_profile.ResetContent();
        int active = 0;
        for (std::size_t i = 0; i < state.profiles.size(); ++i) {
            m_profile.AddString(u8ToWide(state.profiles[i].name).c_str());
            if (state.profiles[i].name == state.active) active = static_cast<int>(i);
        }
        m_profile.SetCurSel(active);
        ::EnableWindow(GetDlgItem(IDC_PROFILE_REMOVE), state.profiles.size() > 1);
    }

    void commitPendingChanges() {
        if (m_changed) apply();
    }

    void reloadFields() {
        loadSettings();
        m_changed = false;
        notifyCb();
    }

    void OnProfileSelected(UINT, int, HWND) {
        const int sel = m_profile.GetCurSel();
        if (sel < 0) return;
        const int len = m_profile.GetLBTextLen(sel);
        std::wstring name(static_cast<std::size_t>(len) + 1, L'\0');
        m_profile.GetLBText(sel, &name[0]);
        name.resize(static_cast<std::size_t>(len));
        commitPendingChanges();
        if (navidrome::selectServerProfile(wToU8(name))) {
            reloadFields();
            SetDlgItemText(IDC_STATUS, L"");
        }
        loadProfiles();
    }

    void OnProfileAdd(UINT, int, HWND) {
        std::wstring name;
        if (!navidrome::win::promptText(*this, trw("Add Server").c_str(),
                                        trw("Name of the new server:").c_str(), L"", name) ||
            name.empty())
            return;
        commitPendingChanges();
        navidrome::addNewServerProfile(wToU8(name));
        reloadFields();
        loadProfiles();
        SetDlgItemText(IDC_STATUS, L"");
        ::SetFocus(GetDlgItem(IDC_URL));
    }

    void OnProfileRemove(UINT, int, HWND) {
        const navidrome::ServerProfileState state = navidrome::currentServerProfiles();
        if (state.profiles.size() < 2) return;
        const std::wstring prompt = navidrome::win::trfw("Remove the server \"{0}\" and its saved login?",
                                                         { state.active });
        if (MessageBoxW(prompt.c_str(), trw("Remove server").c_str(),
                        MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES)
            return;
        commitPendingChanges();
        if (navidrome::removeCurrentServerProfile()) reloadFields();
        loadProfiles();
        SetDlgItemText(IDC_STATUS, L"");
    }

    void loadSettings() {
        SetDlgItemText(IDC_URL,  pfc::stringcvt::string_wide_from_utf8(navidrome::cfg_server_url.get().c_str()));
        SetDlgItemText(IDC_USER, pfc::stringcvt::string_wide_from_utf8(navidrome::cfg_username.get().c_str()));
        SetDlgItemText(IDC_PASS, pfc::stringcvt::string_wide_from_utf8(navidrome::cfg_password.get().c_str()));
        SetDlgItemText(IDC_APIKEY, pfc::stringcvt::string_wide_from_utf8(navidrome::cfg_api_key.get().c_str()));
        CheckDlgButton(IDC_SCROBBLE, navidrome::cfg_scrobble.get() ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(IDC_LYRICS_META, navidrome::cfg_lyrics_metadata.get() ? BST_CHECKED : BST_UNCHECKED);
        m_translation.SetCurSel(static_cast<int>(navidrome::lyricsTranslationLayoutFromInt(navidrome::cfg_lyrics_translation_layout.get())));
        m_libraryPath.SetCurSel(static_cast<int>(navidrome::libraryPathStyleFromInt(navidrome::cfg_library_path_style.get())));
        CheckDlgButton(IDC_VERBOSE, navidrome::verboseLoggingEnabled() ? BST_CHECKED : BST_UNCHECKED);

        std::string format = navidrome::cfg_stream_format.get().c_str();
        const auto& formats = navidrome::streamFormatOptions();
        int formatIndex = 0;
        for (std::size_t i = 0; i < formats.size(); ++i)
            if (format == formats[i].value) { formatIndex = static_cast<int>(i); break; }
        m_format.SetCurSel(formatIndex);

        int bitrate = static_cast<int>(navidrome::cfg_max_bitrate.get());
        const auto& bitrates = navidrome::maxBitrateOptions();
        int bitrateIndex = 0;
        for (std::size_t i = 0; i < bitrates.size(); ++i)
            if (bitrates[i] == bitrate) { bitrateIndex = static_cast<int>(i); break; }
        m_bitrate.SetCurSel(bitrateIndex);

        m_language.SetCurSel(navidrome::i18n::languageOptionIndex(navidrome::cfg_ui_language.get().c_str()));
        SetDlgItemText(IDC_LASTFM_KEY, pfc::stringcvt::string_wide_from_utf8(navidrome::cfg_lastfm_api_key.get().c_str()));
        updateCredentialFieldState();
    }

    void updateCredentialFieldState() {
        wchar_t buf[1024] = {};
        GetDlgItemText(IDC_APIKEY, buf, 1024);
        const bool hasKey = !navidrome::lastfm::trimSpaces(
            pfc::stringcvt::string_utf8_from_wide(buf).get_ptr()).empty();
        ::EnableWindow(GetDlgItem(IDC_USER), !hasKey);
        ::EnableWindow(GetDlgItem(IDC_PASS), !hasKey);
    }

    void saveSettings() {
        auto getText = [&](int id) -> std::string {
            wchar_t buf[1024] = {};
            GetDlgItemText(id, buf, 1024);
            return pfc::stringcvt::string_utf8_from_wide(buf).get_ptr();
        };
        navidrome::cfg_server_url.set(getText(IDC_URL).c_str());
        navidrome::cfg_username.set(getText(IDC_USER).c_str());
        navidrome::cfg_password.set(getText(IDC_PASS).c_str());
        navidrome::cfg_api_key.set(navidrome::lastfm::trimSpaces(getText(IDC_APIKEY)).c_str());
        navidrome::cfg_scrobble.set(IsDlgButtonChecked(IDC_SCROBBLE) == BST_CHECKED);
        navidrome::cfg_lyrics_metadata.set(IsDlgButtonChecked(IDC_LYRICS_META) == BST_CHECKED);
        const int ti = m_translation.GetCurSel();
        const auto& layouts = navidrome::lyricsTranslationLayoutOptions();
        if (ti >= 0 && static_cast<std::size_t>(ti) < layouts.size()
            && navidrome::cfg_lyrics_translation_layout.get() != static_cast<int>(layouts[ti].value)) {
            navidrome::cfg_lyrics_translation_layout.set(static_cast<int>(layouts[ti].value));
            NAVIDROME_LOG("Lyrics", "translation layout set to " + std::to_string(ti));
        }
        const int pi = m_libraryPath.GetCurSel();
        const auto& styles = navidrome::libraryPathStyleOptions();
        if (pi >= 0 && static_cast<std::size_t>(pi) < styles.size()
            && navidrome::cfg_library_path_style.get() != static_cast<int>(styles[pi].value)) {
            navidrome::cfg_library_path_style.set(static_cast<int>(styles[pi].value));
            NAVIDROME_LOG("Library", std::string("Media Library paths set to ")
                          + (styles[pi].value == navidrome::LibraryPathStyle::Server ? "server paths" : "tags"));
        }
        navidrome::setVerboseLogging(IsDlgButtonChecked(IDC_VERBOSE) == BST_CHECKED);
        navidrome::cfg_lastfm_api_key.set(navidrome::lastfm::trimSpaces(getText(IDC_LASTFM_KEY)).c_str());

        const auto& formats = navidrome::streamFormatOptions();
        int fi = m_format.GetCurSel();
        if (fi >= 0 && static_cast<std::size_t>(fi) < formats.size())
            navidrome::cfg_stream_format.set(formats[fi].value);

        const auto& bitrates = navidrome::maxBitrateOptions();
        int bi = m_bitrate.GetCurSel();
        if (bi >= 0 && static_cast<std::size_t>(bi) < bitrates.size())
            navidrome::cfg_max_bitrate.set(bitrates[bi]);

        const auto& langs = navidrome::i18n::languageOptions();
        const int li = m_language.GetCurSel();
        if (li >= 0 && static_cast<std::size_t>(li) < langs.size()) {
            if (navidrome::cfg_ui_language.get() != langs[li].value)
                NAVIDROME_NOTE("Env", std::string("UI language set to \"") + langs[li].value + "\" (applies after restart)");
            navidrome::cfg_ui_language.set(langs[li].value);
        }
    }

    void OnChanged(UINT, int, HWND) { m_changed = true; updateCredentialFieldState(); notifyCb(); }
    void notifyCb() { if (m_cb.is_valid()) m_cb->on_state_changed(); }

    void OnTest(UINT, int, HWND) {
        saveSettings();
        SetDlgItemText(IDC_STATUS, trw("Testing…").c_str());
        std::thread([this]() {
          navidrome::dbg::runGuarded("UI", "connection test", [&]{
            std::string err;
            bool ok = navidrome::SubsonicClientWin::get().ping(err);
            PostMessage(WM_TEST_RESULT, ok ? 1 : 0,
                reinterpret_cast<LPARAM>(ok ? nullptr : new std::string(err)));
          });
        }).detach();
    }

    LRESULT OnTestResult(UINT, WPARAM wParam, LPARAM lParam) {
        bool ok = wParam != 0;
        auto* errStr = reinterpret_cast<std::string*>(lParam);
        SetDlgItemText(IDC_STATUS, ok ? trw("Connected!").c_str() :
            pfc::stringcvt::string_wide_from_utf8(errStr ? errStr->c_str() : navidrome::tr("Failed")));
        delete errStr;
        return 0;
    }

    void OnCopyDiagnostics(UINT, int, HWND) {
        ::EnableWindow(GetDlgItem(IDC_DIAG), FALSE);
        SetDlgItemText(IDC_DIAG_STATUS, trw("Collecting…").c_str());
        const HWND page = m_hWnd;
        std::thread([page]() {
          navidrome::dbg::runGuarded("UI", "copy diagnostics", [&]{
            auto* text = new std::string(navidrome::collectDiagnostics());
            if (!::PostMessage(page, WM_DIAG_READY, 0, reinterpret_cast<LPARAM>(text))) delete text;
          });
        }).detach();
    }

    LRESULT OnDiagReady(UINT, WPARAM, LPARAM lParam) {
        std::unique_ptr<std::string> text(reinterpret_cast<std::string*>(lParam));
        ::EnableWindow(GetDlgItem(IDC_DIAG), TRUE);
        const bool ok = text && copyToClipboard(pfc::stringcvt::string_wide_from_utf8(text->c_str()).get_ptr());
        if (!ok) NAVIDROME_WARN("UI", "copy diagnostics: clipboard unavailable");
        SetDlgItemText(IDC_DIAG_STATUS, ok ? trw("Copied to the clipboard").c_str()
                                           : trw("Couldn't open the clipboard").c_str());
        return 0;
    }

    bool copyToClipboard(const std::wstring& w) {
        if (!::OpenClipboard(*this)) return false;
        ::EmptyClipboard();
        const size_t bytes = (w.size() + 1) * sizeof(wchar_t);
        HGLOBAL mem = ::GlobalAlloc(GMEM_MOVEABLE, bytes);
        bool ok = false;
        if (mem) {
            if (void* p = ::GlobalLock(mem)) {
                memcpy(p, w.c_str(), bytes);
                ::GlobalUnlock(mem);
                ok = ::SetClipboardData(CF_UNICODETEXT, mem) != nullptr;
            }
            if (!ok) ::GlobalFree(mem);
        }
        ::CloseClipboard();
        return ok;
    }

    void OnCheckUpdates(UINT, int, HWND) { pui::update::check_now(true); }

    void OnOpenLogFolder(UINT, int, HWND) {
        const std::string path = navidrome::componentLogPath();
        if (path.empty()) { SetDlgItemText(IDC_DIAG_STATUS, trw("No log file yet").c_str()); return; }
        const std::wstring wpath = pfc::stringcvt::string_wide_from_utf8(path.c_str()).get_ptr();
        std::wstring args;
        if (::GetFileAttributesW(wpath.c_str()) != INVALID_FILE_ATTRIBUTES) {
            args = L"/select,\"" + wpath + L"\"";
        } else {
            const size_t slash = wpath.find_last_of(L"\\/");
            args = L"\"" + wpath.substr(0, slash == std::wstring::npos ? 0 : slash) + L"\"";
        }
        ::ShellExecuteW(*this, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
    }

    void OnRescan(UINT, int, HWND) {
        ::EnableWindow(GetDlgItem(IDC_RESCAN), FALSE);
        SetDlgItemText(IDC_SCAN_STATUS, trw("Starting scan…").c_str());

        std::thread([this]() {
          navidrome::dbg::runGuarded("UI", "library rescan poll", [&]{
            std::string err;
            auto status = navidrome::libraryCore().runLibraryScan([this](const navidrome::ScanStatus& st) {
                PostMessage(WM_SCAN_STATUS,
                    reinterpret_cast<WPARAM>(new ScanProgress{true, false, st.count, ""}), 0);
            }, err);
            PostMessage(WM_SCAN_STATUS,
                reinterpret_cast<WPARAM>(new ScanProgress{err.empty(), true, status.count, err}), 0);
          });
        }).detach();
    }

    LRESULT OnScanStatus(UINT, WPARAM wParam, LPARAM) {
        auto* p = reinterpret_cast<ScanProgress*>(wParam);
        const std::string text = !p->ok   ? navidrome::scanFailedText(p->error)
                               : p->done ? navidrome::scanCompleteText(p->count)
                                         : navidrome::scanProgressText(p->count);
        SetDlgItemText(IDC_SCAN_STATUS, u8ToWide(text).c_str());
        if (p->done) ::EnableWindow(GetDlgItem(IDC_RESCAN), TRUE);
        delete p;
        return 0;
    }

    CComboBox m_format, m_bitrate, m_language, m_profile, m_translation, m_libraryPath;
    HWND m_credit[3] = {};
    CFont m_sectionFont;
    int  m_minCreditY = 0;
    int  m_contentH = 0;
    int  m_scrollY = 0;
    fb2k::CCoreDarkModeHooks m_darkMode;
    preferences_page_callback::ptr m_cb;
    bool m_changed = false;
};

class NavidromePrefsPageFactory : public preferences_page_v3 {
public:
    preferences_page_instance::ptr instantiate(HWND parent,
        preferences_page_callback::ptr cb) override {
        auto inst = fb2k::service_new<NavidromePrefsInstance>(cb);
        inst->Create(parent);
        return inst;
    }
    const char* get_name() override { return "Navidrome"; }
    GUID        get_guid() override { return navidrome::guids::prefsPage; }
    GUID        get_parent_guid() override { return preferences_page::guid_tools; }
};
FB2K_SERVICE_FACTORY(NavidromePrefsPageFactory);

class NavidromeLibraryPrefsInstance : public CWindowImpl<NavidromeLibraryPrefsInstance>,
                                      public preferences_page_instance {
public:
    DECLARE_WND_CLASS(L"foo_navidrome_LibPrefsWnd")

    explicit NavidromeLibraryPrefsInstance(preferences_page_callback::ptr cb) : m_cb(cb) {}

    HWND      get_wnd() override { return m_hWnd; }
    t_uint32  get_state() override { return preferences_state::dark_mode_supported; }
    void      apply() override {}
    void      reset() override {}

    BEGIN_MSG_MAP(NavidromeLibraryPrefsInstance)
        MSG_WM_CREATE(OnCreate)
        MSG_WM_SIZE(OnSize)
    END_MSG_MAP()

private:
    LRESULT OnCreate(LPCREATESTRUCT) {
        m_browser.createEmbedded(*this);
        return 0;
    }

    void OnSize(UINT, CSize sz) {
        if (m_browser.IsWindow())
            m_browser.SetWindowPos(nullptr, 0, 0, sz.cx, sz.cy, SWP_NOZORDER);
    }

    BrowserWindow                  m_browser;
    preferences_page_callback::ptr m_cb;
};

class NavidromeLibraryPrefsFactory : public preferences_page_v3 {
public:
    preferences_page_instance::ptr instantiate(HWND parent,
        preferences_page_callback::ptr cb) override {
        auto inst = fb2k::service_new<NavidromeLibraryPrefsInstance>(cb);
        inst->Create(parent);
        return inst;
    }
    const char* get_name() override { return "Navidrome"; }
    GUID        get_guid() override {
        return navidrome::guids::libraryPrefsPage;
    }
    GUID        get_parent_guid() override { return preferences_page::guid_media_library; }
};
FB2K_SERVICE_FACTORY(NavidromeLibraryPrefsFactory);


class NavidromeInitQuit : public initquit {
public:
    void on_init() override {
        if (!navidrome::EsLyricBridge::isEsLyricInstalled()) {
            console::print(navidrome::tr("ESLyric not detected (playback unaffected)"));
            return;
        }
        refreshEsLyricBridge();
    }

    void on_quit() override {}
};
FB2K_SERVICE_FACTORY(NavidromeInitQuit);
