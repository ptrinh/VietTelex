// welcome.cpp — first-run window (app/core/onboarding.h decideWelcome), one page
// (docs/WINDOWS-APP-FEEL-SPEC.md §4):
//
//   Đã sẵn sàng — gõ thử ở đây
//   [ a box typed through VietTelex itself ]
//   Đổi Việt/Anh: Ctrl+Shift hoặc bấm biểu tượng V/E ở khay.
//   (only when found) one line + "Xử lý…"  — the existing conflict dialog (conflicts.h)
//   (only when found) one line + "Gỡ"      — removes Windows' built-in Vietnamese keyboard
//                                            from the user's list, VietTelex made default
//   [Mở Cài đặt…]                [Bắt đầu gõ]
//
// Everything else (typing method, switch key, mixed-typing profile, tray) keeps its
// default and lives in Settings. The keyboard itself was already added and made the default
// by main.cpp (app_feel.h planKeyboardAtStart) before this window opens — but NOT reliably
// selected: with an English keyboard current, Windows only marks the profile there
// (input_switch.h sessionSelectFlags), and no window of ours existed yet. Installed 2.0.7,
// first start: the taskbar stayed ENG and the try box took "tieengs vieetj" raw until
// Win+Space. So this window selects VietTelex itself once it is in front (selectStep:
// mark the profile, request the Vietnamese input language in the try box, check that the
// text service is active here), and when Windows does not follow it says so in a row of
// its own with a "Chọn VietTelex" button (input_switch.h welcomeSelectStep).
//   (only when needed) one line + "Chọn VietTelex" — the keyboard is not VietTelex yet
// Portable: the box is typed by the portable hook (it watches our own windows too).
// Shown once per user.
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>

#include <string>
#include <vector>

#include "raise_win.h"
#include "app.h"
#include "app_feel.h"
#include "conflicts.h"
#include "onboarding.h"
#include "foreground.h"
#include "app_policy.h"
#include "input_switch.h"
#include "registration.h"
#include "res/icon_ids.h"
#include "settings_store.h"
#include "strings.h"
#include "tip_control.h"

namespace vtx::app {

namespace {

constexpr wchar_t kWelcomeClass[] = L"VietTelexWelcome";
enum : int {
    IdTryEdit = 100,
    IdResolve,
    IdSettings,
    IdRemoveBuiltIn,
    IdRemoveText,
    IdSelectNow,
    IdSelectText,
};
constexpr UINT kMsgSelect = WM_APP + 1;  // the window is in front: select VietTelex here
constexpr UINT_PTR kSelectTimer = 1;     // a request was made: check it
constexpr UINT_PTR kWatchTimer = 2;      // the "not VietTelex yet" row is up: the user's own Win+Space
constexpr UINT kWatchMs = 1000;

HWND g_wnd = nullptr;
HFONT g_font = nullptr, g_title = nullptr;
UINT g_dpi = 96;
std::vector<FoundConflict> g_found;
// The keyboard row: none (VietTelex was selected, or not known yet), "not VietTelex yet" +
// button, or "selected" (the row stays where it was, its button off).
enum class SelectRow { None, Ask, Done };
SelectRow g_selectRow = SelectRow::None;
bool g_selectStarted = false;
int g_selectRequests = 0;
bool g_rebuilding = false;  // the controls are being replaced: the focus is set at the end

int px(int v) { return MulDiv(v, static_cast<int>(g_dpi), 96); }

HWND add(const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id = 0,
         HFONT font = nullptr) {
    HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, px(x), px(y), px(w), px(h), g_wnd,
                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g_inst, nullptr);
    SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(font ? font : g_font), TRUE);
    return c;
}

void finish() { DestroyWindow(g_wnd); }

// Client size (DIP) -> window size, centred on the work area; `keepPlace` = only the size
// changes (a row was added while the window is open).
void fitWindow(int W, int H, bool keepPlace) {
    RECT r = {0, 0, px(W), px(H)};
    const DWORD style = static_cast<DWORD>(GetWindowLongPtrW(g_wnd, GWL_STYLE));
    AdjustWindowRectExForDpi(&r, style, FALSE, WS_EX_CONTROLPARENT, g_dpi);
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    const int w = r.right - r.left, h = r.bottom - r.top;
    SetWindowPos(g_wnd, nullptr, wa.left + (wa.right - wa.left - w) / 2, wa.top + (wa.bottom - wa.top - h) / 2, w, h,
                 SWP_NOZORDER | SWP_NOACTIVATE | (keepPlace ? SWP_NOMOVE : 0));
}

void makeFonts() {
    NONCLIENTMETRICSW ncm = {};
    ncm.cbSize = sizeof ncm;
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0, g_dpi);
    g_font = CreateFontIndirectW(&ncm.lfMessageFont);
    LOGFONTW lf = ncm.lfMessageFont;
    lf.lfHeight = -px(20);
    lf.lfWeight = FW_SEMIBOLD;
    g_title = CreateFontIndirectW(&lf);
}

void build(bool keepPlace = false) {
    const int W = 480;  // client width (DIP)
    int y = 20;
    add(L"STATIC", tr(S::ReadyTitle), SS_LEFT, 24, y, W - 48, 30, 0, g_title);
    y += 40;
    // ES_WANTRETURN: Enter types a new line instead of pressing a button.
    add(L"EDIT", L"", ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_BORDER | WS_TABSTOP | WS_GROUP | WS_VSCROLL,
        24, y, W - 48, 72, IdTryEdit);
    y += 82;
    add(L"STATIC", tr(S::ReadySwitchLine), SS_LEFT, 24, y, W - 48, 40);
    y += 44;
    if (portableMode()) {
        add(L"STATIC", tr(S::ReadyPortableNote), SS_LEFT, 24, y, W - 48, 36);
        y += 40;
    } else if (hookTyping()) {  // core/hook_mode.h
        add(L"STATIC", tr(S::ReadyHookNote), SS_LEFT, 24, y, W - 48, 36);
        y += 40;
    }
    // Windows did not switch to VietTelex (selectStep): say so, with the action.
    if (g_selectRow != SelectRow::None) {
        add(L"STATIC", tr(g_selectRow == SelectRow::Ask ? S::WelcomeSelectAsk : S::WelcomeSelectDone), SS_LEFT, 24, y,
            W - 48 - 154, 56, IdSelectText);
        HWND b = add(L"BUTTON", tr(S::WelcomeSelectButton), BS_PUSHBUTTON | WS_TABSTOP | WS_GROUP, W - 24 - 140, y,
                     140, 30, IdSelectNow);
        EnableWindow(b, g_selectRow == SelectRow::Ask);
        y += 64;
    }

    std::vector<ConflictKind> kinds;
    for (const FoundConflict& c : g_found) kinds.push_back(c.kind);
    const ResolveRow row = welcomeResolveRow(kinds);
    // Another input method running: a line + "Xử lý…" (the conflict dialog: how to quit it —
    // never quit for the user). Windows' built-in Vietnamese keyboard: its own line with a
    // one-click "Gỡ" that removes it from the user's list and makes VietTelex the default.
    if (row == ResolveRow::OtherInputMethod || row == ResolveRow::Both) {
        add(L"STATIC", tr(S::ResolveOtherIme), SS_LEFT, 24, y, W - 48 - 124, 56);
        add(L"BUTTON", tr(S::ConflictButton), BS_PUSHBUTTON | WS_TABSTOP | WS_GROUP, W - 24 - 110, y, 110, 30,
            IdResolve);
        y += 64;
    }
    if (row == ResolveRow::WindowsKeyboard || row == ResolveRow::Both) {
        add(L"STATIC", tr(S::ResolveWindowsKb), SS_LEFT, 24, y, W - 48 - 124, 76, IdRemoveText);
        add(L"BUTTON", tr(S::RemoveBuiltInButton), BS_PUSHBUTTON | WS_TABSTOP | WS_GROUP, W - 24 - 110, y, 110, 30,
            IdRemoveBuiltIn);
        y += 86;
    }

    y += 8;
    add(L"BUTTON", tr(S::WelcomeOpenSettings), BS_PUSHBUTTON | WS_TABSTOP | WS_GROUP, W - 24 - 140 - 8 - 140, y,
        140, 32, IdSettings);
    add(L"BUTTON", tr(S::WelcomeDone), BS_DEFPUSHBUTTON | WS_TABSTOP, W - 24 - 140, y, 140, 32, IDOK);
    y += 32 + 20;

    fitWindow(W, y, keepPlace);
    SetFocus(GetDlgItem(g_wnd, IdTryEdit));
}

// A row appears while the window is open: the controls are laid out again, what was typed
// in the try box stays.
void rebuild() {
    HWND edit = GetDlgItem(g_wnd, IdTryEdit);
    std::wstring typed(static_cast<size_t>(GetWindowTextLengthW(edit)) + 1, L'\0');
    typed.resize(static_cast<size_t>(GetWindowTextW(edit, typed.data(), static_cast<int>(typed.size()))));
    DWORD selA = 0, selB = 0;
    SendMessageW(edit, EM_GETSEL, reinterpret_cast<WPARAM>(&selA), reinterpret_cast<LPARAM>(&selB));
    g_rebuilding = true;
    while (HWND c = GetWindow(g_wnd, GW_CHILD)) DestroyWindow(c);
    g_rebuilding = false;
    build(true);
    edit = GetDlgItem(g_wnd, IdTryEdit);
    SetWindowTextW(edit, typed.c_str());
    SendMessageW(edit, EM_SETSEL, selA, selB);
    InvalidateRect(g_wnd, nullptr, TRUE);
}

// The text service is active in this window: it puts kTipLangProp on the window it has the
// focus in (1 = Việt, 2 = Anh) and takes it off when another keyboard is chosen.
bool tipActiveHere() { return g_wnd && GetPropW(g_wnd, kTipLangProp) != nullptr; }

void showSelectRow(SelectRow row) {
    if (g_selectRow == row) return;
    const bool wasNone = g_selectRow == SelectRow::None;
    g_selectRow = row;
    if (wasNone) {
        rebuild();
        return;
    }
    SetDlgItemTextW(g_wnd, IdSelectText, tr(row == SelectRow::Ask ? S::WelcomeSelectAsk : S::WelcomeSelectDone));
    EnableWindow(GetDlgItem(g_wnd, IdSelectNow), row == SelectRow::Ask);
}

// Installed build, this window in front: VietTelex becomes the keyboard of the try box (and,
// with Windows' default "one input method for all windows", of the session — spec §1). One
// step per call; the timer brings the next (input_switch.h welcomeSelectStep). Logged: the
// step and what Windows answered, never anything typed.
void selectStep() {
    KillTimer(g_wnd, kSelectTimer);
    const bool active = tipActiveHere();
    switch (welcomeSelectStep(hookTyping(), active, g_selectRequests)) {
        case WelcomeSelect::Done:
            KillTimer(g_wnd, kWatchTimer);
            if (!hookTyping())
                appLog("app", "welcome: VietTelex is the keyboard of the try box (" +
                                  std::to_string(g_selectRequests) + " request(s))");
            if (g_selectRow == SelectRow::Ask) showSelectRow(SelectRow::Done);
            break;
        case WelcomeSelect::Request: {
            ++g_selectRequests;
            const bool marked = selectVietTelexForSession();
            const std::vector<uintptr_t> hkls = keyboardLayouts();
            const uintptr_t vi = vtx::pickVietTelexHkl(hkls.data(), hkls.size(), vtx::reg::kSubstituteLayout);
            const bool posted = requestInputLanguage(g_wnd, vi);
            appLog("app", "welcome: keyboard not VietTelex here -> request " + std::to_string(g_selectRequests) +
                              (marked ? ": profile marked for the session" : ": ActivateProfile failed") +
                              (vi ? (posted ? ", Vietnamese input language requested" : ", language request not posted")
                                  : ", no Vietnamese input language loaded in this session"));
            SetTimer(g_wnd, kSelectTimer, kWelcomeSelectWaitMs, nullptr);
            break;
        }
        case WelcomeSelect::AskUser:
            if (g_selectRow != SelectRow::Ask) {
                appLog("app", "welcome: Windows did not switch to VietTelex after " +
                                  std::to_string(g_selectRequests) + " request(s) -> the window says so");
                showSelectRow(SelectRow::Ask);
            }
            SetTimer(g_wnd, kWatchTimer, kWatchMs, nullptr);  // the user's own Win+Space ends the row
            break;
    }
}

LRESULT CALLBACK welcomeProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CTLCOLORSTATIC: {
            HDC dc = reinterpret_cast<HDC>(wp);
            SetBkColor(dc, GetSysColor(COLOR_WINDOW));
            SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
        }
        // In front for the first time: select VietTelex here (posted: the activation finishes
        // first, the try box has the focus).
        case WM_ACTIVATE:
            if (LOWORD(wp) != WA_INACTIVE && !g_selectStarted) {
                g_selectStarted = true;
                PostMessageW(h, kMsgSelect, 0, 0);
            }
            break;
        // The focus lands on the window itself (activation: DefWindowProc): it belongs in the
        // try box — keys, and the input-language request, go to the focused control.
        case WM_SETFOCUS:
            if (!g_rebuilding)
                if (HWND edit = GetDlgItem(h, IdTryEdit)) SetFocus(edit);
            return 0;
        case kMsgSelect: selectStep(); return 0;
        case WM_TIMER:
            if (wp == kSelectTimer) {
                selectStep();
            } else if (wp == kWatchTimer && tipActiveHere()) {
                KillTimer(h, kWatchTimer);
                appLog("app", "welcome: VietTelex chosen (the text service is active here)");
                showSelectRow(SelectRow::Done);
            }
            return 0;
        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case IdSelectNow:
                    // The user's click: the same steps again, from the first.
                    KillTimer(h, kWatchTimer);
                    g_selectRequests = 0;
                    SetFocus(GetDlgItem(h, IdTryEdit));
                    selectStep();
                    return 0;
                case IdResolve:
                    resolveConflicts(h, g_found);
                    return 0;
                case IdRemoveBuiltIn:
                    // The user's explicit click: only Windows' own keyboard, only from their list.
                    if (removeBuiltInVietnameseKeyboards(g_found)) {
                        SetDlgItemTextW(h, IdRemoveText, tr(S::RemovedBuiltIn));
                        EnableWindow(GetDlgItem(h, IdRemoveBuiltIn), FALSE);
                    } else {
                        MessageBoxW(h, tr(S::ConflictRemoveFailed), tr(S::AppName), MB_OK | MB_ICONWARNING);
                        shellOpenForUser(h, kLanguageSettingsUri);
                    }
                    SetFocus(GetDlgItem(h, IdTryEdit));
                    return 0;
                case IdSettings:
                    finish();
                    showSettings(Tab::Typing);
                    return 0;
                case IDOK:
                case IDCANCEL: finish(); return 0;
                default: break;
            }
            break;
        case WM_CLOSE: finish(); return 0;
        case WM_DESTROY:
            g_wnd = nullptr;
            if (g_font) DeleteObject(g_font);
            if (g_title) DeleteObject(g_title);
            g_font = g_title = nullptr;
            requestIdleTrim();
            return 0;
        default: break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

}  // namespace

void showWelcome() {
    if (g_wnd) {
        SetForegroundWindow(g_wnd);
        return;
    }
    // Shown once per user, even if it is closed at once or the app is killed.
    writeFlag(L"welcomeShown", true);
    writeFlag(L"welcomePending", false);
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = welcomeProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
        wc.hIcon = LoadIconW(g_inst, MAKEINTRESOURCEW(IDI_APP));
        wc.lpszClassName = kWelcomeClass;
        registered = RegisterClassExW(&wc) != 0;
    }
    g_found = detectConflicts();
    g_selectRow = SelectRow::None;
    g_selectStarted = false;
    g_selectRequests = 0;
    g_dpi = GetDpiForSystem();
    g_wnd = CreateWindowExW(WS_EX_CONTROLPARENT, kWelcomeClass, tr(S::AppName),
                            WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, CW_USEDEFAULT, CW_USEDEFAULT,
                            100, 100, nullptr, nullptr, g_inst, nullptr);
    if (!g_wnd) return;
    g_dpi = GetDpiForWindow(g_wnd);
    makeFonts();
    build();
    ShowWindow(g_wnd, SW_SHOWNORMAL);
    SetForegroundWindow(g_wnd);
}

bool welcomeDialogMessage(MSG* msg) { return g_wnd && IsDialogMessageW(g_wnd, msg); }
bool welcomeWindowOpen() { return g_wnd != nullptr; }

}  // namespace vtx::app
