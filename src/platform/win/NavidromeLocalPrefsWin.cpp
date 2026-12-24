#include "stdafx.h"
#include "WinUi.h"
#include "../../core/LocalPaths.h"
#include "../../core/NavidromeDebugLog.h"
#include "../../core/NavidromeGuids.h"
#include "../../core/NavidromeSettings.h"
#include <string>

using navidrome::win::trw;

class NavidromeLocalPrefsInstance : public CWindowImpl<NavidromeLocalPrefsInstance>,
                                   public preferences_page_instance {
public:
    DECLARE_WND_CLASS(L"foo_navidrome_LocalPrefsWnd")

    explicit NavidromeLocalPrefsInstance(preferences_page_callback::ptr cb) : m_cb(cb) {}

    HWND     get_wnd() override { return m_hWnd; }
    t_uint32 get_state() override {
        return preferences_state::dark_mode_supported |
               (m_changed ? preferences_state::changed | preferences_state::resettable : 0);
    }
    void apply() override {
        const std::string mappings = textOf(IDC_LP_MAP);
        navidrome::cfg_local_playback.set(IsDlgButtonChecked(IDC_LP_ENABLE) == BST_CHECKED);
        navidrome::cfg_local_paths.set(mappings.c_str());
        NAVIDROME_LOG("UI", std::string("local playback ") + (navidrome::cfg_local_playback.get() ? "on" : "off")
                      + ", " + std::to_string(navidrome::parsePathMappings(mappings).size()) + " path mapping(s)");
        m_changed = false;
        notifyCb();
    }
    void reset() override {
        CheckDlgButton(IDC_LP_ENABLE, BST_UNCHECKED);
        SetDlgItemText(IDC_LP_MAP, L"");
        m_changed = true;
        notifyCb();
    }
    void clearChanged() { m_changed = false; notifyCb(); }

    BEGIN_MSG_MAP(NavidromeLocalPrefsInstance)
        MSG_WM_ERASEBKGND(OnEraseBkgnd)
        MSG_WM_CREATE(OnCreate)
        MSG_WM_SIZE(OnSize)
        COMMAND_HANDLER_EX(IDC_LP_ENABLE, BN_CLICKED, OnChanged)
        COMMAND_HANDLER_EX(IDC_LP_MAP, EN_CHANGE, OnChanged)
    END_MSG_MAP()

    BOOL OnEraseBkgnd(CDCHandle dc) { navidrome::win::eraseLikeDialog(*this, dc); return TRUE; }

private:
    enum { IDC_LP_ENABLE = 1202, IDC_LP_LABEL = 1203, IDC_LP_MAP = 1204,
           IDC_LP_EXAMPLE = 1205, IDC_LP_HINT = 1206 };

    LRESULT OnCreate(LPCREATESTRUCT) {
        using namespace navidrome::win;
        const HFONT f = uiFont(*this);
        auto make = [&](const wchar_t* cls, const wchar_t* text, DWORD style, int id = 0) {
            HWND h = CreateWindowW(cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, *this,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
            setFont(h, f);
            return h;
        };
        m_intro = make(L"STATIC",
            trw("Play the files on this computer instead of streaming them. Navidrome still provides the "
                "metadata, ratings and play counts.").c_str(), SS_LEFT | SS_NOPREFIX);
        m_enable = make(L"BUTTON", trw("Play from local files when available").c_str(),
                        BS_AUTOCHECKBOX | WS_TABSTOP, IDC_LP_ENABLE);
        m_label = make(L"STATIC", trw("Path mappings (server path=local path, one per line):").c_str(),
                       SS_LEFT | SS_NOPREFIX);
        m_map = make(L"EDIT", L"",
                     WS_BORDER | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL |
                     ES_WANTRETURN | ES_LEFT, IDC_LP_MAP);
        m_example = make(L"STATIC", trw("e.g. /music=D:\\Music").c_str(), SS_LEFT | SS_NOPREFIX);
        m_hint = make(L"STATIC",
            trw("On Navidrome, turn on Report Real Path. For a server that sends paths relative to its "
                "music folder (LMS, gonic), add a line that starts with = followed by that folder on this "
                "computer. A track whose file exists plays from it; everything else streams. Longest server "
                "prefix wins.").c_str(), SS_LEFT | SS_NOPREFIX);
        load();
        m_darkMode.AddDialogWithControls(*this);
        return 0;
    }

    std::string textOf(int id) const {
        HWND control = ::GetDlgItem(m_hWnd, id);
        const int length = control ? ::GetWindowTextLengthW(control) : 0;
        std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
        if (control) ::GetWindowTextW(control, text.data(), length + 1);
        text.resize(static_cast<std::size_t>(length));
        return pfc::stringcvt::string_utf8_from_wide(text.c_str()).get_ptr();
    }

    int wrappedHeight(HWND control, int width) {
        const int length = ::GetWindowTextLengthW(control);
        std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
        ::GetWindowTextW(control, text.data(), length + 1);
        HDC dc = ::GetDC(m_hWnd);
        HGDIOBJ old = ::SelectObject(dc, navidrome::win::uiFont(*this));
        RECT r{ 0, 0, width, 0 };
        ::DrawTextW(dc, text.c_str(), -1, &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
        ::SelectObject(dc, old);
        ::ReleaseDC(m_hWnd, dc);
        return r.bottom - r.top;
    }

    void OnSize(UINT, CSize sz) {
        if (!m_intro || !m_enable || !m_label || !m_map || !m_example || !m_hint) return;
        using namespace navidrome::win;
        const UiScale s(*this);
        const int pad = s(8), gap = s(6);
        const int lineH = lineHeight(*this, uiFont(*this));
        const int rowH = (std::max)(s(22), lineH + s(8));
        const int w = (std::max)(static_cast<int>(sz.cx) - pad * 2, s(240));
        const int hintH = wrappedHeight(m_hint, w);
        int y = pad;
        int h = wrappedHeight(m_intro, w) + s(2);
        ::SetWindowPos(m_intro, nullptr, pad, y, w, h, SWP_NOZORDER);
        y += h + gap;
        ::SetWindowPos(m_enable, nullptr, pad, y, w, rowH, SWP_NOZORDER);
        y += rowH + gap;
        ::SetWindowPos(m_label, nullptr, pad, y, w, lineH, SWP_NOZORDER);
        y += lineH + s(4);
        const int mapH = (std::max)(s(80), static_cast<int>(sz.cy) - y - hintH - lineH - 2 * gap - pad);
        ::SetWindowPos(m_map, nullptr, pad, y, w, mapH, SWP_NOZORDER);
        y += mapH + gap;
        ::SetWindowPos(m_example, nullptr, pad, y, w, lineH, SWP_NOZORDER);
        y += lineH + s(4);
        ::SetWindowPos(m_hint, nullptr, pad, y, w, hintH, SWP_NOZORDER);
    }

    void load() {
        CheckDlgButton(IDC_LP_ENABLE, navidrome::cfg_local_playback.get() ? BST_CHECKED : BST_UNCHECKED);
        SetDlgItemText(IDC_LP_MAP,
            pfc::stringcvt::string_wide_from_utf8(navidrome::cfg_local_paths.get().c_str()));
    }

    void OnChanged(UINT, int, HWND) { m_changed = true; notifyCb(); }
    void notifyCb() { if (m_cb.is_valid()) m_cb->on_state_changed(); }

    HWND m_intro = nullptr, m_enable = nullptr, m_label = nullptr;
    HWND m_map = nullptr, m_example = nullptr, m_hint = nullptr;
    fb2k::CCoreDarkModeHooks m_darkMode;
    preferences_page_callback::ptr m_cb;
    bool m_changed = false;
};

class NavidromeLocalPrefsFactory : public preferences_page_v3 {
public:
    preferences_page_instance::ptr instantiate(HWND parent,
        preferences_page_callback::ptr cb) override {
        auto inst = fb2k::service_new<NavidromeLocalPrefsInstance>(cb);
        inst->Create(parent);
        inst->clearChanged();
        return inst;
    }
    const char* get_name() override { return navidrome::tr("Local Playback"); }
    double      get_sort_priority() override { return 1000; }
    GUID        get_guid() override { return navidrome::guids::localPrefsPage; }
    GUID        get_parent_guid() override { return navidrome::guids::prefsPage; }
};
FB2K_SERVICE_FACTORY(NavidromeLocalPrefsFactory);
