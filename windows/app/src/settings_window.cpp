// settings_window.cpp — Cài đặt, Windows 11 / Fluent look in plain Win32.
//
//   ┌──────────────┬───────────────────────────────────────────┐
//   │ [icon] Viet… │  Page title (28px)                        │
//   │ [Tìm cài đặt]│  Section header                           │
//   │ ▌Gõ phím     │  ┌─────────────────────────────────────┐  │
//   │  Gợi ý & c…  │  │ Title                     Bật (●  ) │  │  one card per group,
//   │  Gõ tắt      │  │─────────────────────────────────────│  │  one row per setting
//   │  Ứng dụng    │  │ Title                      [combo v]│  │
//   │  Chung       │  │─────────────────────────────────────│  │
//   │              │  │ Tuỳ chọn thêm   what is inside     v│  │  expander (collapsed)
//   └──────────────┴──└─────────────────────────────────────┘──┘
//
// What each page shows, and where, is core/settings_pages.h (docs/SETTINGS-CLEANUP-SPEC.md).
// Everything visual is painted here (GDI+ for anti-aliased shapes, GDI for ClearType
// text) on an 8-px grid, in DIPs scaled per monitor (per-monitor v2). Toggles are small
// custom child windows (focusable, Space toggles). Combos, edits, list views and buttons
// stay native, themed dark with the system's DarkMode_* visual styles. Title bar follows
// the theme (DWMWA_USE_IMMERSIVE_DARK_MODE); Win11 adds Mica (title bar) and round
// window/card corners, Win10 gets flat cards. Accent colour = the user's Windows accent.
// Every change applies immediately through settingsChanged() (like macOS).
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <msi.h>
#include <uxtheme.h>

#include <algorithm>
namespace Gdiplus {
using std::max;
using std::min;
}  // namespace Gdiplus
#include <gdiplus.h>

#include <string>
#include <vector>

#include "raise_win.h"
#include "app.h"
#include "conflicts.h"
#include "convert_clipboard.h"
#include "convert_logic.h"
#include "foreground.h"
#include "game_logic.h"
#include "hook_mode.h"
#include "macro_import.h"
#include "icons.h"
#include "input_switch.h"
#include "hotkey.h"
#include "onboarding.h"
#include "res/icon_ids.h"
#include "settings_a11y.h"
#include "settings_look.h"
#include "settings_pages.h"
#include "settings_scroll.h"
#include "settings_store.h"
#include "settings_text.h"
#include "settings_uia.h"
#include "shortcuts.h"
#include "startup.h"
#include "strings.h"
#include "text_action_logic.h"
#include "text_actions.h"
#include "tip_control.h"
#include "uninstall.h"
#include "updater.h"
#include "utf.h"
#include "version.h"

namespace vtx::app {

namespace {

constexpr wchar_t kWndClass[] = L"VietTelexSettings";
constexpr wchar_t kPageClass[] = L"VietTelexSettingsPage";
constexpr wchar_t kToggleClass[] = L"VietTelexToggle";
constexpr wchar_t kTextClass[] = L"VietTelexText";  // painted text, as a screen reader finds it
constexpr int kPageCount = 5;
constexpr DWORD kWndStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;

// ---------------------------------------------------------------- metrics (DIP)
constexpr int kWinW = 920, kWinH = 660;   // client size
constexpr int kNavW = 220;
constexpr int kSearchY = 64, kNavY = 108;  // navigation column: search box, first page button
constexpr int kPad = 28;                  // page side padding
constexpr int kTitleY = 16, kTitleH = 40, kContentY = 64;  // page title, first card
constexpr int kCardPadX = 16, kCardPadY = 14;  // cards of their own (tables, the icon picker)
constexpr int kRowPadY = 7, kRowH = 44;   // a row of a grouped card: 44 with one line, taller with a caption
constexpr int kCardGap = 8, kSectionGap = 16, kSectionH = 28;
constexpr int kControlW = 200, kControlMaxW = 280;  // combos: this wide, more only when a choice needs it
constexpr int kButtonMinW = 96;           // buttons: as wide as their label, at least this
constexpr int kToggleW = 40, kToggleH = 20;
constexpr int kTileW = 96, kTileH = 84;  // icon picker tiles
constexpr int kIndent = 24;               // inset per nesting level (expander content, dependent switch)

// ---------------------------------------------------------------- ids
enum Id : int {
    IdToggleBase = 1000,
    IdComboHotkey = 2001,
    IdComboIcon,
    IdComboLang,
    IdComboAddTones,
    IdComboGameHotkey,
    IdComboIndicator,
    IdComboHookTyping,
    IdComboTrayStyle,
    IdComboEncoding,
    IdComboConvertFrom,   // Chuyển mã (core/convert_logic.h)
    IdComboConvertTo,
    IdComboConvertHotkey,
    IdScList = 3000,
    IdScKey,
    IdScValue,
    IdScAdd,
    IdScRemove,
    IdScImport,
    IdScExport,
    IdAppList = 4000,
    IdAppExe,
    IdAppMode,
    IdAppAdd,
    IdAppRemove,
    IdCheckNow = 5000,
    IdUninstall,
    IdPerAppWin,
    IdConflicts,
    IdDefaultInput,
    IdClearLearned,
    IdTextPrediction,
    IdMixedCard,
    IdStartup,            // Khởi động cùng Windows (core/startup.h)
    IdConvertSwap,        // Chuyển mã: swap the two pickers
    IdConvertRun,         // Chuyển mã: convert the clipboard's text now
    IdProfileRow = 5100,  // + 0..2 (kPickerProfiles), 3 = "Tuỳ chỉnh"
    IdMethod = 5200,      // + 0 Telex, 1 VNI (segmented control)
    IdIconTile = 6000,  // + IconChoice
    IdExpanderBase = 7000,  // + Expander
    IdNav = 8000,      // + page (navigation column, children of the window)
    IdWebLink = 8100,  // + link (Chung, bottom row)
    IdSearch = 8200,   // Tìm cài đặt (child of the window)
    IdResult = 9000,   // + index in g_hits
};

const char* const kHotkeys[] = {"ctrl-shift", "win-space", "alt-z", "off"};
const S kHotkeyLabels[] = {S::HotkeyCtrlShift, S::HotkeyWinSpace, S::HotkeyAltZ, S::HotkeyOff};
const S kIconLabels[kIconChoiceCount] = {S::IconVt, S::IconStar, S::IconFlag, S::IconLogo, S::IconVi};
// First entry = the default (in-place since 1.0.9).
const AppMode kModes[] = {AppMode::InPlace, AppMode::Direct, AppMode::Composition, AppMode::HookFallback, AppMode::Off};
const S kModeLabels[] = {S::ModeInPlace, S::ModeDirect, S::ModeComposition, S::ModeHook, S::ModeOff};
constexpr int kModeCount = 5;

// ---------------------------------------------------------------- theme
using Palette = SettingsColors;  // core/settings_look.h

Palette g_pal;
bool g_dark = false;
bool g_hc = false;  // Windows contrast theme (high contrast) is on: system colours only
bool g_win11 = false;
UINT g_dpi = 96;
HFONT g_fBody = nullptr, g_fCaption = nullptr, g_fTitle = nullptr, g_fSection = nullptr, g_fIcon = nullptr,
      g_fHeader = nullptr, g_fExample = nullptr;
HBRUSH g_brBg = nullptr, g_brCard = nullptr, g_brCtrl = nullptr;
// GDI+ runs only while the window exists (started in showSettings, shut down at
// WM_NCDESTROY): its background thread and heaps are not kept for the app's whole life.
ULONG_PTR g_gdiplusToken = 0;

int px(int dip) { return MulDiv(dip, static_cast<int>(g_dpi), 96); }

COLORREF mix(COLORREF a, COLORREF b, int pctB) {
    auto ch = [&](int s) {
        int x = (a >> s) & 0xFF, y = (b >> s) & 0xFF;
        return static_cast<COLORREF>((x * (100 - pctB) + y * pctB) / 100) << s;
    };
    return ch(0) | ch(8) | ch(16);
}

bool readDark() {
    DWORD v = 1, sz = sizeof v;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &v, &sz) != ERROR_SUCCESS)
        return false;
    return v == 0;
}

COLORREF readAccent() {
    DWORD v = 0, sz = sizeof v;  // ABGR
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", L"AccentColor", RRF_RT_REG_DWORD,
                     nullptr, &v, &sz) == ERROR_SUCCESS)
        return RGB(v & 0xFF, (v >> 8) & 0xFF, (v >> 16) & 0xFF);
    return RGB(0x00, 0x67, 0xC0);  // Windows default blue
}

bool isWin11() {
    using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    OSVERSIONINFOW vi = {};
    vi.dwOSVersionInfoSize = sizeof vi;
    if (auto fn = reinterpret_cast<RtlGetVersionFn>(
            reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"))))
        fn(&vi);
    return vi.dwMajorVersion >= 10 && vi.dwBuildNumber >= 22000;
}

bool readHighContrast() {
    HIGHCONTRASTW hc = {};
    hc.cbSize = sizeof hc;
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON) != 0;
}

void makePalette() {
    g_hc = readHighContrast();
    if (g_hc) {
        // Contrast theme: the user's system colours, nothing of ours (settings_look.h).
        g_dark = false;
        SystemColors sc;
        sc.window = GetSysColor(COLOR_WINDOW);
        sc.windowText = GetSysColor(COLOR_WINDOWTEXT);
        sc.highlight = GetSysColor(COLOR_HIGHLIGHT);
        sc.highlightText = GetSysColor(COLOR_HIGHLIGHTTEXT);
        sc.btnFace = GetSysColor(COLOR_BTNFACE);
        sc.btnText = GetSysColor(COLOR_BTNTEXT);
        sc.grayText = GetSysColor(COLOR_GRAYTEXT);
        sc.hotlight = GetSysColor(COLOR_HOTLIGHT);
        g_pal = highContrastColors(sc);
        return;
    }
    g_dark = readDark();
    COLORREF accent = readAccent();
    if (g_dark) {
        g_pal = {RGB(0x20, 0x20, 0x20), RGB(0x2B, 0x2B, 0x2B), RGB(0x1D, 0x1D, 0x1D), RGB(0xFF, 0xFF, 0xFF),
                 RGB(0xC5, 0xC5, 0xC5), RGB(0x2D, 0x2D, 0x2D), RGB(0x2D, 0x2D, 0x2D),
                 mix(accent, RGB(255, 255, 255), 35),  // Win11 uses the light accent shade on dark
                 RGB(0, 0, 0), RGB(0x32, 0x32, 0x32), RGB(0xC5, 0xC5, 0xC5), RGB(0x3A, 0x3A, 0x3A),
                 RGB(0x48, 0x48, 0x48), RGB(0xFF, 0x99, 0xA4)};
    } else {
        g_pal = {RGB(0xF3, 0xF3, 0xF3), RGB(0xFB, 0xFB, 0xFB), RGB(0xE5, 0xE5, 0xE5), RGB(0x1B, 0x1B, 0x1B),
                 RGB(0x5F, 0x5F, 0x5F), RGB(0xEA, 0xEA, 0xEA), RGB(0xEA, 0xEA, 0xEA), accent,
                 RGB(255, 255, 255), RGB(0xFF, 0xFF, 0xFF), RGB(0x86, 0x86, 0x86), RGB(0xE5, 0xE5, 0xE5),
                 RGB(0xD1, 0xD1, 0xD1), RGB(0xC4, 0x2B, 0x1C)};
    }
    g_pal.dangerText = g_dark ? RGB(0, 0, 0) : RGB(255, 255, 255);
    g_pal.navSelectedText = g_pal.btnText = g_pal.focus = g_pal.text;
    g_pal.btnBg = g_pal.ctrlBg;
    g_pal.link = g_pal.accent;
    g_pal.disabledText = g_pal.subtext;
}

// A hover / pressed shade of `c` — none under a contrast theme (system colours only).
COLORREF shade(COLORREF c, int pct) {
    return g_hc ? c : mix(c, g_dark ? RGB(0, 0, 0) : RGB(255, 255, 255), pct);
}

int CALLBACK fontFound(const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM p) {
    *reinterpret_cast<bool*>(p) = true;
    return 0;
}

bool fontExists(const wchar_t* face) {
    HDC dc = GetDC(nullptr);
    LOGFONTW lf = {};
    lf.lfCharSet = DEFAULT_CHARSET;
    lstrcpynW(lf.lfFaceName, face, LF_FACESIZE);
    bool found = false;
    EnumFontFamiliesExW(dc, &lf, fontFound, reinterpret_cast<LPARAM>(&found), 0);
    ReleaseDC(nullptr, dc);
    return found;
}

const wchar_t* g_iconFace = nullptr;  // Segoe Fluent Icons / Segoe MDL2 Assets, if present

void makeFonts() {
    for (HFONT* f : {&g_fBody, &g_fCaption, &g_fTitle, &g_fSection, &g_fIcon, &g_fHeader, &g_fExample})
        if (*f) DeleteObject(*f), *f = nullptr;
    const wchar_t* face = fontExists(L"Segoe UI Variable Text") ? L"Segoe UI Variable Text" : L"Segoe UI";
    const wchar_t* display = fontExists(L"Segoe UI Variable Display") ? L"Segoe UI Variable Display" : face;
    auto mk = [&](int dip, int weight, const wchar_t* f, BOOL italic = FALSE) {
        return CreateFontW(-px(dip), 0, 0, 0, weight, italic, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                           CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, f);
    };
    g_fBody = mk(14, FW_NORMAL, face);
    g_fCaption = mk(12, FW_NORMAL, face);
    g_fExample = mk(13, FW_NORMAL, face, TRUE);
    g_fSection = mk(14, FW_SEMIBOLD, face);
    g_fHeader = mk(15, FW_SEMIBOLD, face);
    g_fTitle = mk(28, FW_SEMIBOLD, display);
    g_iconFace = fontExists(L"Segoe Fluent Icons") ? L"Segoe Fluent Icons"
                 : fontExists(L"Segoe MDL2 Assets") ? L"Segoe MDL2 Assets"
                                                      : nullptr;
    if (g_iconFace) g_fIcon = mk(16, FW_NORMAL, g_iconFace);
}

void makeBrushes() {
    for (HBRUSH* b : {&g_brBg, &g_brCard, &g_brCtrl})
        if (*b) DeleteObject(*b), *b = nullptr;
    g_brBg = CreateSolidBrush(g_pal.bg);
    g_brCard = CreateSolidBrush(g_pal.card);
    g_brCtrl = CreateSolidBrush(g_pal.ctrlBg);
}

Gdiplus::Color gc(COLORREF c, BYTE a = 255) { return Gdiplus::Color(a, GetRValue(c), GetGValue(c), GetBValue(c)); }

void roundRectPath(Gdiplus::GraphicsPath& p, float x, float y, float w, float h, float r) {
    if (r <= 0.5f) {
        p.AddRectangle(Gdiplus::RectF(x, y, w, h));
        return;
    }
    float d = r * 2;
    p.AddArc(x, y, d, d, 180, 90);
    p.AddArc(x + w - d, y, d, d, 270, 90);
    p.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    p.AddArc(x, y + h - d, d, d, 90, 90);
    p.CloseFigure();
}

void fillRound(Gdiplus::Graphics& g, const RECT& r, float radius, COLORREF fill, COLORREF border, bool withBorder) {
    Gdiplus::GraphicsPath path;
    roundRectPath(path, r.left + 0.5f, r.top + 0.5f, static_cast<float>(r.right - r.left - 1),
                  static_cast<float>(r.bottom - r.top - 1), radius);
    Gdiplus::SolidBrush b(gc(fill));
    g.FillPath(&b, &path);
    if (withBorder) {
        Gdiplus::Pen pen(gc(border), 1.0f);
        g.DrawPath(&pen, &path);
    }
}

void text(HDC dc, const std::wstring& s, RECT r, HFONT f, COLORREF c, UINT flags) {
    HGDIOBJ old = SelectObject(dc, f);
    SetTextColor(dc, c);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, s.c_str(), static_cast<int>(s.size()), &r, flags | DT_NOPREFIX);
    SelectObject(dc, old);
}

int textHeight(const std::wstring& s, int width, HFONT f) {
    HDC dc = GetDC(nullptr);
    HGDIOBJ old = SelectObject(dc, f);
    RECT r = {0, 0, width, 0};
    DrawTextW(dc, s.c_str(), static_cast<int>(s.size()), &r, DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
    SelectObject(dc, old);
    ReleaseDC(nullptr, dc);
    return r.bottom - r.top;
}

int textWidth(const std::wstring& s, HFONT f) {
    HDC dc = GetDC(nullptr);
    HGDIOBJ old = SelectObject(dc, f);
    SIZE sz = {0, 0};
    GetTextExtentPoint32W(dc, s.c_str(), static_cast<int>(s.size()), &sz);
    SelectObject(dc, old);
    ReleaseDC(nullptr, dc);
    return sz.cx;
}

// Undocumented but stable since 1809: uxtheme #133 AllowDarkModeForWindow. The
// DarkMode_* visual styles only take effect on a window that was allowed dark mode first
// (without it Windows 10 draws the light classic look — the 1.0.3/1.0.4 screenshots).
void allowDark(HWND h) {
    using Fn = BOOL(WINAPI*)(HWND, BOOL);
    static Fn fn = [] {
        HMODULE ux = GetModuleHandleW(L"uxtheme.dll");
        if (!ux) ux = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        return ux ? reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(ux, MAKEINTRESOURCEA(133)))) : nullptr;
    }();
    if (fn) fn(h, g_dark ? TRUE : FALSE);
}

void applyControlTheme(HWND h, const wchar_t* darkClass) {
    allowDark(h);
    SetWindowTheme(h, g_dark ? darkClass : L"Explorer", nullptr);
    SendMessageW(h, WM_THEMECHANGED, 0, 0);
}

// ---------------------------------------------------------------- page model
// Expander: a Win11-style collapsible card (core/settings_pages.h Expander); its header is
// one owner-drawn button (Tab-focusable, Space/Enter/click open or close it).
// Radio: one of several choices, the whole row is the button (profiles). Result: a setting
// the search box found, the whole row goes there.
enum class ItemKind { Section, Setting, Block, About, Links, IconPicker, Expander, Radio, Result };
enum class Ctl { None, Toggle, Combo, Button, Segment };

struct Item {
    ItemKind kind = ItemKind::Setting;
    S title = S::AppName;
    S desc = S::Count;         // S::Count = no description
    std::wstring descText;     // Setting: a runtime description (overrides desc when set)
    Ctl ctl = Ctl::None;
    int toggle = -1;           // index into kToggles
    int ctlId = 0;             // combo / button id
    int blockHeight = 0;       // Block: content height (DIP) below the title
    int indent = 0;            // the text's inset inside the card (core/settings_pages.h)
    PageRow row;               // where it comes from
    CardItem card;             // which card it belongs to…
    CardEdge edge;             // …and whether it starts / ends it
    bool tip = false;          // the caption is the row's tooltip, not painted
    S more = S::Count;         // extra tooltip text (S::Count = none)
    int ctlW = 0;              // px, width of the control on the right
    bool dimmed = false;       // Setting: greyed, control disabled (§0.4 cross-page parent; none today)
    bool plain = false;        // Setting: no card, one line of secondary text
    Element el = Element::Count;  // what it is for a screen reader (core/settings_a11y.h)
    HWND text = nullptr, text2 = nullptr;  // painted text exposed as text elements (title, caption)
    // layout results (px, page coordinates before scrolling)
    RECT rc = {0, 0, 0, 0};
    HWND hwnd = nullptr, hwnd2 = nullptr;  // the control(s), if any
};

bool hasDesc(const Item& it) { return !it.descText.empty() || it.desc != S::Count; }
std::wstring descOf(const Item& it) { return it.descText.empty() ? std::wstring(tr(it.desc)) : it.descText; }

// The caption as painted (one kept for the tooltip is not).
bool paintsDesc(const Item& it) { return hasDesc(it) && !it.tip; }
std::wstring tipOf(const Item& it) {
    std::wstring s = it.tip && hasDesc(it) ? descOf(it) : std::wstring();
    if (it.more != S::Count) s += (s.empty() ? L"" : L"\n") + std::wstring(tr(it.more));
    return s;
}

HWND g_wnd = nullptr, g_page = nullptr;
int g_tab = 0, g_hoverNav = -1;
std::vector<Item> g_items;
HWND g_nav[kPageCount] = {};   // navigation column: one owner-drawn button per page
HWND g_titleText = nullptr;    // the page title, as a text element
// Tìm cài đặt: while the box has text the page shows what matches instead of a settings page.
HWND g_search = nullptr;
std::wstring g_query;
std::vector<SearchHit> g_hits;
bool searching() { return !g_query.empty(); }
std::vector<HWND> g_linkButtons;  // web links (Chung)

struct WebLink {
    S label;
    const wchar_t* url;
};
const WebLink kWebLinks[] = {{S::LinkGuide, L"https://viettelex.com/hdsd"},
                             {S::LinkLearn, L"https://viettelex.com/hoc-go-telex"},
                             {S::LinkReport, L"https://github.com/ptrinh/viettelex/issues"},
                             {S::LinkSource, L"https://github.com/ptrinh/viettelex"}};
constexpr int kWebLinkCount = 4;
const wchar_t* webLinkUrl(int i) {
    return i == 0 && g_settings.uiLanguage == "en" ? L"https://viettelex.com/en/guide" : kWebLinks[i].url;
}

// ---- accessibility (core/settings_a11y.h, settings_uia.h): what every control is, for a
// screen reader. Filled when a control is created; its state is read when asked.
struct A11yInfo {
    HWND h;
    Element el;
    std::wstring title, label, help;
    int position, setSize;
};
std::vector<A11yInfo> g_a11yPage, g_a11yNav;
bool g_a11yClient = false;  // an assistive-technology client has asked about the window
HWND g_lastFocus = nullptr;  // the control that had the keyboard when the window was left

void describeCtl(HWND h, Element el, const std::wstring& title, const std::wstring& label = L"",
                 const std::wstring& help = L"", int position = 0, int setSize = 0) {
    if (!h || el == Element::Count) return;
    (GetParent(h) == g_wnd ? g_a11yNav : g_a11yPage).push_back({h, el, title, label, help, position, setSize});
    // Native controls keep Windows' own provider; they only lack a name (settings_uia.h).
    if (g_a11yClient && traitsOf(el).native) uiaAnnotate(h, a11yName(title, label), help);
}

// The first question from a screen reader: name the native controls now (not before — it
// loads oleacc.dll, which nobody needs otherwise).
void noteA11yClient(LPARAM objid) {
    if (g_a11yClient) return;
    if (static_cast<long>(objid) != -25 /* UiaRootObjectId */ && static_cast<long>(objid) != OBJID_CLIENT) return;
    g_a11yClient = true;
    for (const A11yInfo& i : g_a11yPage)
        if (traitsOf(i.el).native) uiaAnnotate(i.h, a11yName(i.title, i.label), i.help);
    for (const A11yInfo& i : g_a11yNav)  // the search box
        if (traitsOf(i.el).native) uiaAnnotate(i.h, a11yName(i.title, i.label), i.help);
}
int g_scroll = 0, g_contentH = 0;
bool g_syncing = false;
HICON g_appIcon = nullptr, g_bigIcon = nullptr;

// Block children (lists page)
HWND g_list = nullptr, g_edit1 = nullptr, g_edit2 = nullptr, g_combo = nullptr;
std::vector<HWND> g_blockButtons;

std::wstring u16w(const std::u16string& s) { return widen(utf16ToUtf8(s)); }
std::u16string wu16(const std::wstring& s) { return utf8ToUtf16(narrow(s)); }

std::wstring windowText(HWND h) {
    int n = GetWindowTextLengthW(h);
    std::wstring s(static_cast<size_t>(n) + 1, L'\0');
    GetWindowTextW(h, &s[0], n + 1);
    s.resize(static_cast<size_t>(n));
    return s;
}

std::wstring trim(const std::wstring& s) {
    size_t a = s.find_first_not_of(L" \t\r\n"), b = s.find_last_not_of(L" \t\r\n");
    return a == std::wstring::npos ? L"" : s.substr(a, b - a + 1);
}

Item section(S t) {
    Item i;
    i.kind = ItemKind::Section;
    i.title = t;
    return i;
}
Item toggleItem(int idx) {
    Item i;
    i.title = kToggles[idx].title;
    i.desc = kToggles[idx].desc;
    i.ctl = Ctl::Toggle;
    i.toggle = idx;
    return i;
}
Item comboItem(S t, S d, int id) {
    Item i;
    i.title = t;
    i.desc = d;
    i.ctl = Ctl::Combo;
    i.ctlId = id;
    return i;
}
Item buttonItem(S t, S d, int id) {
    Item i = comboItem(t, d, id);
    i.ctl = Ctl::Button;
    return i;
}
Item blockItem(S t, S d, int h) {
    Item i;
    i.kind = ItemKind::Block;
    i.title = t;
    i.desc = d;
    i.blockHeight = h;
    return i;
}

// Windows' "different input method for each app window" (input_switch.h).
PerAppInput readPerAppInput() {
    BOOL v = FALSE;
    const bool ok = SystemParametersInfoW(SPI_GETTHREADLOCALINPUTSETTINGS, 0, &v, 0) != FALSE;
    return perAppInputFromSpi(ok, v ? 1 : 0);
}

S hotkeyNoteString(HotkeyNote n) {
    switch (n) {
        case HotkeyNote::TipRemembers: return S::SwitchHotkeyDesc;
        case HotkeyNote::WindowsPerApp: return S::HotkeyNoteWinPerApp;
        case HotkeyNote::WindowsGlobal: return S::HotkeyNoteWinGlobal;
        default: return S::HotkeyNoteWinUnknown;
    }
}

void openTypingSettings() {
    shellOpenForUser(nullptr, kTypingSettingsUri);
}

// Windows' own per-user preference (documented, Windows 8+), written as its checkbox does.
// What Windows did not take, or could not be read, is changed on Windows' page.
void onPerAppSwitch() {
    const PerAppAction act = perAppAction(readPerAppInput());
    if (act != PerAppAction::OpenSettings) {
        const bool on = act == PerAppAction::Enable;
        SystemParametersInfoW(SPI_SETTHREADLOCALINPUTSETTINGS, 0, reinterpret_cast<PVOID>(static_cast<INT_PTR>(on)),
                              SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
        if (perAppNeedsSettingsPage(on, readPerAppInput())) openTypingSettings();
    } else {
        openTypingSettings();
    }
    PostMessageW(g_wnd, WM_APP + 2, 0, 0);  // re-read and redraw
}

// "Make VietTelex the default input method" (input_switch.h defaultInputAdvice): only on
// the user's click. If Windows did not take it, show its Typing page (Advanced keyboard
// settings -> Override for default input method).
void onDefaultInputButton() {
    if (!setDefaultKeyboardForUser() ||
        defaultInputAdvice(parseSwitchHotkey(g_settings.switchHotkey), defaultInputLangId(), inputMethodOverride()) !=
            DefaultInputAdvice::None)
        openTypingSettings();
    PostMessageW(g_wnd, WM_APP + 1, 0, 0);  // re-read and redraw (the card disappears)
}

std::vector<FoundConflict> g_conflicts;  // detected when the Kiểu gõ page is built

// One-time card for users upgraded from a version without onboarding (ONBOARDING-SPEC §5,
// onboarding.h decideOnboarding Upgrade): HKCU mixedCardPending, cleared by its button.
bool mixedCardPending() { return readFlag(L"mixedCardPending"); }

void sync();
void changed();

// "Bạn thường gõ thế nào?" (ONBOARDING-SPEC §4, onboarding.h matchProfile): three profile
// rows, one of them chosen, like iOS/Android. None matches the settings EXACTLY -> a fourth
// row, "Tuỳ chỉnh", is there and is the chosen one (it cannot be picked).
constexpr TypingProfile kPickerProfiles[] = {TypingProfile::Vi, TypingProfile::Mixed, TypingProfile::En};
const S kPickerTitles[] = {S::ProfileVi, S::ProfileMixed, S::ProfileEn};
const S kPickerExamples[] = {S::ProfileViEx, S::ProfileMixedEx, S::ProfileEnEx};

// 0..2 = index in kPickerProfiles, -1 = "Tuỳ chỉnh".
int currentPickerRow() {
    TypingProfile m = TypingProfile::Vi;
    if (!matchProfile(g_settings, narrow(readString(L"onboardingProfile")), m)) return -1;
    for (int i = 0; i < 3; ++i)
        if (kPickerProfiles[i] == m) return i;
    return -1;
}
int g_shownPickerRow = -2;  // what the built page shows (-2 = no picker on the page)

// Rebuild the page (same scroll) when the checked row is stale.
void refreshPickerIfStale() {
    if (g_wnd && g_shownPickerRow != -2 && currentPickerRow() != g_shownPickerRow)
        PostMessageW(g_wnd, WM_APP + 2, 0, 0);
}

S toggleTitle(bool Settings::*f) {
    const int i = toggleIndex(f);
    return i < 0 ? S::AppName : kToggles[i].title;
}

void applyPickedProfile(TypingProfile p) {
    applyProfile(g_settings, p);
    writeString(L"onboardingProfile", widen(profileName(p)));
    changed();
    sync();
    refreshPickerIfStale();
}

void onPickProfile(int row) {
    if (row < 0 || row >= 3 || row == currentPickerRow()) return;
    const TypingProfile p = kPickerProfiles[row];
    if (profileNeedsConfirmation(g_settings, p, narrow(readString(L"onboardingProfile")))) {
        Settings target = g_settings;
        applyProfile(target, p);
        std::wstring title = tr(S::ProfileConfirmTitle);
        const size_t at = title.find(L"%s");
        if (at != std::wstring::npos) title.replace(at, 2, tr(kPickerTitles[row]));
        std::wstring body = std::wstring(tr(S::ProfileConfirmBody));
        for (bool Settings::*f : profileChanges(g_settings, p))
            body += std::wstring(L"\n• ") + tr(toggleTitle(f)) + L": " + tr(target.*f ? S::On : S::Off);
        if (MessageBoxW(g_wnd, body.c_str(), title.c_str(), MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
            return;
    }
    applyPickedProfile(p);
}

// "Gợi ý chữ khi gõ" card: the Windows value it shows (read when the Chính tả page is
// built, and again on WM_ACTIVATE — one RegGetValue, never on the key path).
bool g_shownTextPrediction = false;
// Windows' own values the built page shows, read again when the window comes back.
PerAppInput g_shownPerApp = PerAppInput::Unknown;
StartupState g_shownStartup = StartupState::Off;
bool g_revealAdmin = false;  // PageContext::revealAdmin, until the window closes

// ---- the update line of the About card
UpdateNote g_updateNote = UpdateNote::None;
std::wstring g_updateVersion;

std::wstring updateLine() {
    switch (updateFlow().phase()) {
        case UpdateFlow::Phase::Checking: return tr(S::UpdateStateChecking);
        case UpdateFlow::Phase::Downloading:
        case UpdateFlow::Phase::Installing: return tr(S::UpdateStateBusy);
        default: break;
    }
    switch (g_updateNote) {
        case UpdateNote::Current: return tr(S::UpdateStateCurrent);
        case UpdateNote::Failed: return tr(S::UpdateStateFailed);
        case UpdateNote::New: {
            std::wstring s = tr(S::UpdateStateNew);
            const size_t at = s.find(L"%s");
            if (at != std::wstring::npos) s.replace(at, 2, g_updateVersion);
            return s;
        }
        default: return tr(S::AboutShort);
    }
}
std::wstring appLine() { return L"VietTelex " + widen(versionForDisplay(VTX_VER_STRING)); }
// "© <this year> Phil Trinh", under the links at the end of Chung (the year is read when the
// page is drawn, as on macOS).
std::wstring copyrightNow() {
    SYSTEMTIME now;
    GetLocalTime(&now);
    return copyrightLine(now.wYear);
}
constexpr int kLinkRowH = 24, kCopyrightH = 24;  // DIP: the link row, the line below it
std::wstring aboutSpoken() {
    return appLine() + L". " + updateLine() + L" " + tr(S::AboutText) + L" " + copyrightNow();
}

// Expander (Win11-style, one level): open state per Expander, remembered
// while the app runs; collapsed by default.
bool g_expanded[static_cast<int>(Expander::Count)] = {};

// Chuyển mã: how the last conversion from this window ended — the caption of the "Chuyển"
// row until the direction changes or the window closes ("" = the row's own caption).
std::wstring g_convertResult;
ConvertChoice convertChoiceNow() { return convertChoice(g_settings.convertFrom, g_settings.convertTo); }

PageContext pageContext() {
    PageContext ctx;
    for (int i = 0; i < static_cast<int>(Expander::Count); ++i) ctx.expanded[i] = g_expanded[i];
    ctx.portable = portableMode();
    ctx.startsWithWindows = startsWithWindows(g_shownStartup);
    ctx.revealAdmin = g_revealAdmin;
    return ctx;
}

const S kPageTitles[kPageCount] = {S::TabTyping, S::TabSpelling, S::TabShortcuts, S::TabApps, S::TabAbout};
std::wstring pageHeading() { return tr(searching() ? S::SearchTitle : kPageTitles[g_tab]); }

// What the search box found: one row each, "Chung › Khởi động" at its right end.
std::vector<Item> resultItems() {
    std::vector<Item> v;
    g_shownPickerRow = -2;
    g_hits = searchSettings(g_query, pageContext());
    for (size_t i = 0; i < g_hits.size(); ++i) {
        const SearchHit& h = g_hits[i];
        Item it = buttonItem(h.title, S::Count, IdResult + static_cast<int>(i));
        it.kind = ItemKind::Result;
        it.descText = tr(kPageTitles[static_cast<int>(h.page)]);
        if (h.section != S::Count && h.section != h.title) it.descText += std::wstring(L" › ") + tr(h.section);
        it.el = Element::SearchResult;
        it.card = {RowCard::Grouped, false};
        it.edge = {i == 0, i + 1 == g_hits.size()};
        v.push_back(it);
    }
    if (v.empty()) {
        Item none;
        none.title = S::SearchNone;
        none.plain = true;
        none.el = Element::Caption;
        v.push_back(none);
    }
    return v;
}

// The page plan (core/settings_pages.h) -> cards.
std::vector<Item> pageItems(int tab) {
    if (searching()) return resultItems();
    std::vector<Item> v;
    g_shownPickerRow = -2;
    g_shownStartup = startupNow();  // two registry reads
    PageContext ctx = pageContext();
    PerAppInput win = PerAppInput::Unknown;
    if (tab == static_cast<int>(SettingsPage::Typing)) {
        // Another Vietnamese IME running / Microsoft Vietnamese keyboards in the list: a
        // warning card on top, with actions (never automatic).
        g_conflicts = detectConflicts();
        win = g_shownPerApp = readPerAppInput();
        ctx.conflicts = !g_conflicts.empty();
        ctx.mixedCardPending = mixedCardPending();
        // Ctrl+Shift / Alt+Z live in VietTelex: a window that starts on another keyboard
        // (Windows' default) needs Win+Space first. Offer the fix.
        ctx.offerDefaultInput = defaultInputAdvice(parseSwitchHotkey(g_settings.switchHotkey), defaultInputLangId(),
                                                   inputMethodOverride()) ==
                                DefaultInputAdvice::MakeVietTelexDefault;
    }
    for (const PageRow& r : settingsPageRows(static_cast<SettingsPage>(tab), g_settings, ctx)) {
        const size_t first = v.size();
        switch (r.kind) {
            case RowKind::Section: v.push_back(section(rowText(r).title)); break;
            case RowKind::Expander: {
                Item e;
                e.kind = ItemKind::Expander;
                e.title = expanderTitle(static_cast<Expander>(r.id));
                e.desc = expanderSummary(static_cast<Expander>(r.id), g_settings.showTrayIcon);
                e.ctlId = IdExpanderBase + r.id;
                v.push_back(e);
                break;
            }
            case RowKind::Toggle: {
                const int idx = toggleIndex(r.field);
                if (idx < 0) break;
                // A switch its parent makes useless is not in the plan at all (§0.4, §6).
                Item t = toggleItem(idx);
                // Portable: no reading back, so a word is fixed by ⌫ into it (hook_reopen.h).
                if (ctx.portable && r.field == &Settings::reEditWord) t.desc = S::ReEditWordPortableDesc;
                // #225: on, yet THIS instance runs normally — say so under the switch (the
                // caption is also its accessible help text). The token is read only when on.
                if (r.field == &Settings::adminAtStartup) t.more = S::AdminAtStartupTip;
                if (r.field == &Settings::adminAtStartup && g_settings.adminAtStartup && !processElevated()) {
                    const RaiseGap gap = raiseGap(true, false, appInOtherSession());
                    t.descText = std::wstring(tr(S::AdminOnNotRaised)) + L" " +
                                 tr(gap == RaiseGap::OtherSession ? S::RaiseOtherSession : S::AdminOnNotRaisedFix);
                }
                v.push_back(t);
                break;
            }
            case RowKind::Control:
                switch (static_cast<PageControl>(r.id)) {
                    case PageControl::ConflictCard: {
                        Item c = buttonItem(S::ConflictTitle, S::ConflictDesc, IdConflicts);
                        c.descText = conflictDescription(g_conflicts) + L" (" + conflictNames(g_conflicts) + L")";
                        v.push_back(c);
                        break;
                    }
                    case PageControl::MixedCard:
                        v.push_back(buttonItem(S::MixedCardTitle, S::MixedCardDesc, IdMixedCard));
                        break;
                    case PageControl::InputMethod: {
                        // The line describes the method in use.
                        Item m = comboItem(S::InputMethod,
                                           g_settings.vniMode ? S::InputMethodVniDesc : S::InputMethodTelexDesc, IdMethod);
                        m.ctl = Ctl::Segment;
                        v.push_back(m);
                        break;
                    }
                    case PageControl::ProfileRows: {
                        g_shownPickerRow = currentPickerRow();
                        auto radio = [&](S title, S example, int i) {
                            Item p = buttonItem(title, example, IdProfileRow + i);
                            p.kind = ItemKind::Radio;
                            v.push_back(p);
                        };
                        for (int i = 0; i < 3; ++i) radio(kPickerTitles[i], kPickerExamples[i], i);
                        if (g_shownPickerRow == -1) radio(S::ProfileCustom, S::ProfileCustomDesc, 3);
                        break;
                    }
                    case PageControl::SwitchHotkey: {
                        const HotkeyNote note = hotkeyNote(parseSwitchHotkey(g_settings.switchHotkey), win);
                        Item h = comboItem(S::SwitchHotkey, hotkeyNoteString(note), IdComboHotkey);
                        h.tip = note == HotkeyNote::TipRemembers;  // the others say what to watch for
                        v.push_back(h);
                        break;
                    }
                    case PageControl::PerAppWin: {
                        Item p = buttonItem(S::PerAppWin,
                                            win == PerAppInput::On    ? S::PerAppWinOn
                                            : win == PerAppInput::Off ? S::PerAppWinOff
                                                                      : S::PerAppWinUnknown,
                                            IdPerAppWin);
                        p.ctl = Ctl::Toggle;
                        v.push_back(p);
                        break;
                    }
                    case PageControl::DefaultInput:
                        v.push_back(buttonItem(S::DefaultInputTitle, S::DefaultInputDesc, IdDefaultInput));
                        break;
                    case PageControl::SwitchIndicator:
                        v.push_back(comboItem(S::SwitchIndicator, S::SwitchIndicatorDesc, IdComboIndicator));
                        break;
                    case PageControl::HookTyping:
                        v.push_back(comboItem(S::HookTyping, S::HookTypingDesc, IdComboHookTyping));
                        break;
                    case PageControl::TextPredictionLink: {
                        // Word prediction is Windows' setting, not VietTelex's: one link
                        // row (state + where to change it), no switch.
                        g_shownTextPrediction = readSystemTextPrediction();
                        Item c = buttonItem(S::TextPrediction, S::Count, IdTextPrediction);
                        c.descText = textPredictionDesc(g_shownTextPrediction);
                        v.push_back(c);
                        break;
                    }
                    case PageControl::ClearLearned:
                        v.push_back(buttonItem(S::ClearLearned, S::ClearLearnedDesc, IdClearLearned));
                        break;
                    case PageControl::AddTonesHotkey:
                        v.push_back(comboItem(S::AddTonesHotkey, S::AddTonesHotkeyDesc, IdComboAddTones));
                        break;
                    case PageControl::ShortcutTable: v.push_back(blockItem(S::SecShortcuts, S::ShortcutsDesc, 360)); break;
                    case PageControl::AppTable: v.push_back(blockItem(S::SecApps, S::AppsDesc, 360)); break;
                    case PageControl::GameHotkey:
                        v.push_back(comboItem(S::GameModeHotkey, S::GameModeHotkeyDesc, IdComboGameHotkey));
                        break;
                    case PageControl::About: {
                        Item hero = buttonItem(S::CheckNow, S::Count, IdCheckNow);
                        hero.kind = ItemKind::About;
                        hero.more = S::AboutText;
                        v.push_back(hero);
                        break;
                    }
                    case PageControl::StartWithWindows: {
                        // On: nothing to say. Off: what is missing, in one sentence.
                        Item w = buttonItem(S::MenuAutostart, ctx.portable ? S::StartupPortableDesc : S::StartupDesc,
                                            IdStartup);
                        w.ctl = Ctl::Toggle;
                        w.tip = startsWithWindows(g_shownStartup);
                        if (g_shownStartup == StartupState::OffInWindows) w.desc = S::StartupOffInWindows;
                        v.push_back(w);
                        break;
                    }
                    case PageControl::UiLanguage:
                        v.push_back(comboItem(S::UiLanguage, S::UiLanguageDesc, IdComboLang));
                        break;
                    case PageControl::IconPicker: {
                        Item picker;
                        picker.kind = ItemKind::IconPicker;
                        picker.title = S::MenuIcon;
                        picker.desc = S::MenuIconDesc;
                        v.push_back(picker);
                        break;
                    }
                    case PageControl::TrayStyle:
                        v.push_back(comboItem(S::TrayStyle, S::TrayStyleDesc, IdComboTrayStyle));
                        break;
                    case PageControl::Encoding:
                        // The line describes the encoding in use.
                        v.push_back(comboItem(S::Encoding, encodingCaption(g_settings.outputTcvn3), IdComboEncoding));
                        break;
                    case PageControl::ConvertFrom:
                        // "Tự nhận" chosen: the line says what it does.
                        v.push_back(comboItem(S::ConvertFrom, convertSourceCaption(convertChoiceNow()), IdComboConvertFrom));
                        break;
                    case PageControl::ConvertTo:
                        // The line says what this direction does to the text (TCVN3 capitals).
                        v.push_back(comboItem(S::ConvertTo, convertCaption(convertChoiceNow()), IdComboConvertTo));
                        break;
                    case PageControl::ConvertSwap:
                        v.push_back(buttonItem(S::ConvertSwap, S::Count, IdConvertSwap));
                        break;
                    case PageControl::ConvertRun: {
                        // After a conversion its caption is how that one ended.
                        Item run = buttonItem(S::ConvertRun, S::ConvertRunDesc, IdConvertRun);
                        run.descText = g_convertResult;
                        v.push_back(run);
                        break;
                    }
                    case PageControl::ConvertHotkey:
                        v.push_back(comboItem(S::ConvertHotkey, S::ConvertHotkeyDesc, IdComboConvertHotkey));
                        break;
                    case PageControl::Uninstall:
                        v.push_back(buttonItem(S::Uninstall, S::UninstallDesc, IdUninstall));
                        break;
                    case PageControl::MixedVniNote:
                        // VNI: the "Bạn thường gõ thế nào?" header keeps its place; its caption becomes
                        // the one line that stands in for the hidden group (no card, no control).
                        if (!v.empty() && v.back().kind == ItemKind::Section) v.back().desc = S::MixedVniNote;
                        break;
                    case PageControl::PortableHintsNote: {
                        // Portable: one plain line where the "Gợi ý cạnh con trỏ" group would be.
                        Item note;
                        note.title = S::PortableHintsNote;
                        note.plain = true;
                        v.push_back(note);
                        break;
                    }
                    case PageControl::Links: {
                        Item links;
                        links.kind = ItemKind::Links;
                        v.push_back(links);
                        break;
                    }
                }
                break;
        }
        for (size_t i = first; i < v.size(); ++i) {
            Item& it = v[i];
            it.indent = r.indent;
            it.el = elementOf(r);
            it.row = r;
            it.card = {cardOf(r), r.newCard && i == first};
            if (captionInTooltip(r)) it.tip = true;
        }
    }
    std::vector<CardItem> cards;
    for (const Item& it : v) cards.push_back(it.card);
    const std::vector<CardEdge> edges = cardEdges(cards);
    for (size_t i = 0; i < v.size(); ++i) v[i].edge = edges[i];
    return v;
}

// Segoe Fluent Icons / MDL2 glyphs: Keyboard, Lightbulb, List, AllApps, Settings.
const wchar_t kNavGlyphs[kPageCount] = {0xE765, 0xEA80, 0xE8FD, 0xE71D, 0xE713};

// ---------------------------------------------------------------- toggle control
struct ToggleState {
    bool on = false;
    bool hover = false;
};

A11yNode a11yNodeOf(HWND h);

// WM_GETOBJECT / kMsgA11yNode for a control that has an A11yInfo: true = answered.
bool a11yMessage(HWND h, UINT msg, WPARAM wp, LPARAM lp, LRESULT* out) {
    if (msg == WM_GETOBJECT) {
        noteA11yClient(lp);
        return uiaGetObject(h, wp, lp, out);
    }
    if (msg == kMsgA11yNode && lp) {
        *reinterpret_cast<A11yNode*>(lp) = a11yNodeOf(h);
        *out = 1;
        return true;
    }
    return false;
}

// The focus ring is drawn once the keyboard is used in the window (Windows' rule: a mouse
// click does not show it), and always when the user asked Windows to show keyboard cues.
bool focusCueShown(HWND h) { return !(SendMessageW(h, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS); }

LRESULT CALLBACK toggleProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<ToggleState*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    LRESULT a11y = 0;
    if (a11yMessage(h, msg, wp, lp, &a11y)) return a11y;
    switch (msg) {
        case WM_NCCREATE:
            SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(new ToggleState()));
            break;
        case WM_NCDESTROY:
            uiaForget(h);
            delete st;
            SetWindowLongPtrW(h, GWLP_USERDATA, 0);
            break;
        case BM_GETCHECK: return st && st->on ? BST_CHECKED : BST_UNCHECKED;
        case BM_SETCHECK:
            if (st) st->on = wp == BST_CHECKED;
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_GETDLGCODE: return DLGC_BUTTON;
        case WM_MOUSEMOVE:
            if (st && !st->hover) {
                st->hover = true;
                TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, h, 0};
                TrackMouseEvent(&t);
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        case WM_MOUSELEAVE:
            if (st) st->hover = false;
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_LBUTTONDOWN: SetFocus(h); return 0;
        case WM_LBUTTONUP:
        case WM_KEYUP:
        case kMsgA11yPress:  // Enter, or a screen reader's "toggle"
            if (msg == WM_KEYUP && wp != VK_SPACE) break;
            if (st && IsWindowEnabled(h)) {
                st->on = !st->on;
                InvalidateRect(h, nullptr, FALSE);
                SendMessageW(GetParent(h), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(h), BN_CLICKED),
                             reinterpret_cast<LPARAM>(h));
                if (IsWindow(h)) uiaNotifyToggle(h, SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED);
            }
            return 0;
        case WM_UPDATEUISTATE: InvalidateRect(h, nullptr, FALSE); break;  // focus cue shown / hidden
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
        case WM_ENABLE: InvalidateRect(h, nullptr, FALSE); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            RECT rc;
            GetClientRect(h, &rc);
            const int w = rc.right, hh = rc.bottom;
            HDC mem = CreateCompatibleDC(dc);
            HBITMAP bmp = CreateCompatibleBitmap(dc, w, hh);
            HGDIOBJ oldBmp = SelectObject(mem, bmp);
            FillRect(mem, &rc, g_brCard);
            {
                Gdiplus::Graphics g(mem);
                g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                const bool enabled = IsWindowEnabled(h) != FALSE;
                const bool on = st && st->on, hover = enabled && st && st->hover;
                const float tw = static_cast<float>(px(kToggleW)), th = static_cast<float>(px(kToggleH));
                const float x = (w - tw) / 2.0f, y = (hh - th) / 2.0f;
                Gdiplus::GraphicsPath track;
                roundRectPath(track, x, y, tw, th, th / 2);
                // Under a contrast theme a disabled switch is COLOR_GRAYTEXT, like its label.
                const COLORREF off = g_hc ? g_pal.disabledText : g_pal.ctrlBorder;
                if (!enabled) {  // disabled switch
                    Gdiplus::SolidBrush b(gc(on ? off : g_pal.card));
                    g.FillPath(&b, &track);
                    Gdiplus::Pen pen(gc(off), 1.0f);
                    g.DrawPath(&pen, &track);
                } else if (on) {
                    Gdiplus::SolidBrush b(gc(hover ? shade(g_pal.accent, 10) : g_pal.accent));
                    g.FillPath(&b, &track);
                } else {
                    Gdiplus::SolidBrush b(gc(hover ? g_pal.navHover : g_pal.card));
                    g.FillPath(&b, &track);
                    Gdiplus::Pen pen(gc(g_pal.toggleOffBorder), 1.0f);
                    g.DrawPath(&pen, &track);
                }
                const float knob = th - px(hover ? 6 : 8);  // 12px knob, 14px on hover (Win11)
                const float kx = on ? x + tw - th / 2 - knob / 2 : x + th / 2 - knob / 2;
                Gdiplus::SolidBrush kb(gc(!enabled ? (on ? g_pal.card : off)
                                          : on       ? g_pal.accentText
                                                     : g_pal.subtext));
                g.FillEllipse(&kb, kx, y + (th - knob) / 2, knob, knob);
                if (GetFocus() == h && focusCueShown(h)) {
                    Gdiplus::GraphicsPath ring;
                    roundRectPath(ring, x - 3, y - 3, tw + 6, th + 6, (th + 6) / 2);
                    Gdiplus::Pen pen(gc(g_pal.focus), 2.0f);
                    g.DrawPath(&pen, &ring);
                }
            }
            BitBlt(dc, 0, 0, w, hh, mem, 0, 0, SRCCOPY);
            SelectObject(mem, oldBmp);
            DeleteObject(bmp);
            DeleteDC(mem);
            EndPaint(h, &ps);
            return 0;
        }
        default: break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

// ---------------------------------------------------------------- painted text, for a screen reader
// The page paints its own text (titles, captions, notes): a screen reader cannot see paint.
// Each such text gets a child window of this class at the same place — with an EMPTY
// window region, so it never paints, never takes the mouse and clips nothing of the page —
// whose only job is to answer UI Automation (text / heading, name = the text).
LRESULT CALLBACK textProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    LRESULT a11y = 0;
    if (a11yMessage(h, msg, wp, lp, &a11y)) return a11y;
    switch (msg) {
        case WM_NCHITTEST: return HTTRANSPARENT;
        case WM_GETDLGCODE: return DLGC_STATIC;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: ValidateRect(h, nullptr); return 0;
        case WM_NCDESTROY: uiaForget(h); break;
        default: break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

HWND makeText(Element el, const std::wstring& s) {
    if (s.empty()) return nullptr;
    HWND h = CreateWindowExW(0, kTextClass, s.c_str(), WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, g_page, nullptr, g_inst,
                             nullptr);
    if (!h) return nullptr;
    SetWindowRgn(h, CreateRectRgn(0, 0, 0, 0), FALSE);
    describeCtl(h, el, s);
    return h;
}

// ---------------------------------------------------------------- building a page
// Every drop-down of the pages (settings_scroll.h comboWheelTarget): the wheel never changes a
// closed one.
LRESULT CALLBACK comboSubclass(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_MOUSEWHEEL &&
        comboWheelTarget(SendMessageW(h, CB_GETDROPPEDSTATE, 0, 0) != 0) == WheelTarget::Page)
        return SendMessageW(GetParent(h), WM_MOUSEWHEEL, wp, lp);
    if (msg == WM_NCDESTROY) RemoveWindowSubclass(h, comboSubclass, 1);
    return DefSubclassProc(h, msg, wp, lp);
}

HWND makeCtl(const wchar_t* cls, const wchar_t* label, DWORD style, int id, DWORD ex = 0) {
    HWND h = CreateWindowExW(ex, cls, label, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, g_page,
                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g_inst, nullptr);
    SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(g_fBody), FALSE);
    if (h && lstrcmpiW(cls, L"COMBOBOX") == 0) SetWindowSubclass(h, comboSubclass, 1, 0);
    return h;
}

HWND makeCombo(int id, const S* labels, int n) {
    HWND h = makeCtl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, id);
    for (int i = 0; i < n; ++i) SendMessageW(h, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(tr(labels[i])));
    applyControlTheme(h, L"DarkMode_CFD");
    SendMessageW(h, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), px(32) - px(6));  // 32px like edits/buttons
    return h;
}

// As wide as its longest choice needs, kControlW at least.
int comboWidth(HWND h) {
    int need = px(kControlW);
    const int n = static_cast<int>(SendMessageW(h, CB_GETCOUNT, 0, 0));
    for (int i = 0; i < n; ++i) {
        wchar_t buf[128] = {};
        if (SendMessageW(h, CB_GETLBTEXTLEN, static_cast<WPARAM>(i), 0) >= 128) continue;
        SendMessageW(h, CB_GETLBTEXT, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(buf));
        need = std::max(need, textWidth(buf, g_fBody) + px(36));  // text margins + arrow
    }
    return std::min(need, px(kControlMaxW));
}

// ---- one shared set of themed controls for every page (lists, edits, buttons) ----
enum ButtonKind : LONG_PTR {
    kBtnSecondary = 0,
    kBtnPrimary = 1,
    kBtnDanger = 2,
    kBtnLink = 3,      // accent text, no frame (link row to a Windows setting)
    kBtnExpander = 4,  // a whole expander row (title, summary, chevron)
    kBtnHyper = 5,     // a web link (left-aligned link text, no frame)
    kBtnNav = 6,       // one page in the navigation column (child of the window, not the page)
    kBtnRadio = 7,     // a whole row: one of several choices (profile)
    kBtnSegment = 8,   // one side of a segmented control
    kBtnResult = 9,    // a whole row: a search result
    kBtnTile = 10 /* + IconChoice */
};
const Item* itemByCtlId(int id) {
    for (const Item& it : g_items)
        if (it.ctlId == id) return &it;
    return nullptr;
}
bool isExpanderOpen(int ctlId) {
    const int e = ctlId - IdExpanderBase;
    return e >= 0 && e < static_cast<int>(Expander::Count) && g_expanded[e];
}
std::vector<HWND> g_edits;  // edits get a painted Fluent frame (see paintPage)

// What a control is right now, for a screen reader (answers kMsgA11yNode).
A11yNode a11yNodeOf(HWND h) {
    const A11yInfo* info = nullptr;
    for (const std::vector<A11yInfo>* v : {&g_a11yPage, &g_a11yNav})
        for (const A11yInfo& i : *v)
            if (i.h == h) info = &i;
    if (!info) return {};
    A11yState st;
    st.enabled = IsWindowEnabled(h) != FALSE;
    st.position = info->position;
    st.setSize = info->setSize;
    const int id = GetDlgCtrlID(h);
    switch (info->el) {
        case Element::Toggle: st.on = SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED; break;
        case Element::Expander: st.expanded = isExpanderOpen(id); break;
        case Element::NavItem: st.selected = id - IdNav == g_tab && !searching(); break;
        case Element::IconTile:
            st.selected = static_cast<int>(parseIconChoice(g_settings.menuIcon)) == id - IdIconTile;
            break;
        case Element::Segment: st.selected = (id - IdMethod == 1) == g_settings.vniMode; break;
        case Element::ProfileRow: st.selected = id - IdProfileRow == (g_shownPickerRow < 0 ? 3 : g_shownPickerRow); break;
        default: break;
    }
    return makeA11yNode(info->el, info->title, info->label, info->help, st);
}

// Every owner-drawn button: accessibility, "press" from Enter / a screen reader, and for
// the navigation column and links the hand cursor and hover.
LRESULT CALLBACK buttonSubclass(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    LRESULT a11y = 0;
    if (a11yMessage(h, msg, wp, lp, &a11y)) return a11y;
    const LONG_PTR kind = GetWindowLongPtrW(h, GWLP_USERDATA);
    switch (msg) {
        case kMsgA11yPress:
            if (IsWindowEnabled(h))
                SendMessageW(GetParent(h), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(h), BN_CLICKED),
                             reinterpret_cast<LPARAM>(h));
            return 0;
        case WM_SETCURSOR:
            if (kind == kBtnNav || kind == kBtnHyper || kind == kBtnLink) {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
            break;
        case WM_MOUSEMOVE:
            if (kind == kBtnNav && g_hoverNav != GetDlgCtrlID(h) - IdNav) {
                const int was = g_hoverNav;
                g_hoverNav = GetDlgCtrlID(h) - IdNav;
                TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, h, 0};
                TrackMouseEvent(&t);
                InvalidateRect(h, nullptr, FALSE);
                if (was >= 0 && was < kPageCount && g_nav[was]) InvalidateRect(g_nav[was], nullptr, FALSE);
            }
            break;
        case WM_MOUSELEAVE:
            if (kind == kBtnNav && g_hoverNav == GetDlgCtrlID(h) - IdNav) {
                g_hoverNav = -1;
                InvalidateRect(h, nullptr, FALSE);
            }
            break;
        case WM_NCDESTROY:
            uiaForget(h);
            RemoveWindowSubclass(h, buttonSubclass, 1);
            break;
        default: break;
    }
    return DefSubclassProc(h, msg, wp, lp);
}

// Owner-drawn Fluent button: identical in light/dark and on every Windows version.
HWND makeButton(const wchar_t* label, int id, LONG_PTR kind = kBtnSecondary) {
    HWND h = makeCtl(L"BUTTON", label, BS_OWNERDRAW | WS_TABSTOP, id);
    SetWindowLongPtrW(h, GWLP_USERDATA, kind);
    SetWindowSubclass(h, buttonSubclass, 1, 0);
    return h;
}

// 2-px focus ring inside `rc`.
void focusRing(Gdiplus::Graphics& g, const RECT& rc, int inset, float radius, COLORREF c) {
    RECT fr = rc;
    InflateRect(&fr, -inset, -inset);
    Gdiplus::GraphicsPath p;
    roundRectPath(p, fr.left + 1.0f, fr.top + 1.0f, static_cast<float>(fr.right - fr.left - 2),
                  static_cast<float>(fr.bottom - fr.top - 2), radius);
    Gdiplus::Pen pen(gc(c), 2.0f);
    g.DrawPath(&pen, &p);
}

// The setting a jump just went to (search, a notice): a short accent bar beside its row.
PageRow g_markRow;
bool g_marked = false;

// One row's part of its card in `r`: rounded only where the card starts / ends, a hairline
// above the next row.
void paintCardPart(HDC dc, const RECT& r, const Item& it, COLORREF fill) {
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetClip(Gdiplus::Rect(r.left, r.top, r.right - r.left, r.bottom - r.top));
    RECT whole = r;
    if (!it.edge.first) whole.top -= px(12);
    if (!it.edge.last) whole.bottom += px(12);
    fillRound(g, whole, g_win11 ? static_cast<float>(px(7)) : 0.0f, fill, g_pal.cardBorder, true);
    if (!it.edge.last) {
        Gdiplus::SolidBrush b(gc(g_pal.divider));
        g.SetSmoothingMode(Gdiplus::SmoothingModeNone);
        g.FillRectangle(&b, static_cast<INT>(r.left + 1), static_cast<INT>(r.bottom - 1),
                        static_cast<INT>(r.right - r.left - 2), 1);
    }
    if (g_marked && sameRow(it.row, g_markRow)) {
        RECT bar = {r.left + px(5), r.top + px(8), r.left + px(8), r.bottom - px(8)};
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        fillRound(g, bar, 1.5f * g_dpi / 96, g_pal.accent, 0, false);
    }
}

// Where a row's text goes inside `r` (its whole rectangle): x only.
int textLeft(const Item& it, const RECT& r) { return r.left + px(kCardPadX) + it.indent * px(kIndent); }
int textRight(const Item& it, const RECT& r) {
    return r.right - px(kCardPadX) - (it.ctlW ? it.ctlW + px(16) : 0);
}
constexpr int kRadioW = 28;     // the circle and its gap
constexpr int kChevronW = 36;
constexpr int kAboutIcon = 40;

// Radio row: the example at the right end of the title's line while both fit.
bool exampleFits(const Item& it, int width) {
    return textWidth(tr(it.title), g_fBody) + px(24) + textWidth(descOf(it), g_fExample) <= width;
}
// Title and, under it, the painted caption.
int textBlockH(const Item& it, int width) {
    int h = textHeight(tr(it.title), width, g_fBody);
    if (paintsDesc(it)) h += px(1) + textHeight(descOf(it), width, g_fCaption);
    return h;
}
void paintTextBlock(HDC dc, const Item& it, int left, int right, int top, int bottom) {
    const int w = right - left, th = textHeight(tr(it.title), w, g_fBody);
    const int y = (top + bottom - textBlockH(it, w)) / 2;
    text(dc, tr(it.title), {left, y, right, y + th}, g_fBody, it.dimmed ? g_pal.subtext : g_pal.text, DT_WORDBREAK);
    if (paintsDesc(it))
        text(dc, descOf(it), {left, y + th + px(1), right, bottom}, g_fCaption, g_pal.subtext, DT_WORDBREAK);
}

// A profile row: circle, title, example sentence.
void paintRadioRow(HDC mem, const RECT& rc, const Item& it, bool selected) {
    const int left = textLeft(it, rc), right = textRight(it, rc), cy = (rc.top + rc.bottom) / 2;
    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        const float d = static_cast<float>(px(18)), x = static_cast<float>(left), y = cy - d / 2;
        if (selected) {
            Gdiplus::SolidBrush a(gc(g_pal.accent)), dot(gc(g_pal.accentText));
            g.FillEllipse(&a, x, y, d, d);
            const float k = d * 0.44f;
            g.FillEllipse(&dot, x + (d - k) / 2, y + (d - k) / 2, k, k);
        } else {
            Gdiplus::Pen pen(gc(g_pal.toggleOffBorder), g_dpi / 96.0f);
            g.DrawEllipse(&pen, x + 0.5f, y + 0.5f, d - 1, d - 1);
        }
    }
    const int tx = left + px(kRadioW);
    if (exampleFits(it, right - tx)) {
        text(mem, tr(it.title), {tx, rc.top, right, rc.bottom}, g_fBody, g_pal.text, DT_SINGLELINE | DT_VCENTER);
        text(mem, descOf(it), {tx, rc.top, right, rc.bottom}, g_fExample, g_pal.subtext,
             DT_SINGLELINE | DT_VCENTER | DT_RIGHT);
    } else {
        paintTextBlock(mem, it, tx, right, rc.top, rc.bottom);
    }
}

// One side of "Telex | VNI": half of a rounded track, the chosen side raised.
void paintSegment(HDC mem, const RECT& rc, const wchar_t* label, bool firstSide, bool selected, bool pressed) {
    Gdiplus::Graphics g(mem);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    RECT track = rc;
    if (firstSide) track.right += px(12);
    else track.left -= px(12);
    fillRound(g, track, static_cast<float>(px(5)), g_dark ? g_pal.bg : g_pal.navHover, g_pal.ctrlBorder, true);
    COLORREF fg = g_pal.subtext;
    if (selected) {
        RECT body = rc;
        InflateRect(&body, -px(3), -px(3));
        fillRound(g, body, static_cast<float>(px(4)), g_hc ? g_pal.navSelected : g_pal.ctrlBg, g_pal.ctrlBorder, true);
        fg = g_hc ? g_pal.navSelectedText : g_pal.text;
        const int mid = (rc.left + rc.right) / 2;
        RECT mark = {mid - px(8), body.bottom - px(4), mid + px(8), body.bottom - px(2)};
        fillRound(g, mark, static_cast<float>(px(1)), g_hc ? fg : g_pal.accent, 0, false);
    } else if (pressed) {
        fg = g_pal.text;
    }
    text(mem, label, rc, selected ? g_fSection : g_fBody, fg, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
}

void drawButton(const DRAWITEMSTRUCT* di) {
    const LONG_PTR kind = GetWindowLongPtrW(di->hwndItem, GWLP_USERDATA);
    const bool pressed = (di->itemState & ODS_SELECTED) != 0;
    // Keyboard focus is always drawn once the keyboard is in use (ODS_NOFOCUSRECT = the
    // window has only been used with the mouse so far).
    const bool focus = (di->itemState & ODS_FOCUS) != 0 && (di->itemState & ODS_NOFOCUSRECT) == 0;
    const int w = di->rcItem.right - di->rcItem.left, h = di->rcItem.bottom - di->rcItem.top;
    // Draw into a memory bitmap and blit: GDI+ straight on the owner-draw DC clips the
    // rounded right edge on some systems.
    HDC mem = CreateCompatibleDC(di->hDC);
    HBITMAP bmp = CreateCompatibleBitmap(di->hDC, w, h);
    HGDIOBJ oldBmp = SelectObject(mem, bmp);
    RECT rc = {0, 0, w, h};
    wchar_t buf[128];
    GetWindowTextW(di->hwndItem, buf, 128);
    if (kind == kBtnExpander || kind == kBtnRadio || kind == kBtnSegment || kind == kBtnLink || kind == kBtnHyper ||
        kind == kBtnNav || kind == kBtnResult) {
        FillRect(mem, &rc, kind == kBtnLink || kind == kBtnSegment ? g_brCard : g_brBg);
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        COLORREF ring = g_pal.focus;
        if (kind == kBtnExpander) {
            const Item* it = itemByCtlId(static_cast<int>(di->CtlID));
            const bool open = isExpanderOpen(static_cast<int>(di->CtlID));
            if (it) {
                paintCardPart(mem, rc, *it, pressed ? g_pal.navHover : g_pal.card);
                paintTextBlock(mem, *it, textLeft(*it, rc), rc.right - px(kCardPadX + kChevronW), 0, h);
            }
            // Chevron down (closed) / up (open), like Win11 Settings expanders.
            RECT cr = {w - px(kCardPadX) - px(24), 0, w - px(kCardPadX), h};
            if (g_fIcon)
                text(mem, std::wstring(1, open ? wchar_t(0xE70E) : wchar_t(0xE70D)), cr, g_fIcon, g_pal.text,
                     DT_SINGLELINE | DT_VCENTER | DT_CENTER);
            else
                text(mem, open ? L"\u25B4" : L"\u25BE", cr, g_fBody, g_pal.text, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
        } else if (kind == kBtnRadio) {
            if (const Item* it = itemByCtlId(static_cast<int>(di->CtlID))) {
                paintCardPart(mem, rc, *it, pressed ? g_pal.navHover : g_pal.card);
                paintRadioRow(mem, rc, *it,
                              it->ctlId - IdProfileRow == (g_shownPickerRow < 0 ? 3 : g_shownPickerRow));
            }
        } else if (kind == kBtnResult) {
            if (const Item* it = itemByCtlId(static_cast<int>(di->CtlID))) {
                paintCardPart(mem, rc, *it, pressed ? g_pal.navHover : g_pal.card);
                const int left = textLeft(*it, rc), right = rc.right - px(kCardPadX);
                const std::wstring where = descOf(*it);
                const int ww = textWidth(where, g_fCaption);
                text(mem, where, {right - ww, 0, right, h}, g_fCaption, g_pal.subtext, DT_SINGLELINE | DT_VCENTER);
                text(mem, tr(it->title), {left, 0, right - ww - px(16), h}, g_fBody, g_pal.text,
                     DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
            }
        } else if (kind == kBtnSegment) {
            const bool second = di->CtlID == static_cast<UINT>(IdMethod + 1);
            paintSegment(mem, rc, buf, !second, g_settings.vniMode == second, pressed);
        } else if (kind == kBtnNav) {
            const int i = static_cast<int>(di->CtlID) - IdNav;
            const bool sel = i == g_tab && !searching();
            if (sel || i == g_hoverNav || pressed)
                fillRound(g, rc, static_cast<float>(px(4)), sel ? g_pal.navSelected : g_pal.navHover, 0, false);
            if (sel) {  // accent pill, like Win11 Settings
                RECT pill = {0, px(10), px(3), h - px(10)};
                fillRound(g, pill, 1.5f * g_dpi / 96, g_hc ? g_pal.navSelectedText : g_pal.accent, 0, false);
            }
            const COLORREF fg = sel ? g_pal.navSelectedText : g_pal.text;
            if (sel) ring = fg;
            int tx = px(16);
            if (g_fIcon && i >= 0 && i < kPageCount) {
                RECT ir = {tx, 0, tx + px(20), h};
                text(mem, std::wstring(1, kNavGlyphs[i]), ir, g_fIcon, fg, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
                tx += px(20 + 14);
            }
            RECT tr1 = {tx, 0, w - px(8), h};
            text(mem, buf, tr1, g_fBody, fg, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
        } else {
            RECT lr = {px(4), 0, w - px(4), h};
            if (kind == kBtnLink) lr.left = 0, lr.right = w;
            text(mem, buf, lr, g_fBody, g_pal.link,
                 DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | (kind == kBtnLink ? DT_RIGHT : DT_LEFT));
        }
        if (focus) focusRing(g, rc, kind == kBtnExpander || kind == kBtnRadio || kind == kBtnResult ? px(3) : 0, static_cast<float>(px(4)), ring);
        BitBlt(di->hDC, di->rcItem.left, di->rcItem.top, w, h, mem, 0, 0, SRCCOPY);
        SelectObject(mem, oldBmp);
        DeleteObject(bmp);
        DeleteDC(mem);
        return;
    }
    FillRect(mem, &rc, g_brCard);
    const bool tile = kind >= kBtnTile;
    const int choice = tile ? static_cast<int>(kind - kBtnTile) : -1;
    const bool selected = tile && static_cast<int>(parseIconChoice(g_settings.menuIcon)) == choice;
    COLORREF fill = g_pal.btnBg, border = g_pal.ctrlBorder, fg = g_pal.btnText;
    if (kind == kBtnPrimary) fill = border = g_pal.accent, fg = g_pal.accentText;
    if (kind == kBtnDanger) fill = g_pal.danger, border = g_hc ? g_pal.ctrlBorder : g_pal.danger, fg = g_pal.dangerText;
    if (pressed) fill = shade(fill, 15);
    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        RECT body = rc;
        if (tile && selected) InflateRect(&body, -1, -1);
        fillRound(g, body, static_cast<float>(px(tile ? 6 : 4)), fill, selected ? g_pal.accent : border, true);
        if (selected) {  // 2px accent ring for the chosen icon
            Gdiplus::GraphicsPath p;
            roundRectPath(p, body.left + 0.5f, body.top + 0.5f, static_cast<float>(body.right - body.left - 1),
                          static_cast<float>(body.bottom - body.top - 1), static_cast<float>(px(6)));
            Gdiplus::Pen pen(gc(g_pal.accent), 2.0f);
            g.DrawPath(&pen, &p);
        }
        // Focus: a solid 2-px ring in the button's own text colour, inside its edge — the
        // colour that is readable on the fill, whatever the fill is (accent, danger, plain).
        if (focus) focusRing(g, rc, px(tile ? 4 : 3), static_cast<float>(px(tile ? 4 : 2)), fg);
    }
    if (tile) {
        // Preview = the keyboard-profile icon the taskbar / Win+Space list will show.
        const int icon = px(32);
        if (HICON ic = static_cast<HICON>(LoadImageW(g_inst, MAKEINTRESOURCEW(profileIconId(static_cast<IconChoice>(choice))),
                                                     IMAGE_ICON, icon, icon, LR_DEFAULTCOLOR))) {
            // Shown on a taskbar-coloured chip, as it will appear.
            const bool light = tip::TaskbarIsLight();
            RECT chip = {(w - px(44)) / 2, px(10), (w + px(44)) / 2, px(10) + px(44)};
            HBRUSH cb = CreateSolidBrush(light ? RGB(0xEE, 0xEE, 0xEE) : RGB(0x1F, 0x1F, 0x1F));
            FillRect(mem, &chip, cb);
            DeleteObject(cb);
            DrawIconEx(mem, (w - icon) / 2, px(16), ic, icon, icon, 0, nullptr, DI_NORMAL);
            DestroyIcon(ic);
        }
        RECT cap = {px(4), px(58), w - px(4), h - px(4)};
        text(mem, buf, cap, g_fCaption, fg, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_END_ELLIPSIS);
    } else {
        text(mem, buf, rc, g_fBody, fg, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
    }
    BitBlt(di->hDC, di->rcItem.left, di->rcItem.top, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

// Edit: borderless native EDIT inside a painted frame; its placeholder is painted here in
// the palette's secondary colour (EM_SETCUEBANNER's grey is unreadable on dark).
LRESULT CALLBACK editSubclass(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR cue) {
    LRESULT r = DefSubclassProc(h, msg, wp, lp);
    switch (msg) {
        case WM_PAINT:
            if (GetWindowTextLengthW(h) == 0 && GetFocus() != h) {
                HDC dc = GetDC(h);
                RECT rc;
                GetClientRect(h, &rc);
                rc.left += 2;
                text(dc, reinterpret_cast<const wchar_t*>(cue), rc, g_fBody, g_pal.subtext,
                     DT_SINGLELINE | DT_VCENTER);
                ReleaseDC(h, dc);
            }
            break;
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            InvalidateRect(h, nullptr, TRUE);
            InvalidateRect(GetParent(h), nullptr, FALSE);  // frame accent line
            break;
        case WM_NCDESTROY: unmarkFieldAsTyped(h); break;
        default: break;
    }
    return r;
}

// `field`: what is typed there (settings_pages.h OwnTextField) — a program's file name takes
// its keys as typed; a shortcut's key and its expansion are Vietnamese text.
HWND makeEdit(int id, const wchar_t* cue, OwnTextField field) {
    HWND h = makeCtl(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, id);
    if (takesKeysAsTyped(field)) markFieldAsTyped(h);
    applyControlTheme(h, L"DarkMode_CFD");
    SetWindowSubclass(h, editSubclass, 1, reinterpret_cast<DWORD_PTR>(cue));
    g_edits.push_back(h);
    return h;
}

// ListView header: fully custom-drawn in palette colours (the themed dark header is
// dim-grey-on-black on Windows 10).
LRESULT CALLBACK headerSubclass(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_ERASEBKGND) {
        RECT rc;
        GetClientRect(h, &rc);
        FillRect(reinterpret_cast<HDC>(wp), &rc, g_brCard);
        return 1;
    }
    return DefSubclassProc(h, msg, wp, lp);
}

LRESULT CALLBACK listSubclass(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_NOTIFY) {
        auto* nm = reinterpret_cast<NMHDR*>(lp);
        if (nm->hwndFrom == ListView_GetHeader(h) && nm->code == NM_CUSTOMDRAW) {
            auto* cd = reinterpret_cast<NMCUSTOMDRAW*>(lp);
            if (cd->dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
            if (cd->dwDrawStage == CDDS_ITEMPREPAINT) {
                RECT rc = cd->rc;
                FillRect(cd->hdc, &rc, g_brCard);
                wchar_t buf[128] = {};
                HDITEMW item = {};
                item.mask = HDI_TEXT;
                item.pszText = buf;
                item.cchTextMax = 128;
                Header_GetItem(nm->hwndFrom, static_cast<int>(cd->dwItemSpec), &item);
                RECT tr1 = rc;
                tr1.left += px(12);
                text(cd->hdc, buf, tr1, g_fSection, g_pal.text, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
                RECT line = {rc.left, rc.bottom - 1, rc.right, rc.bottom};
                HBRUSH b = CreateSolidBrush(g_pal.divider);
                FillRect(cd->hdc, &line, b);
                if (cd->dwItemSpec == 0) {  // column separator
                    RECT sep = {rc.right - 1, rc.top + px(6), rc.right, rc.bottom - px(6)};
                    FillRect(cd->hdc, &sep, b);
                }
                DeleteObject(b);
                return CDRF_SKIPDEFAULT;
            }
        }
    }
    return DefSubclassProc(h, msg, wp, lp);
}

HWND makeList(int id, const wchar_t* c1, const wchar_t* c2) {
    HWND h = makeCtl(WC_LISTVIEWW, L"", LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER | WS_TABSTOP,
                     id);
    ListView_SetExtendedListViewStyle(h, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    applyControlTheme(h, L"DarkMode_Explorer");
    if (HWND hdr = ListView_GetHeader(h)) {
        applyControlTheme(hdr, L"DarkMode_ItemsView");
        SetWindowSubclass(hdr, headerSubclass, 1, 0);
    }
    SetWindowSubclass(h, listSubclass, 1, 0);
    // Body = the card colour, so the list reads as part of the card (framed in paintPage).
    ListView_SetBkColor(h, g_pal.card);
    ListView_SetTextBkColor(h, g_pal.card);
    ListView_SetTextColor(h, g_pal.text);
    LVCOLUMNW col = {};
    col.mask = LVCF_TEXT | LVCF_WIDTH;
    col.cx = px(200);
    col.pszText = const_cast<LPWSTR>(c1);
    ListView_InsertColumn(h, 0, &col);
    col.cx = px(360);
    col.pszText = const_cast<LPWSTR>(c2);
    ListView_InsertColumn(h, 1, &col);
    return h;
}

void fitColumns() {
    if (!g_list) return;
    RECT rc;
    GetClientRect(g_list, &rc);
    ListView_SetColumnWidth(g_list, 0, rc.right * 2 / 5);
    ListView_SetColumnWidth(g_list, 1, LVSCW_AUTOSIZE_USEHEADER);  // last column fills the rest
}

void createControls() {
    g_list = g_edit1 = g_edit2 = g_combo = nullptr;
    g_blockButtons.clear();
    g_linkButtons.clear();
    g_edits.clear();
    // Creation order = the order a screen reader walks the page (and the Tab order).
    g_titleText = makeText(Element::PageTitle, pageHeading());
    for (Item& it : g_items) {
        const std::wstring title = tr(it.title), help = hasDesc(it) ? descOf(it) : std::wstring();
        if (it.kind == ItemKind::Section) {
            it.text = makeText(Element::SectionTitle, title);
            it.text2 = makeText(Element::Caption, help);
        } else if (it.kind == ItemKind::About) {
            it.text = makeText(Element::Caption, aboutSpoken());
            it.hwnd = makeButton(title.c_str(), it.ctlId);
            describeCtl(it.hwnd, Element::ActionButton, title, L"", tr(S::CheckNowDesc));
        } else if (it.kind == ItemKind::Setting && it.ctl == Ctl::None) {
            it.text = makeText(Element::Caption, help.empty() ? title : title + L". " + help);
        } else if (it.kind == ItemKind::Result) {
            it.hwnd = makeButton(title.c_str(), it.ctlId, kBtnResult);
            describeCtl(it.hwnd, it.el, title, L"", help);
        }
        if (it.kind == ItemKind::Setting) {
            if (it.ctl == Ctl::Toggle) {
                it.hwnd = CreateWindowExW(0, kToggleClass, tr(it.title), WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0,
                                          10, 10, g_page,
                                          reinterpret_cast<HMENU>(
                                              static_cast<INT_PTR>(it.toggle < 0 ? it.ctlId : IdToggleBase + it.toggle)),
                                          g_inst, nullptr);
                if (it.dimmed) EnableWindow(it.hwnd, FALSE);
                describeCtl(it.hwnd, it.el, title, L"", help);
            } else if (it.ctl == Ctl::Combo) {
                switch (it.ctlId) {
                    case IdComboHotkey: it.hwnd = makeCombo(it.ctlId, kHotkeyLabels, 4); break;
                    case IdComboLang: {
                        it.hwnd = makeCtl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, it.ctlId);
                        SendMessageW(it.hwnd, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Tiếng Việt"));
                        SendMessageW(it.hwnd, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"English"));
                        applyControlTheme(it.hwnd, L"DarkMode_CFD");
                        SendMessageW(it.hwnd, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), px(32) - px(6));
                        break;
                    }
                    case IdComboGameHotkey: {
                        it.hwnd = makeCtl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, it.ctlId);
                        for (const GameHotkeyChoice& c : kGameModeHotkeys)
                            SendMessageW(it.hwnd, CB_ADDSTRING, 0,
                                         reinterpret_cast<LPARAM>(c.label ? c.label : tr(S::HotkeyOff)));
                        applyControlTheme(it.hwnd, L"DarkMode_CFD");
                        SendMessageW(it.hwnd, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), px(32) - px(6));
                        break;
                    }
                    case IdComboIndicator:
                    case IdComboHookTyping: {
                        const S labels[] = {S::IndicatorAuto, S::On, S::Off};  // SwitchIndicator / HookTyping order
                        it.hwnd = makeCombo(it.ctlId, labels, 3);
                        break;
                    }
                    case IdComboTrayStyle: {
                        const S labels[] = {S::TrayStyleLetter, S::TrayStyleKeyboard};  // TrayStyle order
                        it.hwnd = makeCombo(it.ctlId, labels, 2);
                        break;
                    }
                    case IdComboEncoding: {
                        const S labels[] = {S::EncodingUnicode, S::EncodingTcvn3};  // outputTcvn3 false / true
                        it.hwnd = makeCombo(it.ctlId, labels, 2);
                        break;
                    }
                    case IdComboConvertFrom: {
                        S labels[kConvertSourceCount];  // Tự nhận, then kEncodingOrder
                        for (int i = 0; i < kConvertSourceCount; ++i) labels[i] = convertSourceLabel(i);
                        it.hwnd = makeCombo(it.ctlId, labels, kConvertSourceCount);
                        break;
                    }
                    case IdComboConvertTo: {
                        S labels[charset::kEncodingCount];  // kEncodingOrder
                        for (int i = 0; i < charset::kEncodingCount; ++i) labels[i] = encodingLabel(kEncodingOrder[i]);
                        it.hwnd = makeCombo(it.ctlId, labels, charset::kEncodingCount);
                        break;
                    }
                    case IdComboConvertHotkey: {
                        it.hwnd = makeCtl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, it.ctlId);
                        for (const HotkeyChoice& c : kConvertHotkeys)
                            SendMessageW(it.hwnd, CB_ADDSTRING, 0,
                                         reinterpret_cast<LPARAM>(c.label ? c.label : tr(S::HotkeyOff)));
                        applyControlTheme(it.hwnd, L"DarkMode_CFD");
                        SendMessageW(it.hwnd, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), px(32) - px(6));
                        break;
                    }
                    case IdComboAddTones: {
                        it.hwnd = makeCtl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, it.ctlId);
                        for (const HotkeyChoice& c : kAddTonesHotkeys)
                            SendMessageW(it.hwnd, CB_ADDSTRING, 0,
                                         reinterpret_cast<LPARAM>(c.label ? c.label : tr(S::HotkeyOff)));
                        applyControlTheme(it.hwnd, L"DarkMode_CFD");
                        SendMessageW(it.hwnd, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), px(32) - px(6));
                        break;
                    }
                    default: break;
                }
                describeCtl(it.hwnd, it.el, title, L"", help);
            } else if (it.ctl == Ctl::Segment) {
                it.hwnd = makeButton(tr(S::Telex), IdMethod, kBtnSegment);
                it.hwnd2 = makeButton(tr(S::Vni), IdMethod + 1, kBtnSegment);
                // "Telex, Kiểu gõ"; the help text is that method's own line.
                describeCtl(it.hwnd, it.el, title, tr(S::Telex), tr(S::InputMethodTelexDesc), 1, 2);
                describeCtl(it.hwnd2, it.el, title, tr(S::Vni), tr(S::InputMethodVniDesc), 2, 2);
            } else if (it.ctl == Ctl::Button) {
                if (it.ctlId == IdUninstall) it.hwnd = makeButton(tr(S::UninstallButton), it.ctlId, kBtnDanger);
                else if (it.ctlId == IdConflicts) it.hwnd = makeButton(tr(S::ConflictButton), it.ctlId, kBtnPrimary);
                else if (it.ctlId == IdDefaultInput)
                    it.hwnd = makeButton(tr(S::DefaultInputButton), it.ctlId, kBtnPrimary);
                else if (it.ctlId == IdClearLearned) it.hwnd = makeButton(tr(S::ClearLearnedButton), it.ctlId);
                else if (it.ctlId == IdTextPrediction)
                    it.hwnd = makeButton(tr(S::TextPredictionButton), it.ctlId, kBtnLink);
                else if (it.ctlId == IdMixedCard) it.hwnd = makeButton(tr(S::MixedCardButton), it.ctlId, kBtnPrimary);
                else if (it.ctlId == IdConvertSwap) it.hwnd = makeButton(tr(S::ConvertSwapButton), it.ctlId);
                else if (it.ctlId == IdConvertRun) it.hwnd = makeButton(tr(S::ConvertRunButton), it.ctlId, kBtnPrimary);
                else it.hwnd = makeButton(tr(it.title), it.ctlId);
                describeCtl(it.hwnd, it.el, title, windowText(it.hwnd), help);
            }
        } else if (it.kind == ItemKind::Radio) {
            // Pressing the chosen row changes nothing; it stays focusable so the keyboard and a
            // screen reader can find which one is in use.
            it.hwnd = makeButton(title.c_str(), it.ctlId, kBtnRadio);
            describeCtl(it.hwnd, it.el, title, L"", help, it.ctlId - IdProfileRow + 1, g_shownPickerRow < 0 ? 4 : 3);
        } else if (it.kind == ItemKind::Expander) {
            it.hwnd = makeButton(tr(it.title), it.ctlId, kBtnExpander);
            describeCtl(it.hwnd, it.el, title, L"", help);
        } else if (it.kind == ItemKind::IconPicker) {
            it.text = makeText(Element::Caption, title);
            it.text2 = makeText(Element::Caption, help);
            for (int i = 0; i < kIconChoiceCount; ++i) {
                HWND t = makeButton(tr(kIconLabels[i]), IdIconTile + i, kBtnTile + i);
                describeCtl(t, it.el, tr(kIconLabels[i]), L"", title, i + 1, kIconChoiceCount);
                g_blockButtons.push_back(t);
            }
        } else if (it.kind == ItemKind::Links) {
            for (int i = 0; i < kWebLinkCount; ++i) {
                HWND b = makeButton(tr(kWebLinks[i].label), IdWebLink + i, kBtnHyper);
                describeCtl(b, it.el, tr(kWebLinks[i].label), L"", webLinkUrl(i));
                g_linkButtons.push_back(b);
            }
        } else if (it.kind == ItemKind::Block) {
            const bool sc = g_tab == 2;
            g_list = sc ? makeList(IdScList, tr(S::ShortcutKey), tr(S::ShortcutValue))
                        : makeList(IdAppList, tr(S::AppExe), tr(S::AppModeLabel));
            g_edit1 = sc ? makeEdit(IdScKey, tr(S::ShortcutKey), OwnTextField::ShortcutKey)
                         : makeEdit(IdAppExe, tr(S::AppExe), OwnTextField::AppName);
            if (sc) g_edit2 = makeEdit(IdScValue, tr(S::ShortcutValue), OwnTextField::ShortcutValue);
            else g_combo = makeCombo(IdAppMode, kModeLabels, kModeCount);
            g_blockButtons.push_back(makeButton(tr(S::Add), sc ? IdScAdd : IdAppAdd, kBtnPrimary));
            g_blockButtons.push_back(makeButton(tr(S::Remove), sc ? IdScRemove : IdAppRemove));
            if (sc) {
                g_blockButtons.push_back(makeButton(tr(S::Import), IdScImport));
                g_blockButtons.push_back(makeButton(tr(S::Export), IdScExport));
            }
            // The table is named by its card; the boxes under it by their placeholder.
            describeCtl(g_list, it.el, title, L"", help);
            describeCtl(g_edit1, Element::TextField, tr(sc ? S::ShortcutKey : S::AppExe));
            if (g_edit2) describeCtl(g_edit2, Element::TextField, tr(S::ShortcutValue));
            if (g_combo) describeCtl(g_combo, Element::Combo, tr(S::AppModeLabel));
            for (HWND b : g_blockButtons) describeCtl(b, Element::TableButton, windowText(b));
        }
        if (it.ctl == Ctl::Toggle) it.ctlW = px(kToggleW + 56);  // "Bật"/"Tắt" + the switch
        else if (it.ctl == Ctl::Combo) {
            it.ctlW = comboWidth(it.hwnd);
            // It takes its real closed height at its first resize; placeControls centres on that.
            SetWindowPos(it.hwnd, nullptr, 0, 0, it.ctlW, px(320), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
        }
        else if (it.ctl == Ctl::Segment) it.ctlW = px(176);
        else if (it.ctl == Ctl::Button && it.kind != ItemKind::Radio && it.kind != ItemKind::Result)
            it.ctlW = std::max(px(kButtonMinW), textWidth(windowText(it.hwnd), g_fBody) + px(it.ctlId == IdTextPrediction ? 8 : 28));
    }
}

// ---- tooltips: the captions of rows whose title says it all, and the longer notes. One
// tooltip window per built page; a rectangle of the page per row plus the row's control.
HWND g_tips = nullptr;

TTTOOLINFOW tipTool(size_t item, HWND control) {
    TTTOOLINFOW t = {};
    t.cbSize = sizeof t;
    t.hwnd = g_page;
    t.uFlags = TTF_SUBCLASS;
    t.uId = control ? reinterpret_cast<UINT_PTR>(control) : item + 1;
    if (control) t.uFlags |= TTF_IDISHWND;
    return t;
}

void destroyTips() {
    if (g_tips) DestroyWindow(g_tips);
    g_tips = nullptr;
}

void createTips() {
    for (size_t i = 0; i < g_items.size(); ++i) {
        std::wstring s = tipOf(g_items[i]);
        if (s.empty()) continue;
        if (!g_tips) {
            g_tips = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, 0, 0,
                                     0, 0, g_wnd, nullptr, g_inst, nullptr);
            if (!g_tips) return;
            SendMessageW(g_tips, WM_SETFONT, reinterpret_cast<WPARAM>(g_fCaption), FALSE);
            SendMessageW(g_tips, TTM_SETMAXTIPWIDTH, 0, px(360));
            SendMessageW(g_tips, TTM_SETDELAYTIME, TTDT_AUTOPOP, 20000);
            allowDark(g_tips);
            SetWindowTheme(g_tips, g_dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
        }
        for (HWND control : {static_cast<HWND>(nullptr), g_items[i].hwnd}) {
            if (!control && g_items[i].kind == ItemKind::Expander) continue;
            TTTOOLINFOW t = tipTool(i, control);
            t.lpszText = &s[0];
            SendMessageW(g_tips, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&t));
            if (!g_items[i].hwnd) break;
        }
    }
}

// After a layout or a scroll: the rows moved.
void placeTips() {
    if (!g_tips) return;
    for (size_t i = 0; i < g_items.size(); ++i) {
        if (tipOf(g_items[i]).empty()) continue;
        TTTOOLINFOW t = tipTool(i, nullptr);
        t.rect = g_items[i].rc;
        OffsetRect(&t.rect, 0, -g_scroll);
        SendMessageW(g_tips, TTM_NEWTOOLRECTW, 0, reinterpret_cast<LPARAM>(&t));
    }
}

// Computes rects (page coordinates) and the total content height.
void layout() {
    RECT client;
    GetClientRect(g_page, &client);
    const int x0 = px(kPad), x1 = client.right - px(kPad);
    int y = px(kContentY);
    for (Item& it : g_items) {
        const bool top = &it == &g_items.front();
        if (it.card.card != RowCard::None && it.edge.first && !top && (&it - 1)->card.card != RowCard::None)
            y += px(kCardGap);  // a card right after another card
        RECT row = {x0, y, x1, y};
        switch (it.kind) {
            case ItemKind::Section:
                if (!top) row.top = y += px(kSectionGap);
                row.bottom = y + px(kSectionH);
                if (hasDesc(it)) row.bottom += textHeight(tr(it.desc), x1 - x0 - px(32), g_fCaption) + px(6);
                break;
            case ItemKind::Setting:
                row.bottom = y + std::max(px(kRowH), textBlockH(it, textRight(it, row) - textLeft(it, row)) + 2 * px(kRowPadY));
                break;
            case ItemKind::Expander:
                row.bottom = y + std::max(px(kRowH), textBlockH(it, row.right - px(kCardPadX + kChevronW) - textLeft(it, row)) +
                                                         2 * px(kRowPadY));
                break;
            case ItemKind::Radio: {
                const int w = textRight(it, row) - textLeft(it, row) - px(kRadioW);
                row.bottom = y + (exampleFits(it, w) ? px(kRowH) : textBlockH(it, w) + 2 * px(kRowPadY));
                break;
            }
            case ItemKind::Result: row.bottom = y + px(kRowH); break;
            case ItemKind::Block: {
                const int textW = x1 - x0 - 2 * px(kCardPadX);
                const int head = textHeight(tr(it.title), textW, g_fSection) + px(4) + textHeight(tr(it.desc), textW, g_fCaption);
                row.bottom = y + 2 * px(kCardPadY) + head + px(16) + px(it.blockHeight);
                break;
            }
            case ItemKind::IconPicker:
                row.bottom = y + textBlockH(it, textRight(it, row) - textLeft(it, row)) + 2 * px(kCardPadY) + px(12) + px(kTileH);
                break;
            case ItemKind::About: row.bottom = y + px(kAboutIcon + 24); break;
            case ItemKind::Links:
                row.top = y += px(16);
                row.bottom = y + px(kLinkRowH + kCopyrightH);  // the links, then the copyright line
                break;
        }
        it.rc = row;
        y = row.bottom;
    }
    g_contentH = y + px(24);
}

void placeControls() {
    HDWP dwp = BeginDeferWindowPos(24);
    auto put = [&](HWND h, int x, int y, int w, int hh) {
        if (h) dwp = DeferWindowPos(dwp, h, nullptr, x, y - g_scroll, w, hh, SWP_NOZORDER | SWP_NOACTIVATE);
    };
    {  // the page title's text element (same rectangle as paintPage)
        RECT client;
        GetClientRect(g_page, &client);
        put(g_titleText, px(kPad), px(kTitleY), client.right - 2 * px(kPad), px(kTitleH));
    }
    for (Item& it : g_items) {
        const RECT& r = it.rc;
        const int midY = (r.top + r.bottom) / 2;
        // Text elements over the painted text (they paint nothing: see textProc).
        if (it.kind == ItemKind::Section) {
            put(it.text, r.left, r.top, r.right - r.left, px(kSectionH));
            put(it.text2, r.left, r.top + px(kSectionH), r.right - r.left, r.bottom - r.top - px(kSectionH));
        } else if (it.kind == ItemKind::IconPicker) {
            const int headH = (r.bottom - r.top) - 2 * px(kCardPadY) - px(12) - px(kTileH);
            put(it.text, r.left + px(kCardPadX), r.top + px(kCardPadY), r.right - r.left - 2 * px(kCardPadX), headH / 2);
            put(it.text2, r.left + px(kCardPadX), r.top + px(kCardPadY) + headH / 2, r.right - r.left - 2 * px(kCardPadX),
                headH - headH / 2);
        } else if (it.text) {
            put(it.text, r.left, r.top, r.right - r.left, r.bottom - r.top);
        }
        if (it.kind == ItemKind::Links) {
            // Each link is as wide as its text (+4 px each side for the focus ring).
            int x = r.left - px(4);
            HDC dc = GetDC(g_page);
            HGDIOBJ old = SelectObject(dc, g_fBody);
            for (HWND b : g_linkButtons) {
                const std::wstring s = windowText(b);
                SIZE sz = {0, 0};
                GetTextExtentPoint32W(dc, s.c_str(), static_cast<int>(s.size()), &sz);
                put(b, x, r.top - px(4), sz.cx + px(8), px(kLinkRowH) + px(8));
                x += sz.cx + px(8) + px(16);
            }
            SelectObject(dc, old);
            ReleaseDC(g_page, dc);
        }
        if ((it.kind == ItemKind::Setting || it.kind == ItemKind::About) && it.hwnd) {
            const int right = r.right - px(kCardPadX);
            if (it.ctl == Ctl::Toggle) {
                const int w = px(kToggleW + 8), h = px(kToggleH + 8);
                put(it.hwnd, right - w, midY - h / 2, w, h);
            } else if (it.ctl == Ctl::Combo) {
                RECT closed;  // the height it really has; the 320 is with its list open
                GetWindowRect(it.hwnd, &closed);
                put(it.hwnd, right - it.ctlW, midY - (closed.bottom - closed.top) / 2, it.ctlW, px(320));
            } else if (it.ctl == Ctl::Segment) {
                put(it.hwnd, right - it.ctlW, midY - px(16), it.ctlW / 2, px(32));
                put(it.hwnd2, right - it.ctlW + it.ctlW / 2, midY - px(16), it.ctlW - it.ctlW / 2, px(32));
            } else if (it.ctl == Ctl::Button) {
                put(it.hwnd, right - it.ctlW, midY - px(15), it.ctlW, px(30));
            }
        } else if (it.kind == ItemKind::Expander || it.kind == ItemKind::Radio || it.kind == ItemKind::Result) {
            put(it.hwnd, r.left, r.top, r.right - r.left, r.bottom - r.top);
        } else if (it.kind == ItemKind::IconPicker) {
            int x = textLeft(it, r);
            const int y = r.bottom - px(kCardPadY) - px(kTileH);
            for (HWND t : g_blockButtons) {
                put(t, x, y, px(kTileW), px(kTileH));
                x += px(kTileW + 8);
            }
        } else if (it.kind == ItemKind::Block) {
            const int left = r.left + px(kCardPadX), right = r.right - px(kCardPadX);
            int y = r.bottom - px(kCardPadY) - px(it.blockHeight);
            const int listH = px(it.blockHeight) - px(32 + 8 + 32 + 8);
            put(g_list, left, y, right - left, listH);
            y += listH + px(8);
            const int half = (right - left - px(8)) / 2;
            // Edits sit inside a painted 32px frame: 10px side padding, one text line tall.
            const int lineH = px(20), inset = (px(32) - lineH) / 2;
            put(g_edit1, left + px(10), y + inset, half - px(20), lineH);
            put(g_edit2, left + half + px(8) + px(10), y + inset, half - px(20), lineH);
            if (g_combo) put(g_combo, left + half + px(8), y, half, px(320));
            y += px(32 + 8);
            int bx = left;
            for (HWND b : g_blockButtons) {
                put(b, bx, y, px(112), px(32));
                bx += px(112 + 8);
            }
        }
    }
    EndDeferWindowPos(dwp);
    fitColumns();
    placeTips();
}

void updateScrollbar() {
    RECT rc;
    GetClientRect(g_page, &rc);
    const int maxScroll = std::max(0, g_contentH - static_cast<int>(rc.bottom));
    g_scroll = std::min(g_scroll, maxScroll);
    SCROLLINFO si = {};
    si.cbSize = sizeof si;
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    si.nMax = g_contentH - 1;
    si.nPage = static_cast<UINT>(rc.bottom);
    si.nPos = g_scroll;
    SetScrollInfo(g_page, SB_VERT, &si, TRUE);
}

void scrollTo(int pos) {
    RECT rc;
    GetClientRect(g_page, &rc);
    pos = std::max(0, std::min(pos, std::max(0, g_contentH - static_cast<int>(rc.bottom))));
    if (pos == g_scroll) return;
    g_scroll = pos;
    placeControls();
    updateScrollbar();
    InvalidateRect(g_page, nullptr, TRUE);
    // A moved child keeps its pixels. The native drop-downs draw a hover look of their own
    // when the wheel carries them under the pointer, and one was seen keeping it after it
    // had moved on (GitHub #235 test round): draw them again where they are now.
    for (const Item& it : g_items)
        if (it.ctl == Ctl::Combo && it.hwnd) InvalidateRect(it.hwnd, nullptr, TRUE);
}

// ---------------------------------------------------------------- state sync
int modeIndex(AppMode m) {
    for (int i = 0; i < kModeCount; ++i)
        if (kModes[i] == m) return i;
    return 0;
}

void addRow(HWND list, int row, const std::wstring& a, const std::wstring& b) {
    LVITEMW it = {};
    it.mask = LVIF_TEXT;
    it.iItem = row;
    it.pszText = const_cast<LPWSTR>(a.c_str());
    ListView_InsertItem(list, &it);
    ListView_SetItemText(list, row, 1, const_cast<LPWSTR>(b.c_str()));
}

std::wstring listText(HWND list, int row, int col) {
    wchar_t buf[1024] = {};
    ListView_GetItemText(list, row, col, buf, 1024);
    return buf;
}

void fillList() {
    if (!g_list) return;
    ListView_DeleteAllItems(g_list);
    int row = 0;
    if (g_tab == 2) {
        for (const auto& kv : g_settings.shortcuts) addRow(g_list, row++, u16w(kv.first), u16w(kv.second));
    } else {
        for (const auto& kv : g_settings.appModes)
            addRow(g_list, row++, widen(kv.first), tr(kModeLabels[modeIndex(kv.second)]));
    }
    fitColumns();
}

void sync() {
    if (!g_page) return;
    g_syncing = true;
    for (const Item& it : g_items) {
        if (!it.hwnd) continue;
        if (it.ctl == Ctl::Toggle && it.toggle < 0) {  // Windows' own values
            const bool on = it.ctlId == IdStartup ? startsWithWindows(startupNow()) : readPerAppInput() == PerAppInput::On;
            SendMessageW(it.hwnd, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
            continue;
        }
        if (it.ctl == Ctl::Segment) {
            InvalidateRect(it.hwnd, nullptr, FALSE);
            InvalidateRect(it.hwnd2, nullptr, FALSE);
            continue;
        }
        if (it.ctl == Ctl::Toggle) {
            SendMessageW(it.hwnd, BM_SETCHECK, (g_settings.*kToggles[it.toggle].field) ? BST_CHECKED : BST_UNCHECKED, 0);
            continue;
        }
        int sel = 0;
        switch (it.ctlId) {
            case IdComboHotkey:
                for (int i = 0; i < 4; ++i)
                    if (g_settings.switchHotkey == kHotkeys[i]) sel = i;
                break;
            case IdComboLang: sel = g_settings.uiLanguage == "en" ? 1 : 0; break;
            case IdComboAddTones: sel = static_cast<int>(addTonesHotkeyIndex(g_settings.addTonesHotkey)); break;
            case IdComboGameHotkey: sel = static_cast<int>(gameModeHotkeyIndex(g_settings.gameModeHotkey)); break;
            case IdComboIndicator: sel = static_cast<int>(parseSwitchIndicator(g_settings.switchIndicator)); break;
            case IdComboHookTyping: sel = static_cast<int>(parseHookTyping(g_settings.hookTyping)); break;
            case IdComboTrayStyle: sel = static_cast<int>(parseTrayStyle(g_settings.trayIconStyle)); break;
            case IdComboEncoding: sel = g_settings.outputTcvn3 ? 1 : 0; break;
            case IdComboConvertFrom: sel = convertSourceIndex(convertChoiceNow()); break;
            case IdComboConvertTo: sel = encodingIndex(encodingId(convertChoiceNow().dir.to)); break;
            case IdComboConvertHotkey: sel = static_cast<int>(convertHotkeyIndex(g_settings.convertHotkey)); break;
            default: continue;
        }
        SendMessageW(it.hwnd, CB_SETCURSEL, static_cast<WPARAM>(sel), 0);
    }
    if (g_combo) SendMessageW(g_combo, CB_SETCURSEL, 0, 0);
    fillList();
    g_syncing = false;
    InvalidateRect(g_page, nullptr, FALSE);
    for (HWND b : g_blockButtons) InvalidateRect(b, nullptr, FALSE);
}

void buildPage() {
    if (!g_page) return;
    SendMessageW(g_page, WM_SETREDRAW, FALSE, 0);  // one repaint, when the page is complete
    destroyTips();  // first: it is hooked into the controls below
    // Destroy the previous page's controls.
    for (const A11yInfo& i : g_a11yPage)
        if (traitsOf(i.el).native) uiaClearAnnotation(i.h);
    g_a11yPage.clear();
    g_titleText = nullptr;
    {  // the pane's name for a screen reader, which reads one "&" in window text as a mnemonic mark
        std::wstring name;
        for (wchar_t c : pageHeading()) name.append(c == L'&' ? 2 : 1, c);
        SetWindowTextW(g_page, name.c_str());
    }
    HWND child = GetWindow(g_page, GW_CHILD);
    while (child) {
        HWND next = GetWindow(child, GW_HWNDNEXT);
        DestroyWindow(child);
        child = next;
    }
    g_items = pageItems(g_tab);
    g_scroll = 0;
    createControls();
    createTips();
    layout();
    placeControls();
    updateScrollbar();
    sync();
    SendMessageW(g_page, WM_SETREDRAW, TRUE, 0);
    RedrawWindow(g_page, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

// ---------------------------------------------------------------- painting
void paintControlFrames(HDC dc, Gdiplus::Graphics& g);

void paintPage(HDC dc, const RECT& client) {
    FillRect(dc, &client, g_brBg);
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    const int off = -g_scroll;
    RECT title = {px(kPad), px(kTitleY) + off, client.right - px(kPad), px(kTitleY + kTitleH) + off};
    text(dc, pageHeading(), title, g_fTitle, g_pal.text, DT_SINGLELINE | DT_VCENTER);
    for (const Item& it : g_items) {
        RECT r = it.rc;
        OffsetRect(&r, 0, off);
        if (r.bottom < 0 || r.top > client.bottom) continue;
        const int left = textLeft(it, r), right = textRight(it, r);
        switch (it.kind) {
            case ItemKind::Section: {
                RECT head = {r.left, r.top, r.right, r.top + px(kSectionH)};
                text(dc, tr(it.title), head, g_fSection, g_pal.text, DT_SINGLELINE | DT_VCENTER);
                if (hasDesc(it))
                    text(dc, tr(it.desc), {r.left, head.bottom, r.right - px(32), r.bottom}, g_fCaption, g_pal.subtext,
                         DT_WORDBREAK);
                break;
            }
            case ItemKind::Expander:
            case ItemKind::Result:
            case ItemKind::Radio: break;  // the row is one button and paints itself
            case ItemKind::Setting:
                if (!it.plain) paintCardPart(dc, r, it, g_pal.card);
                paintTextBlock(dc, it, left, right, r.top, r.bottom);
                if (it.ctl == Ctl::Toggle && it.hwnd) {  // "Bật"/"Tắt" left of the switch
                    const bool on = SendMessageW(it.hwnd, BM_GETCHECK, 0, 0) == BST_CHECKED;
                    RECT lr = {r.right - px(kCardPadX) - px(kToggleW + 8) - px(56), r.top,
                               r.right - px(kCardPadX) - px(kToggleW + 8) - px(8), r.bottom};
                    text(dc, tr(on ? S::On : S::Off), lr, g_fBody, it.dimmed ? g_pal.subtext : g_pal.text,
                         DT_SINGLELINE | DT_VCENTER | DT_RIGHT);
                }
                break;
            case ItemKind::Block: {
                paintCardPart(dc, r, it, g_pal.card);
                RECT tr1 = {left, r.top + px(kCardPadY), right, r.bottom};
                const int th = textHeight(tr(it.title), right - left, g_fSection);
                text(dc, tr(it.title), tr1, g_fSection, g_pal.text, DT_WORDBREAK);
                tr1.top += th + px(4);
                text(dc, tr(it.desc), tr1, g_fCaption, g_pal.subtext, DT_WORDBREAK);
                break;
            }
            case ItemKind::IconPicker:
                paintCardPart(dc, r, it, g_pal.card);
                paintTextBlock(dc, it, left, right, r.top + px(kCardPadY), r.bottom - px(kCardPadY + 12 + kTileH));
                break;
            case ItemKind::About: {
                paintCardPart(dc, r, it, g_pal.card);
                const int icon = px(kAboutIcon), mid = (r.top + r.bottom) / 2, x = left + icon + px(14);
                if (g_bigIcon) DrawIconEx(dc, left, mid - icon / 2, g_bigIcon, icon, icon, 0, nullptr, DI_NORMAL);
                text(dc, appLine(), {x, mid - px(20), right, mid}, g_fHeader, g_pal.text, DT_SINGLELINE | DT_VCENTER);
                const bool idle = updateFlow().phase() == UpdateFlow::Phase::Idle;
                const COLORREF c = !idle || g_hc                             ? g_pal.subtext
                                   : g_updateNote == UpdateNote::Current ? (g_dark ? RGB(0x6C, 0xCB, 0x5F) : RGB(0x0F, 0x7B, 0x0F))
                                   : g_updateNote == UpdateNote::New     ? g_pal.accent
                                                                         : g_pal.subtext;
                text(dc, updateLine(), {x, mid, right, mid + px(18)}, g_fCaption, c,
                     DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
                break;
            }
            case ItemKind::Links:  // link buttons (createControls); below them, whose app this is
                text(dc, copyrightNow(), {r.left, r.top + px(kLinkRowH), r.right, r.bottom}, g_fCaption, g_pal.subtext,
                     DT_SINGLELINE | DT_BOTTOM | DT_NOPREFIX);
                break;
        }
    }
    paintControlFrames(dc, g);
}

// Fluent text-box frames around the borderless edits, and a frame around each list.
void paintControlFrames(HDC dc, Gdiplus::Graphics& g) {
    auto frameOf = [&](HWND h, int padX, int padY) {
        RECT r;
        GetWindowRect(h, &r);
        MapWindowPoints(nullptr, g_page, reinterpret_cast<POINT*>(&r), 2);
        InflateRect(&r, padX, padY);
        return r;
    };
    const float radius = static_cast<float>(px(4));
    for (HWND e : g_edits) {
        if (!IsWindowVisible(e)) continue;
        const int inset = (px(32) - px(20)) / 2;
        RECT r = frameOf(e, px(10), inset);
        fillRound(g, r, radius, g_pal.ctrlBg, g_pal.ctrlBorder, true);
        const bool focus = GetFocus() == e;
        RECT line = {r.left + px(1), r.bottom - (focus ? px(2) : 1), r.right - px(1), r.bottom};
        HBRUSH b = CreateSolidBrush(focus ? g_pal.accent : g_pal.toggleOffBorder);
        FillRect(dc, &line, b);
        DeleteObject(b);
    }
    if (g_list && IsWindowVisible(g_list)) {
        RECT r = frameOf(g_list, 1, 1);
        Gdiplus::GraphicsPath path;
        roundRectPath(path, r.left + 0.5f, r.top + 0.5f, static_cast<float>(r.right - r.left - 1),
                      static_cast<float>(r.bottom - r.top - 1), radius);
        Gdiplus::Pen pen(gc(g_pal.ctrlBorder), 1.0f);
        g.DrawPath(&pen, &path);
    }
}

void paintNav(HDC dc, const RECT& client) {
    RECT nav = {0, 0, px(kNavW), client.bottom};
    FillRect(dc, &nav, g_brBg);
    // Header: app icon + name
    const int icon = px(32);
    if (g_appIcon) DrawIconEx(dc, px(20), px(20), g_appIcon, icon, icon, 0, nullptr, DI_NORMAL);
    RECT hr = {px(20) + icon + px(12), px(20), nav.right - px(12), px(20) + icon};
    text(dc, L"VietTelex", hr, g_fHeader, g_pal.text, DT_SINGLELINE | DT_VCENTER);
    // The search box: the same painted frame as the page's edits, a magnifier at its right end.
    RECT box = {px(12), px(kSearchY), nav.right - px(12), px(kSearchY + 32)};
    const bool focus = GetFocus() == g_search;
    {
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        fillRound(g, box, static_cast<float>(px(4)), g_pal.ctrlBg, g_pal.ctrlBorder, true);
    }
    RECT line = {box.left + px(1), box.bottom - (focus ? px(2) : 1), box.right - px(1), box.bottom};
    HBRUSH b = CreateSolidBrush(focus ? g_pal.accent : g_pal.toggleOffBorder);
    FillRect(dc, &line, b);
    DeleteObject(b);
    if (g_fIcon)
        text(dc, std::wstring(1, wchar_t(0xE721)), {box.right - px(30), box.top, box.right - px(6), box.bottom}, g_fIcon,
             g_pal.subtext, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
    // The page list is five owner-drawn buttons (buildNav / drawButton kBtnNav).
}

void paintBuffered(HWND h, void (*fn)(HDC, const RECT&)) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    RECT rc;
    GetClientRect(h, &rc);
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, std::max(1L, rc.right), std::max(1L, rc.bottom));
    HGDIOBJ old = SelectObject(mem, bmp);
    fn(mem, rc);
    BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(h, &ps);
}

// ---------------------------------------------------------------- actions
void changed() {
    if (!g_syncing) settingsChanged();
}

bool validShortcutKey(const std::wstring& k) {
    if (k.empty() || k.size() > 64) return false;
    for (wchar_t c : k)
        if (c == L' ' || c == L'\t' || c == L'\r' || c == L'\n') return false;
    return true;
}

}  // namespace

// "Nhập…" and the welcome window's "Chuyển gõ tắt từ bộ gõ khác": any shortcut file —
// VietTelex / macOS JSON or YAML, other input methods' macro files, generic text — in
// UTF-8 or UTF-16 (macro_import.h).
void importShortcutsDialog(HWND owner) {
    wchar_t file[MAX_PATH] = {};
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = owner;
    // "<name> (*.txt;…)\0*.txt;…\0*.*\0*.*\0" — built at run time for the UI language.
    std::wstring filter = std::wstring(tr(S::ImportFilterName)) + L" (*.txt;*.yml;*.yaml;*.json)";
    filter.push_back(L'\0');
    filter += L"*.txt;*.yml;*.yaml;*.json";
    filter.push_back(L'\0');
    filter += L"*.*";
    filter.push_back(L'\0');
    filter += L"*.*";
    filter.push_back(L'\0');
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (!GetOpenFileNameW(&ofn)) return;
    HANDLE f = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    std::string data;
    if (f != INVALID_HANDLE_VALUE) {
        LARGE_INTEGER size;
        if (GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart < (8 << 20)) {
            data.resize(static_cast<size_t>(size.QuadPart));
            DWORD got = 0;
            if (!ReadFile(f, &data[0], static_cast<DWORD>(data.size()), &got, nullptr)) data.clear();
            data.resize(got);
        }
        CloseHandle(f);
    }
    MacroImport m;
    if (data.empty() || !parseMacroFile(data, m)) {
        MessageBoxW(owner, tr(S::ImportFailed), tr(S::AppName), MB_ICONWARNING);
        return;
    }
    for (const auto& kv : m.entries) g_settings.shortcuts[utf8ToUtf16(kv.first)] = utf8ToUtf16(kv.second);
    settingsChanged();
    refreshSettingsWindow();
    const wchar_t* fmtName = tr(m.format == MacroFormat::Generic ? S::ImportFmtText : S::ImportFmtOther);
    wchar_t line[512];
    swprintf(line, 512, tr(S::ImportResult), static_cast<int>(m.entries.size()), fmtName);
    std::wstring msg = line;
    if (m.skipped) {
        swprintf(line, 512, tr(S::ImportSkipped), static_cast<int>(m.skipped));
        msg += L"\n\n";
        msg += line;
    }
    if (m.viqr) msg += std::wstring(L"\n\n") + tr(S::ImportViqr);
    MessageBoxW(owner, msg.c_str(), tr(S::AppName), MB_OK | (m.viqr ? MB_ICONWARNING : MB_ICONINFORMATION));
}

namespace {

void importShortcuts() { importShortcutsDialog(g_wnd); }

void exportShortcuts() {
    wchar_t file[MAX_PATH] = L"viettelex-shortcuts.yml";
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = g_wnd;
    ofn.lpstrFilter = L"YAML (*.yml)\0*.yml\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"yml";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (!GetSaveFileNameW(&ofn)) return;
    StringMap m;
    for (const auto& kv : g_settings.shortcuts) m[utf16ToUtf8(kv.first)] = utf16ToUtf8(kv.second);
    std::string y = exportShortcutsYaml(m);
    HANDLE f = CreateFileW(file, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD w = 0;
    WriteFile(f, y.data(), static_cast<DWORD>(y.size()), &w, nullptr);
    CloseHandle(f);
}

void rebuildAll();

bool nativeArm64() {
    SYSTEM_INFO si;
    GetNativeSystemInfo(&si);
    return si.wProcessorArchitecture == 12;  // PROCESSOR_ARCHITECTURE_ARM64
}

std::vector<std::string> msiRelatedProducts(const std::string& upgradeCode) {
    std::vector<std::string> out;
    const std::wstring up = widen(upgradeCode);
    wchar_t code[39];
    for (DWORD i = 0; MsiEnumRelatedProductsW(up.c_str(), 0, i, code) == ERROR_SUCCESS; ++i) out.push_back(narrow(code));
    return out;
}

// "Gỡ cài đặt VietTelex": confirm, then msiexec /x <our ProductCode found by UpgradeCode>
// (msiexec elevates itself) and quit the tray app so its files are not in use. A dev
// build (nothing installed) opens Settings > Apps instead.
void uninstallVietTelex() {
    if (MessageBoxW(g_wnd, tr(S::UninstallConfirm), tr(S::AppName), MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
        return;
    const std::string code = findInstalledProductCode(msiRelatedProducts, nativeArm64());
    if (code.empty()) {
        shellOpenForUser(g_wnd, L"ms-settings:appsfeatures");
        return;
    }
    const std::wstring params = widen(uninstallParameters(code));
    // msiexec by full path + the update watcher (--uninstall): if the UAC prompt or the MSI
    // dialog is cancelled, the watcher starts the app again instead of leaving none running.
    if (runMsiexecWithWatcher(params, true)) {
        if (g_wnd) DestroyWindow(g_wnd);
        if (g_mainWnd) PostMessageW(g_mainWnd, WM_CLOSE, 0, 0);  // tray app exits; typing is unaffected
    }
}

// Keyboard-profile icon (HKLM) — changed by the elevated helper; one UAC prompt. The
// taskbar indicator / tray icon change immediately without it.
void applyProfileIcon(const std::string& name) {
    const std::wstring exe = selfExePath();
    if (exe.empty()) return;
    const std::wstring params = L"--set-profile-icon " + widen(name);
    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof sei;
    sei.hwnd = g_wnd;
    sei.lpVerb = L"runas";
    sei.lpFile = exe.c_str();
    sei.lpParameters = params.c_str();
    sei.nShow = SW_HIDE;
    ShellExecuteExW(&sei);  // declined UAC = only the profile icon stays as it was
}

// #225 (core/raise.h): "Chạy với quyền Administrator" was clicked.
// Returns false when it cannot be turned on here (the reason was shown): the switch stays off.
bool onAdminSwitch(bool on) {
    g_revealAdmin = true;  // just used: it stays on the page even when now off (startup.h)
    // The knob already moved: the "Bật"/"Tắt" label next to it follows before any dialog
    // opens (2.0.1: "Bật" beside a switch that was off while the notice was up).
    // Turned off, the note "on, but this session runs normally" goes at once too: it stayed
    // under a switch reading "Tắt" while the consent prompt and the answer were up. (Text
    // only: the page is rebuilt after this click, its controls must not go away inside it.)
    if (g_page) {
        if (!on)
            for (Item& it : g_items)
                if (it.toggle >= 0 && kToggles[it.toggle].field == &Settings::adminAtStartup) it.descText.clear();
        InvalidateRect(g_page, nullptr, FALSE);
        UpdateWindow(g_page);
    }
    if (on) {
        if (adminBlockNow() != AdminBlock::None) {
            MessageBoxW(g_wnd, tr(S::RaiseAdminNotAdmin), tr(S::AdminAtStartup), MB_OK | MB_ICONINFORMATION);
            return false;
        }
        // One UAC consent: the elevated helper registers the task. Already elevated: no prompt.
        const bool installed = processElevated() ? adminTaskInstall() : runSelfElevated(g_wnd, L"--admin-task-install");
        // Back from the consent prompt Windows may activate the window used before Settings
        // (seen live: the answer below opened behind a terminal). Settings asked: it answers in front.
        SetForegroundWindow(g_wnd);
        if (!installed) {
            MessageBoxW(g_wnd, tr(S::RaiseAdminDeclined), tr(S::AdminAtStartup), MB_OK | MB_ICONWARNING | MB_SETFOREGROUND);
            return false;
        }
    }
    g_settings.adminAtStartup = on;
    // Off: the task goes. Removing needs the rights that created it: ask once if this process
    // lacks them.
    if (!on && !adminTaskRemove()) {
        runSelfElevated(g_wnd, L"--admin-task-remove");
        SetForegroundWindow(g_wnd);  // as above
    }
    changed();
    if (!on) {
        // Always confirmed, in the words that fit this instance (2.0.1 said nothing from a
        // normal one, while the other session's instance kept its rights).
        const bool elevated = processElevated();
        S text = S::RaiseOffNextStart;
        switch (raiseOffNote(elevated, !elevated && appInOtherSession())) {
            case RaiseOffNote::NextStart: break;
            case RaiseOffNote::Plain: text = S::RaiseOffPlain; break;
            case RaiseOffNote::PlainOtherSession: text = S::RaiseOffOtherSession; break;
        }
        MessageBoxW(g_wnd, tr(text), tr(S::AdminAtStartup), MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
        return true;
    }
    // On: run the task now and let the elevated instance take over (it waits for this one to leave).
    if (!raiseRunsTask(raiseStateNow(true, false, false, false))) return true;  // already elevated
    DWORD err = 0;
    HANDLE signal = raisedSignalCreate();
    raisedFromSettingsMark();  // the elevated instance re-opens Settings on this switch
    bool ok = adminTaskRun(err);
    // This instance leaves only when the elevated one is up in this session; else it stays.
    if (ok) {
        const HCURSOR old = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
        ok = raisedSignalWait(signal, kRaisedSignalWaitMs);
        SetCursor(old);
    } else if (signal) {
        CloseHandle(signal);
    }
    if (ok) {
        if (g_mainWnd) PostMessageW(g_mainWnd, WM_CLOSE, 0, 0);
    } else {
        const RaiseGap gap = raiseGap(true, false, appInOtherSession());
        MessageBoxW(g_wnd, tr(gap == RaiseGap::OtherSession ? S::RaiseOtherSession : S::RaiseAdminFailed),
                    tr(S::AdminAtStartup), MB_OK | MB_ICONWARNING | MB_SETFOREGROUND);
    }
    return true;
}

void onCommand(int id, int code, HWND ctl) {
    if (id >= IdIconTile && id < IdIconTile + kIconChoiceCount && code == BN_CLICKED) {
        const std::string name = iconChoiceName(static_cast<IconChoice>(id - IdIconTile));
        if (parseIconChoice(g_settings.menuIcon) != static_cast<IconChoice>(id - IdIconTile) ||
            g_settings.menuIcon != name) {
            g_settings.menuIcon = name;  // also migrates a retired value ("letter")
            changed();
            for (HWND t : g_blockButtons) InvalidateRect(t, nullptr, FALSE);
            uiaNotifySelected(ctl);
            applyProfileIcon(name);
        }
        return;
    }
    if (id >= IdToggleBase && id < IdToggleBase + kToggleCount && code == BN_CLICKED &&
        kToggles[id - IdToggleBase].field == &Settings::adminAtStartup) {
        onAdminSwitch(SendMessageW(ctl, BM_GETCHECK, 0, 0) == BST_CHECKED);
        PostMessageW(g_wnd, WM_APP + 2, 0, 0);  // rebuild: the switch shows its real state
        return;
    }
    if (id >= IdToggleBase && id < IdToggleBase + kToggleCount && code == BN_CLICKED) {
        g_settings.*kToggles[id - IdToggleBase].field = SendMessageW(ctl, BM_GETCHECK, 0, 0) == BST_CHECKED;
        changed();
        InvalidateRect(g_page, nullptr, FALSE);  // "Bật"/"Tắt" label
        // A parent switch (Tự khôi phục từ tiếng Anh, Quyết định theo ngữ cảnh, biểu tượng khay):
        // the rows right under it show/hide at once (SETTINGS-CLEANUP-SPEC §0.4, §6).
        if (affectsLayout(kToggles[id - IdToggleBase].field))
            PostMessageW(g_wnd, WM_APP + 2, 0, 0);  // rebuild outside this notification, keep scroll
        else
            refreshPickerIfStale();  // a profile switch moved: the checked picker row may change
        return;
    }
    if (id >= IdResult && id < IdResult + static_cast<int>(g_hits.size()) && code == BN_CLICKED) {
        PostMessageW(g_wnd, WM_APP + 4, static_cast<WPARAM>(id - IdResult), 0);  // the row goes away: outside its click
        return;
    }
    if (id >= IdExpanderBase && id < IdExpanderBase + static_cast<int>(Expander::Count) && code == BN_CLICKED) {
        g_expanded[id - IdExpanderBase] = !g_expanded[id - IdExpanderBase];
        PostMessageW(g_wnd, WM_APP + 2, 0, 0);  // rebuild outside this notification; focus stays on it
        return;
    }
    if (id >= IdProfileRow && id < IdProfileRow + 3 && code == BN_CLICKED) {
        onPickProfile(id - IdProfileRow);
        return;
    }
    if (id >= IdWebLink && id < IdWebLink + kWebLinkCount && code == BN_CLICKED) {
        shellOpenForUser(nullptr, webLinkUrl(id - IdWebLink));
        return;
    }
    const auto sel = [&]() { return static_cast<int>(SendMessageW(ctl, CB_GETCURSEL, 0, 0)); };
    switch (id) {
        case IdMethod:
        case IdMethod + 1:
            if (code == BN_CLICKED && g_settings.vniMode != (id == IdMethod + 1)) {
                g_settings.vniMode = id == IdMethod + 1;
                changed();
                uiaNotifySelected(ctl);
                PostMessageW(g_wnd, WM_APP + 2, 0, 0);  // its line, the Telex-only switches, the profile group
            }
            break;
        case IdComboHotkey:
            if (code == CBN_SELCHANGE && sel() >= 0 && sel() < 4) {
                g_settings.switchHotkey = kHotkeys[sel()];
                changed();
                PostMessageW(g_wnd, WM_APP + 1, 0, 0);  // the note under it depends on the choice
            }
            break;
        case IdComboLang:
            if (code == CBN_SELCHANGE) {
                g_settings.uiLanguage = sel() == 1 ? "en" : "vi";
                changed();
                setEnglish(g_settings.uiLanguage == "en");
                PostMessageW(g_wnd, WM_APP + 1, 0, 0);  // rebuild outside this notification
            }
            break;
        case IdComboAddTones:
            if (code == CBN_SELCHANGE && sel() >= 0 && sel() < static_cast<int>(kAddTonesHotkeyCount)) {
                g_settings.addTonesHotkey = kAddTonesHotkeys[sel()].id;
                changed();  // settingsChanged() re-registers the hotkey
            }
            break;
        case IdComboGameHotkey:
            if (code == CBN_SELCHANGE && sel() >= 0 && sel() < static_cast<int>(kGameModeHotkeyCount)) {
                g_settings.gameModeHotkey = kGameModeHotkeys[sel()].id;
                changed();  // settingsChanged() -> gameConfigure() re-registers the hotkey
            }
            break;
        case IdComboIndicator:
            if (code == CBN_SELCHANGE && sel() >= 0 && sel() < 3) {
                g_settings.switchIndicator = switchIndicatorName(static_cast<SwitchIndicator>(sel()));
                changed();
            }
            break;
        case IdComboHookTyping:
            if (code == CBN_SELCHANGE && sel() >= 0 && sel() < 3) {
                g_settings.hookTyping = hookTypingName(static_cast<HookTyping>(sel()));
                changed();  // settingsChanged() -> applyHookTyping, hookConfigure
            }
            break;
        case IdComboTrayStyle:
            if (code == CBN_SELCHANGE && sel() >= 0 && sel() < 2) {
                g_settings.trayIconStyle = trayStyleName(static_cast<TrayStyle>(sel()));
                changed();  // settingsChanged() -> syncTrayIcon() redraws the icon
            }
            break;
        case IdComboEncoding:
            if (code == CBN_SELCHANGE && sel() >= 0 && sel() < 2 && g_settings.outputTcvn3 != (sel() == 1)) {
                g_settings.outputTcvn3 = sel() == 1;
                changed();
                // The caption follows the choice: rebuild, the row staying where it is (the last
                // one of a long group — a rebuild from the top scrolled it out of sight).
                PostMessageW(g_wnd, WM_APP + 2, 0, 0);
            }
            break;
        case IdComboConvertFrom:
        case IdComboConvertTo:
        case IdConvertSwap: {
            // The pickers never show one encoding twice: choosing the other one's swaps them.
            // With the source "Tự nhận" the target is any of the three and there is nothing
            // to swap (core/convert_logic.h ConvertChoice; the "Đảo chiều" row is not shown).
            const ConvertChoice now = convertChoiceNow();
            ConvertChoice next = now;
            if (id == IdConvertSwap) {
                if (code != BN_CLICKED) break;
                next = swappedChoice(now);
            } else if (id == IdComboConvertFrom) {
                if (code != CBN_SELCHANGE || sel() < 0 || sel() >= kConvertSourceCount) break;
                next = withSourceIndex(now, sel());
            } else {
                if (code != CBN_SELCHANGE || sel() < 0 || sel() >= charset::kEncodingCount) break;
                next = withTargetChoice(now, kEncodingOrder[sel()]);
            }
            if (next == now) break;
            g_settings.convertFrom = convertSourceId(next);
            g_settings.convertTo = encodingId(next.dir.to);
            g_convertResult.clear();  // it was about the other direction
            changed();
            // The other picker, the captions and the "Đảo chiều" row (there only between two
            // encodings) follow.
            PostMessageW(g_wnd, WM_APP + 2, 0, 0);
            break;
        }
        case IdConvertRun:
            if (code != BN_CLICKED) break;
            g_convertResult = convertOutcomeText(convertClipboardNow());
            PostMessageW(g_wnd, WM_APP + 2, 0, 0);  // the row's caption is the result
            break;
        case IdComboConvertHotkey:
            if (code == CBN_SELCHANGE && sel() >= 0 && sel() < static_cast<int>(kConvertHotkeyCount)) {
                g_settings.convertHotkey = kConvertHotkeys[sel()].id;
                changed();  // settingsChanged() -> convertConfigure() re-registers the hotkey
            }
            break;
        case IdConflicts:
            resolveConflicts(g_wnd, g_conflicts);
            PostMessageW(g_wnd, WM_APP + 1, 0, 0);  // re-detect and redraw
            break;
        case IdScAdd: {
            std::wstring k = trim(windowText(g_edit1)), v = trim(windowText(g_edit2));
            if (!validShortcutKey(k) || v.empty()) {
                MessageBeep(MB_ICONWARNING);
                break;
            }
            g_settings.shortcuts[wu16(k)] = wu16(v);
            changed();
            fillList();
            SetWindowTextW(g_edit1, L"");
            SetWindowTextW(g_edit2, L"");
            break;
        }
        case IdScRemove: {
            int s = ListView_GetNextItem(g_list, -1, LVNI_SELECTED);
            if (s < 0) break;
            g_settings.shortcuts.erase(wu16(listText(g_list, s, 0)));
            changed();
            fillList();
            break;
        }
        case IdScImport: importShortcuts(); break;
        case IdScExport: exportShortcuts(); break;
        case IdAppAdd: {
            // A website (host or URL) instead of an executable: the row is "@host" and the
            // only mode a site takes is Off (app_policy.h website rules).
            const std::string typed = narrow(trim(windowText(g_edit1)));
            if (looksLikeHost(typed)) {
                g_settings.appModes["@" + normalizeHost(typed)] = AppMode::Off;
                changed();
                fillList();
                SetWindowTextW(g_edit1, L"");
                break;
            }
            std::string exe = normalizeExeName(typed);
            int m = static_cast<int>(SendMessageW(g_combo, CB_GETCURSEL, 0, 0));
            if (exe.empty() || exe.find('.') == std::string::npos || m < 0 || m >= kModeCount) {
                MessageBeep(MB_ICONWARNING);
                break;
            }
            g_settings.appModes[exe] = kModes[m];
            changed();
            fillList();
            SetWindowTextW(g_edit1, L"");
            break;
        }
        case IdAppRemove: {
            int s = ListView_GetNextItem(g_list, -1, LVNI_SELECTED);
            if (s < 0) break;
            g_settings.appModes.erase(narrow(listText(g_list, s, 0)));
            changed();
            fillList();
            break;
        }
        case IdCheckNow:
            startUpdateCheck(g_mainWnd, true);
            refreshUpdateCard();
            break;
        case IdStartup: {
            const bool on = SendMessageW(ctl, BM_GETCHECK, 0, 0) == BST_CHECKED;
            if (!setStartupByUser(on))
                MessageBoxW(g_wnd, tr(S::StartupFailed), tr(S::MenuAutostart), MB_OK | MB_ICONWARNING);
            PostMessageW(g_wnd, WM_APP + 2, 0, 0);  // the switch and the rows under it: Windows' real state
            break;
        }
        case IdUninstall: uninstallVietTelex(); break;
        case IdClearLearned:
            if (MessageBoxW(g_wnd, tr(S::ClearLearnedConfirm), tr(S::AppName), MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) ==
                IDYES)
                learnedClear();
            break;
        case IdPerAppWin: onPerAppSwitch(); break;
        case IdDefaultInput: onDefaultInputButton(); break;
        case IdTextPrediction: openTypingSettings(); break;  // ms-settings:typing
        case IdMixedCard:  // "Xem": never shown again
            writeFlag(L"mixedCardPending", false);
            PostMessageW(g_wnd, WM_APP + 3, 0, 0);
            break;
        default: break;
    }
}

LRESULT onNotify(NMHDR* n) {
    if (n->code == LVN_GETEMPTYMARKUP) {  // centred empty-state text
        auto* em = reinterpret_cast<NMLVEMPTYMARKUP*>(n);
        em->dwFlags = EMF_CENTERED;
        lstrcpynW(em->szMarkup, tr(n->idFrom == IdScList ? S::EmptyShortcuts : S::EmptyApps), L_MAX_URL_LENGTH);
        return TRUE;
    }
    if (n->code != LVN_ITEMCHANGED) return 0;
    auto* lv = reinterpret_cast<NMLISTVIEW*>(n);
    if (!(lv->uNewState & LVIS_SELECTED)) return 0;
    if (n->idFrom == IdScList) {
        SetWindowTextW(g_edit1, listText(g_list, lv->iItem, 0).c_str());
        SetWindowTextW(g_edit2, listText(g_list, lv->iItem, 1).c_str());
    } else if (n->idFrom == IdAppList) {
        std::wstring exe = listText(g_list, lv->iItem, 0);
        SetWindowTextW(g_edit1, exe.c_str());
        auto it = g_settings.appModes.find(narrow(exe));
        if (it != g_settings.appModes.end())
            SendMessageW(g_combo, CB_SETCURSEL, static_cast<WPARAM>(modeIndex(it->second)), 0);
    }
    return 0;
}

LRESULT colorCtl(HDC dc, bool ctrl) {
    SetTextColor(dc, g_pal.text);
    SetBkColor(dc, ctrl ? g_pal.ctrlBg : g_pal.card);
    return reinterpret_cast<LRESULT>(ctrl ? g_brCtrl : g_brCard);
}

LRESULT CALLBACK pageProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_GETOBJECT: noteA11yClient(lp); break;
        case WM_COMMAND: onCommand(LOWORD(wp), HIWORD(wp), reinterpret_cast<HWND>(lp)); return 0;
        case WM_NOTIFY: return onNotify(reinterpret_cast<NMHDR*>(lp));
        case WM_DRAWITEM:
            if (reinterpret_cast<DRAWITEMSTRUCT*>(lp)->CtlType == ODT_BUTTON) {
                drawButton(reinterpret_cast<DRAWITEMSTRUCT*>(lp));
                return TRUE;
            }
            break;
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX: return colorCtl(reinterpret_cast<HDC>(wp), true);
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: return colorCtl(reinterpret_cast<HDC>(wp), false);
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: paintBuffered(h, paintPage); return 0;
        case WM_SIZE:
            if (!g_items.empty()) {
                layout();
                placeControls();
                updateScrollbar();
            }
            return 0;
        case WM_MOUSEWHEEL:
            scrollTo(g_scroll - GET_WHEEL_DELTA_WPARAM(wp) * px(48) / WHEEL_DELTA);
            return 0;
        case WM_VSCROLL: {
            SCROLLINFO si = {};
            si.cbSize = sizeof si;
            si.fMask = SIF_ALL;
            GetScrollInfo(h, SB_VERT, &si);
            int pos = g_scroll;
            switch (LOWORD(wp)) {
                case SB_LINEUP: pos -= px(40); break;
                case SB_LINEDOWN: pos += px(40); break;
                case SB_PAGEUP: pos -= static_cast<int>(si.nPage); break;
                case SB_PAGEDOWN: pos += static_cast<int>(si.nPage); break;
                case SB_THUMBTRACK:
                case SB_THUMBPOSITION: pos = si.nTrackPos; break;
                default: break;
            }
            scrollTo(pos);
            return 0;
        }
        default: break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

constexpr UINT_PTR kMarkTimer = 1;
void jumpTo(const PageRow& target);

void selectTab(int i) {
    if (i < 0 || i >= kPageCount) return;
    if (searching()) {  // leaving the results: the box is empty again
        g_query.clear();
        if (g_search) SetWindowTextW(g_search, L"");
    }
    g_tab = i;
    for (int n = 0; n < kPageCount; ++n) {
        if (!g_nav[n]) continue;
        // One Tab stop for the whole list (the selected page); arrows move inside it.
        const LONG_PTR st = GetWindowLongPtrW(g_nav[n], GWL_STYLE);
        SetWindowLongPtrW(g_nav[n], GWL_STYLE, n == g_tab ? (st | WS_TABSTOP) : (st & ~static_cast<LONG_PTR>(WS_TABSTOP)));
        InvalidateRect(g_nav[n], nullptr, FALSE);
    }
    buildPage();
}

// The navigation column: one owner-drawn button per page, before the page in Tab order.
void buildNav() {
    for (HWND& b : g_nav) {
        if (b) DestroyWindow(b);
        b = nullptr;
    }
    // The search box is made anew too (font, theme, language): what was typed and the caret stay.
    const bool hadFocus = g_search && GetFocus() == g_search;
    DWORD selA = 0, selB = 0;
    if (g_search) {
        SendMessageW(g_search, EM_GETSEL, reinterpret_cast<WPARAM>(&selA), reinterpret_cast<LPARAM>(&selB));
        uiaClearAnnotation(g_search);
        HWND old = g_search;
        g_search = nullptr;  // its last messages are not a new query
        DestroyWindow(old);
    }
    g_a11yNav.clear();
    g_hoverNav = -1;
    for (int i = 0; i < kPageCount; ++i) {
        HWND b = CreateWindowExW(0, L"BUTTON", tr(kPageTitles[i]),
                                 WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | (i == g_tab ? WS_TABSTOP : 0), px(8),
                                 px(kNavY) + i * px(40), px(kNavW - 16), px(36), g_wnd,
                                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(IdNav + i)), g_inst, nullptr);
        if (!b) continue;
        SetWindowLongPtrW(b, GWLP_USERDATA, kBtnNav);
        SetWindowSubclass(b, buttonSubclass, 1, 0);
        g_nav[i] = b;
        describeCtl(b, Element::NavItem, tr(kPageTitles[i]), L"", L"", i + 1, kPageCount);
    }
    // Z-order = Tab order: the list first (in page order), then the page.
    for (int i = kPageCount - 1; i >= 0; --i)
        if (g_nav[i]) SetWindowPos(g_nav[i], HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    HWND e = CreateWindowExW(0, L"EDIT", g_query.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, px(22),
                             px(kSearchY + 6), px(kNavW - 22 - 44), px(20), g_wnd,
                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(IdSearch)), g_inst, nullptr);
    if (!e) return;
    SendMessageW(e, WM_SETFONT, reinterpret_cast<WPARAM>(g_fBody), FALSE);
    SendMessageW(e, EM_LIMITTEXT, 60, 0);
    applyControlTheme(e, L"DarkMode_CFD");
    SetWindowSubclass(e, editSubclass, 1, reinterpret_cast<DWORD_PTR>(tr(S::SearchHint)));
    SetWindowPos(e, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    describeCtl(e, Element::TextField, tr(S::SearchHint));
    g_search = e;
    if (hadFocus) {
        SetFocus(e);
        SendMessageW(e, EM_SETSEL, selA, selB);
    }
}

// Text changed in the search box: results while there is any, else the page it was on.
void onSearchText() {
    const std::wstring q = trim(windowText(g_search));
    if (q == g_query) return;
    const bool was = searching();
    g_query = q;
    // The next letter often changes nothing: the same results stay as they are.
    if (was && searching()) {
        const std::vector<SearchHit> now = searchSettings(g_query, pageContext());
        if (!now.empty() && now.size() == g_hits.size() &&
            std::equal(now.begin(), now.end(), g_hits.begin(),
                       [](const SearchHit& a, const SearchHit& b) { return sameRow(a.row, b.row); }))
            return;
    }
    g_hits.clear();
    for (HWND b : g_nav)
        if (b) InvalidateRect(b, nullptr, FALSE);  // no page is selected meanwhile
    buildPage();
    UpdateWindow(g_page);
}

// The window's outer size for a 920×660-DIP client at `dpi`.
SIZE outerSize(UINT dpi) {
    RECT r = {0, 0, MulDiv(kWinW, static_cast<int>(dpi), 96), MulDiv(kWinH, static_cast<int>(dpi), 96)};
    AdjustWindowRectExForDpi(&r, kWndStyle, FALSE, WS_EX_CONTROLPARENT, dpi);
    return {r.right - r.left, r.bottom - r.top};
}

// Put the window at (x, y) with its full size for `dpi`, then move / shrink it into the
// work area of the nearest monitor (settings_look.h fitToWorkArea): never under the
// taskbar, never larger than the screen (the page scrolls), never on a monitor that is gone.
void fitWindow(HWND h, int x, int y, UINT dpi) {
    const SIZE sz = outerSize(dpi);
    RECT want = {x, y, x + sz.cx, y + sz.cy};
    MONITORINFO mi = {};
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoW(MonitorFromRect(&want, MONITOR_DEFAULTTONEAREST), &mi)) return;
    const PlaceRect work = {mi.rcWork.left, mi.rcWork.top, mi.rcWork.right, mi.rcWork.bottom};
    const PlaceRect f = fitToWorkArea({want.left, want.top, want.right, want.bottom}, work);
    SetWindowPos(h, nullptr, f.left, f.top, f.width(), f.height(), SWP_NOZORDER | SWP_NOACTIVATE);
}

// Theme / colour changes arrive in bursts (a contrast theme sends several): one rebuild.
bool g_rebuildPending = false;
void scheduleRebuild() {
    if (g_rebuildPending || !g_wnd) return;
    g_rebuildPending = true;
    PostMessageW(g_wnd, WM_APP + 1, 0, 0);
}

void applyWindowTheme() {
    BOOL dark = g_dark ? TRUE : FALSE;
    allowDark(g_wnd);
    // DWMWA_USE_IMMERSIVE_DARK_MODE is 20 from Windows 10 20H1; 1809-1909 used 19.
    if (FAILED(DwmSetWindowAttribute(g_wnd, 20, &dark, sizeof dark)))
        DwmSetWindowAttribute(g_wnd, 19, &dark, sizeof dark);
    // Windows 10 only repaints the caption with the new colour after a frame change.
    SetWindowPos(g_wnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    if (g_win11) {
        int corner = 2;  // DWMWCP_ROUND
        DwmSetWindowAttribute(g_wnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner, sizeof corner);
        int backdrop = 2;  // DWMSBT_MAINWINDOW (Mica), Win11 22H2+; ignored where unsupported
        DwmSetWindowAttribute(g_wnd, 38 /* DWMWA_SYSTEMBACKDROP_TYPE */, &backdrop, sizeof backdrop);
    }
    SetWindowTheme(g_page, g_dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);  // scrollbar
}

std::wstring windowTitle() {
    std::wstring title = std::wstring(L"VietTelex — ") + tr(S::MenuSettings);
    if (title.back() == L'…') title.pop_back();
    return title;
}

void rebuildAll() {
    g_marked = false;
    SetWindowTextW(g_wnd, windowTitle().c_str());  // the language may have changed
    g_dpi = GetDpiForWindow(g_wnd);
    makePalette();
    makeFonts();
    makeBrushes();
    applyWindowTheme();
    if (g_appIcon) DestroyIcon(g_appIcon);
    if (g_bigIcon) DestroyIcon(g_bigIcon);
    g_appIcon = static_cast<HICON>(LoadImageW(g_inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, px(32), px(32), 0));
    g_bigIcon = static_cast<HICON>(LoadImageW(g_inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, px(kAboutIcon), px(kAboutIcon), 0));
    RECT rc;
    GetClientRect(g_wnd, &rc);
    MoveWindow(g_page, px(kNavW), 0, rc.right - px(kNavW), rc.bottom, FALSE);
    buildNav();
    buildPage();
    InvalidateRect(g_wnd, nullptr, TRUE);
}

LRESULT CALLBACK wndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE:
            g_wnd = h;
            g_page = CreateWindowExW(WS_EX_CONTROLPARENT, kPageClass, L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL |
                                                                             WS_CLIPCHILDREN,
                                     0, 0, 10, 10, h, nullptr, g_inst, nullptr);
            rebuildAll();
            return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: paintBuffered(h, paintNav); return 0;
        case WM_GETOBJECT: noteA11yClient(lp); break;
        case WM_DRAWITEM:
            if (reinterpret_cast<DRAWITEMSTRUCT*>(lp)->CtlType == ODT_BUTTON) {
                drawButton(reinterpret_cast<DRAWITEMSTRUCT*>(lp));
                return TRUE;
            }
            break;
        case WM_COMMAND:  // a navigation button (click, Space, Enter, a screen reader's "select")
            if (LOWORD(wp) >= IdNav && LOWORD(wp) < IdNav + kPageCount && HIWORD(wp) == BN_CLICKED) {
                if (LOWORD(wp) - IdNav != g_tab || searching()) selectTab(LOWORD(wp) - IdNav);
                return 0;
            }
            if (LOWORD(wp) == IdSearch && HIWORD(wp) == EN_CHANGE && g_search) {
                onSearchText();
                return 0;
            }
            break;
        case WM_CTLCOLOREDIT: return colorCtl(reinterpret_cast<HDC>(wp), true);  // the search box
        case WM_SIZE:  // fitted into the work area (fitWindow): the page takes what is left
            if (g_page && wp != SIZE_MINIMIZED)
                MoveWindow(g_page, px(kNavW), 0, LOWORD(lp) - px(kNavW), HIWORD(lp), TRUE);
            return 0;
        case WM_MOUSEWHEEL:
            // The wheel goes to the FOCUS window when "scroll inactive windows when hovering"
            // is off — this window itself after a click on an empty area, where it did
            // nothing (DefWindowProc passes it to the parent: none). The page scrolls.
            if (g_page) SendMessageW(g_page, WM_MOUSEWHEEL, wp, lp);
            return 0;
        case WM_KEYDOWN:
            if (wp == VK_TAB && GetKeyState(VK_CONTROL) < 0) {  // Ctrl+(Shift+)Tab switches pages
                selectTab((g_tab + (GetKeyState(VK_SHIFT) < 0 ? kPageCount - 1 : 1)) % kPageCount);
                // The page's controls are new: the focus goes to the page's entry in the list.
                if (g_nav[g_tab]) SetFocus(g_nav[g_tab]);
                return 0;
            }
            break;
        case WM_DPICHANGED: {
            // Windows suggests the old size scaled; the window takes its full size for the
            // new DPI again, fitted to the new monitor's work area.
            auto* r = reinterpret_cast<RECT*>(lp);
            fitWindow(h, r->left, r->top, HIWORD(wp));
            rebuildAll();
            return 0;
        }
        case WM_DISPLAYCHANGE: {  // resolution / monitor layout changed: stay on a screen
            RECT r;
            if (GetWindowRect(h, &r) && !IsIconic(h)) fitWindow(h, r.left, r.top, GetDpiForWindow(h));
            break;
        }
        case WM_SETTINGCHANGE:
            if (lp && lstrcmpW(reinterpret_cast<LPCWSTR>(lp), L"ImmersiveColorSet") == 0) scheduleRebuild();
            if (wp == SPI_SETHIGHCONTRAST) scheduleRebuild();
            if (wp == SPI_SETWORKAREA && !IsIconic(h)) {  // taskbar moved / resized
                RECT r;
                if (GetWindowRect(h, &r)) fitWindow(h, r.left, r.top, GetDpiForWindow(h));
            }
            break;
        // A contrast theme was turned on / off / changed: repaint with the new system colours.
        case WM_SYSCOLORCHANGE:
        case WM_THEMECHANGED: scheduleRebuild(); break;
        case WM_DWMCOLORIZATIONCOLORCHANGED: scheduleRebuild(); break;
        case WM_APP + 1:
            g_rebuildPending = false;
            rebuildAll();
            return 0;
        case WM_APP + 2: {  // rebuild this page, same scroll position and keyboard focus
            const int keep = g_scroll;
            HWND f = GetFocus();
            const int focusId = f && GetParent(f) == g_page ? GetDlgCtrlID(f) : 0;
            buildPage();
            scrollTo(keep);
            if (focusId)
                if (HWND again = GetDlgItem(g_page, focusId)) SetFocus(again);
            return 0;
        }
        case WM_APP + 3:  // the upgrade card was dismissed: rebuild and bring "Bạn thường gõ thế nào?" up
            buildPage();
            for (const Item& it : g_items)
                if (it.kind == ItemKind::Section && it.title == S::ProfileTitle) {
                    scrollTo(it.rc.top - px(16));
                    break;
                }
            return 0;
        case WM_APP + 4:  // a search result was chosen
            if (wp < g_hits.size()) {
                const PageRow to = g_hits[wp].row;
                jumpTo(to);
            }
            return 0;
        case WM_SETFOCUS:  // back in this window: the keyboard continues where it was (as a dialog does)
            if (g_lastFocus && !IsIconic(h) && IsChild(h, g_lastFocus) && IsWindowEnabled(g_lastFocus)) {
                SetFocus(g_lastFocus);
                return 0;
            }
            break;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) {
                HWND f = GetFocus();
                g_lastFocus = f && IsChild(h, f) ? f : nullptr;
            }
            // Back from Windows Settings (or Task Manager): show Windows' values as they are now.
            if (LOWORD(wp) != WA_INACTIVE && !searching() &&
                ((g_tab == static_cast<int>(SettingsPage::Suggestions) && readSystemTextPrediction() != g_shownTextPrediction) ||
                 (g_tab == static_cast<int>(SettingsPage::Typing) && readPerAppInput() != g_shownPerApp) ||
                 (g_tab == static_cast<int>(SettingsPage::General) && startupNow() != g_shownStartup)))
                PostMessageW(h, WM_APP + 2, 0, 0);
            break;
        case WM_TIMER:
            if (wp == kMarkTimer) {  // the bar beside the setting a jump went to
                KillTimer(h, kMarkTimer);
                g_marked = false;
                if (g_page) RedrawWindow(g_page, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
                return 0;
            }
            break;
        case WM_CLOSE: DestroyWindow(h); return 0;
        case WM_DESTROY:
            g_wnd = g_page = nullptr;
            g_search = nullptr;
            g_query.clear();
            std::vector<SearchHit>().swap(g_hits);
            g_tips = nullptr;  // owned by this window: gone with it
            g_marked = g_revealAdmin = false;
            g_convertResult.clear();
            g_titleText = nullptr;
            g_lastFocus = nullptr;
            g_rebuildPending = false;
            for (HWND& b : g_nav) b = nullptr;
            g_a11yPage.clear();
            g_a11yNav.clear();
            g_linkButtons.clear();
            g_items.clear();
            g_list = g_edit1 = g_edit2 = g_combo = nullptr;
            g_blockButtons.clear();
            std::vector<Item>().swap(g_items);  // give the page's memory back, not just its size
            return 0;
        case WM_NCDESTROY:  // every child is gone: nothing paints with GDI+ any more
            if (g_gdiplusToken) Gdiplus::GdiplusShutdown(g_gdiplusToken);
            g_gdiplusToken = 0;
            uiaShutdown();
            requestIdleTrim();
            break;
        default: break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void registerClasses() {
    if (!g_gdiplusToken) {
        Gdiplus::GdiplusStartupInput in;
        if (Gdiplus::GdiplusStartup(&g_gdiplusToken, &in, nullptr) != Gdiplus::Ok) g_gdiplusToken = 0;
    }
    static bool done = false;
    if (done) return;
    done = true;
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = g_inst;
    wc.hIcon = LoadIconW(g_inst, MAKEINTRESOURCEW(IDI_APP));
    wc.hIconSm = static_cast<HICON>(LoadImageW(g_inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                               GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kWndClass;
    RegisterClassExW(&wc);
    wc.lpfnWndProc = pageProc;
    wc.hIcon = wc.hIconSm = nullptr;
    wc.lpszClassName = kPageClass;
    RegisterClassExW(&wc);
    wc.lpfnWndProc = toggleProc;
    wc.lpszClassName = kToggleClass;
    RegisterClassExW(&wc);
    wc.lpfnWndProc = textProc;
    wc.lpszClassName = kTextClass;
    RegisterClassExW(&wc);
}

// Opens `target` (or the row that brings it back, placeOf): its page, its expander, scrolled
// into view, the keyboard on it.
void jumpTo(const PageRow& target) {
    if (!g_wnd) return;
    if (target.kind == RowKind::Toggle && target.field == &Settings::adminAtStartup) g_revealAdmin = true;
    const RowPlace at = placeOf(target, g_settings, pageContext());
    if (at.page == SettingsPage::Count) return;
    if (at.row.expander >= 0) g_expanded[at.row.expander] = true;
    selectTab(static_cast<int>(at.page));
    const Item* found = nullptr;
    for (const Item& it : g_items)
        if (sameRow(it.row, at.row) && (!found || it.ctlId - IdProfileRow == g_shownPickerRow)) found = &it;
    if (!found) return;
    RECT view;
    GetClientRect(g_page, &view);
    if (found->rc.bottom > view.bottom - px(24)) scrollTo(found->rc.top - view.bottom / 3);
    g_markRow = at.row;
    g_marked = true;
    SetTimer(g_wnd, kMarkTimer, 2000, nullptr);
    RedrawWindow(g_page, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
    HWND focus = found->kind == ItemKind::Block        ? g_list
                 : found->kind == ItemKind::IconPicker && !g_blockButtons.empty() ? g_blockButtons[0]
                 : found->ctl == Ctl::Segment && g_settings.vniMode               ? found->hwnd2
                                                                                  : found->hwnd;
    if (focus) SetFocus(focus);
}

}  // namespace

bool systemUsesDarkApps() { return readDark(); }

void showSettings(Tab tab) {
    registerClasses();
    if (g_wnd) {
        selectTab(static_cast<int>(tab));
        ShowWindow(g_wnd, SW_SHOWNORMAL);
        SetForegroundWindow(g_wnd);
        return;
    }
    g_tab = static_cast<int>(tab);
    g_win11 = isWin11();
    const SIZE sz = outerSize(GetDpiForSystem());
    HWND w = CreateWindowExW(WS_EX_CONTROLPARENT, kWndClass, windowTitle().c_str(), kWndStyle, CW_USEDEFAULT, CW_USEDEFAULT,
                             sz.cx, sz.cy, nullptr, nullptr, g_inst, nullptr);
    if (!w) return;
    // Where Windows put it (its cascade position, on the monitor it chose), at that
    // monitor's DPI, inside that monitor's work area — a 1280×720 screen is shorter than
    // the window.
    RECT at;
    if (GetWindowRect(w, &at)) fitWindow(w, at.left, at.top, GetDpiForWindow(w));
    ShowWindow(w, SW_SHOWNORMAL);
    SetForegroundWindow(w);
}

void showSettingsAdminSwitch() {
    showSettings(Tab::About);
    jumpTo({RowKind::Toggle, 0, &Settings::adminAtStartup, 0, false, -1});
}

void refreshUpdateCard() {
    if (!g_page || searching() || g_tab != static_cast<int>(SettingsPage::General)) return;
    for (const Item& it : g_items) {
        if (it.kind != ItemKind::About) continue;
        for (A11yInfo& i : g_a11yPage)
            if (i.h == it.text) i.title = aboutSpoken();
        SetWindowTextW(it.text, aboutSpoken().c_str());
        RECT r = it.rc;
        OffsetRect(&r, 0, -g_scroll);
        InvalidateRect(g_page, &r, FALSE);
    }
}

void setUpdateNote(UpdateNote note, const std::wstring& version) {
    g_updateNote = note;
    g_updateVersion = version;
    refreshUpdateCard();
}

HWND settingsWindow() { return g_wnd; }

void refreshSettingsWindow() {
    sync();
    if (g_wnd && !searching() && g_tab == static_cast<int>(SettingsPage::General) && startupNow() != g_shownStartup)
        PostMessageW(g_wnd, WM_APP + 2, 0, 0);  // the portable tray menu has the same switch
    refreshPickerIfStale();  // e.g. the welcome window just applied a profile
}

bool settingsWindowOpen() { return g_wnd != nullptr; }

namespace {

// The control of the page that holds `h` (itself, or the page's child it belongs to:
// a list view's header or label edit), nullptr when `h` is not on the page.
HWND pageChildOf(HWND h) {
    while (h && h != g_page) {
        HWND parent = GetParent(h);
        if (parent == g_page) return h;
        h = parent;
    }
    return nullptr;
}

ScrollFocus scrollFocusOf(HWND focus) {
    if (focus && focus == g_search) return ScrollFocus::Owner;  // Home / End move its caret
    // A navigation button: arrows change the page (dialogMessage), they do not scroll.
    if (focus && focus != g_page && GetParent(focus) == g_wnd) return ScrollFocus::Button;
    HWND ctl = pageChildOf(focus);
    if (!ctl) return ScrollFocus::None;  // the page, the window, nothing
    if (focus != ctl) return ScrollFocus::Owner;  // inside a list view (header, label edit)
    wchar_t cls[32] = {};
    GetClassNameW(ctl, cls, 32);
    if (lstrcmpiW(cls, L"Button") == 0 || lstrcmpiW(cls, kToggleClass) == 0) return ScrollFocus::Button;
    return ScrollFocus::Owner;  // Edit, ComboBox, SysListView32, anything else: its keys
}

ScrollKey scrollKeyOf(WPARAM vk) {
    switch (vk) {
        case VK_PRIOR: return ScrollKey::PageUp;
        case VK_NEXT: return ScrollKey::PageDown;
        case VK_HOME: return ScrollKey::Home;
        case VK_END: return ScrollKey::End;
        case VK_UP: return ScrollKey::Up;
        case VK_DOWN: return ScrollKey::Down;
        default: return ScrollKey::Other;
    }
}

// Page Up / Down, Home / End (and arrows with no control focused) scroll the page.
bool keyScrollsPage(const MSG* msg) {
    if (msg->message != WM_KEYDOWN || !g_page) return false;
    if (msg->hwnd != g_wnd && !IsChild(g_wnd, msg->hwnd)) return false;  // another window of the app
    const ScrollKey key = scrollKeyOf(msg->wParam);
    if (key == ScrollKey::Other) return false;
    RECT rc;
    GetClientRect(g_page, &rc);
    const int pos = keyScroll(key, GetKeyState(VK_CONTROL) < 0, GetKeyState(VK_SHIFT) < 0 || GetKeyState(VK_MENU) < 0,
                              scrollFocusOf(GetFocus()), g_scroll, static_cast<int>(rc.bottom), g_contentH, px(40));
    if (pos == kNoScroll) return false;
    scrollTo(pos);
    return true;
}

// Keyboard focus moved to a control of the page (Tab, arrows, a mnemonic): scroll its card
// (or the control itself) into view.
void revealFocus() {
    HWND ctl = pageChildOf(GetFocus());
    if (!ctl) return;
    RECT r = {0, 0, 0, 0};
    bool found = false;
    for (const Item& it : g_items)
        if (it.hwnd == ctl && it.rc.bottom > it.rc.top) {
            r = it.rc;
            found = true;
            break;
        }
    if (!found) {
        GetWindowRect(ctl, &r);
        MapWindowPoints(nullptr, g_page, reinterpret_cast<POINT*>(&r), 2);
        OffsetRect(&r, 0, g_scroll);
    }
    RECT view;
    GetClientRect(g_page, &view);
    scrollTo(revealScroll(r.top, r.bottom, g_scroll, static_cast<int>(view.bottom), g_contentH, px(8)));
}

// A switch or one of the owner-drawn buttons (page or navigation column).
bool isPressable(HWND h) {
    if (!h || (GetParent(h) != g_page && GetParent(h) != g_wnd) || h == g_page) return false;
    wchar_t cls[32] = {};
    GetClassNameW(h, cls, 32);
    return lstrcmpiW(cls, L"Button") == 0 || lstrcmpiW(cls, kToggleClass) == 0;
}

// Ctrl+Tab, Enter and arrows on a switch / button, then the dialog manager (Tab, Space).
bool dialogMessage(MSG* msg) {
    if (msg->message == WM_KEYDOWN && msg->wParam == VK_TAB && GetKeyState(VK_CONTROL) < 0) {
        SendMessageW(g_wnd, WM_KEYDOWN, msg->wParam, msg->lParam);
        return true;
    }
    if (msg->message == WM_KEYDOWN && msg->wParam == 'F' && GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0 &&
        g_search) {  // Ctrl+F: the search box
        SetFocus(g_search);
        SendMessageW(g_search, EM_SETSEL, 0, -1);
        return true;
    }
    if (msg->message == WM_KEYDOWN && g_search && msg->hwnd == g_search) {
        HWND firstHit = searching() && !g_hits.empty() ? GetDlgItem(g_page, IdResult) : nullptr;
        switch (msg->wParam) {
            case VK_RETURN:  // the first result
                if (firstHit) PostMessageW(g_wnd, WM_APP + 4, 0, 0);
                return true;
            case VK_DOWN:
                if (firstHit) SetFocus(firstHit);
                return true;
            case VK_ESCAPE: SetWindowTextW(g_search, L""); return true;  // back to the page (EN_CHANGE)
            default: break;
        }
    }
    if (msg->message == WM_KEYDOWN && msg->wParam == VK_UP && g_search && searching() &&
        GetDlgCtrlID(msg->hwnd) == IdResult && GetParent(msg->hwnd) == g_page) {
        SetFocus(g_search);  // up from the first result: the box
        return true;
    }
    if (msg->message == WM_KEYDOWN && isPressable(msg->hwnd) && GetKeyState(VK_CONTROL) >= 0 &&
        GetKeyState(VK_MENU) >= 0 && GetKeyState(VK_SHIFT) >= 0) {
        // Enter presses what Space presses: every switch and button (the dialog manager
        // would send it to a default button the window does not have). Not on auto-repeat.
        if (msg->wParam == VK_RETURN) {
            if (!(msg->lParam & (1 << 30))) SendMessageW(msg->hwnd, kMsgA11yPress, 0, 0);
            return true;
        }
        const bool back = msg->wParam == VK_UP || msg->wParam == VK_LEFT;
        if (back || msg->wParam == VK_DOWN || msg->wParam == VK_RIGHT) {
            if (GetParent(msg->hwnd) == g_wnd) {
                // Navigation column: arrows choose the previous / next page, focus follows.
                const int i = g_tab + (back ? -1 : 1);
                if (i >= 0 && i < kPageCount) {
                    selectTab(i);
                    if (g_nav[i]) SetFocus(g_nav[i]);
                }
            } else if (HWND next = GetNextDlgTabItem(g_wnd, msg->hwnd, back ? TRUE : FALSE)) {
                // On the page: to the previous / next control (a row of tiles, a column of
                // profile rows, switch to switch). Nothing is chosen by moving.
                SetFocus(next);
            }
            return true;
        }
    }
    return IsDialogMessageW(g_wnd, msg);
}

}  // namespace

bool settingsDialogMessage(MSG* msg) {
    if (!g_wnd) return false;
    // The keyboard is in use in this window: focus rings show from now on (they stay hidden
    // while only the mouse is used — WM_UPDATEUISTATE reaches every control).
    if (msg->message == WM_KEYDOWN && (msg->hwnd == g_wnd || IsChild(g_wnd, msg->hwnd)) &&
        (msg->wParam == VK_TAB || (msg->wParam >= VK_LEFT && msg->wParam <= VK_DOWN)) &&
        (SendMessageW(g_wnd, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS))
        SendMessageW(g_wnd, WM_CHANGEUISTATE, MAKEWPARAM(UIS_CLEAR, UISF_HIDEFOCUS), 0);
    if (keyScrollsPage(msg)) return true;
    // Whatever moves the focus inside the window (Tab, arrows, Alt+letter): bring the newly
    // focused control into view once the dialog manager is done.
    if ((msg->message == WM_KEYDOWN || msg->message == WM_SYSKEYDOWN || msg->message == WM_SYSCHAR) &&
        (msg->hwnd == g_wnd || IsChild(g_wnd, msg->hwnd)) &&
        !(msg->wParam == VK_TAB && GetKeyState(VK_CONTROL) < 0)) {  // Ctrl+Tab: another page
        HWND before = GetFocus();
        const bool handled = dialogMessage(msg);
        if (GetFocus() != before) revealFocus();
        return handled;
    }
    return dialogMessage(msg);
}

}  // namespace vtx::app
