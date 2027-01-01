#include "hook_fallback.h"
#include "app.h"
#include "debug_context.h"
#include "debug_file.h"

#include <windows.h>

#include <cstdio>
#include <cwchar>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "app_policy.h"
#include "breaker.h"
#include "chord_watch.h"
#include "direct_policy.h"
#include "direct_verify.h"
#include "foreground.h"
#include "hook_watchdog.h"
#include "hook_reopen.h"
#include "hotkey.h"
#include "input_switch.h"
#include "keymap.h"
#include "omnibox_guess.h"
#include "portable.h"
#include "screen_view.h"
#include "session.h"
#include "tcvn3.h"
#include <viettelex/vtx_engine.h>
#include "settings_store.h"
#include "setup_helper_logic.h"
#include "typed_word.h"
#include "word_adopt.h"

// Hook threading (1.1.3). The low-level hooks live on their OWN high-priority thread with
// its own message loop, so a busy UI thread (Settings window, dialogs) can never push the
// hook past LowLevelHooksTimeout — after which Windows silently removes it. A watchdog on
// the same thread compares raw input against the hook and reinstalls it if it died
// (hook_watchdog.h). The UI thread only posts commands (install/uninstall, settings,
// foreground app) to the hook thread; all typing state is owned by the hook thread.

// direct_policy.h mirrors these so replayKeyInjection is testable off Windows.
static_assert(vtx::kKeyeventfExtendedKey == KEYEVENTF_EXTENDEDKEY && vtx::kKeyeventfKeyUp == KEYEVENTF_KEYUP &&
              vtx::kLlkhfExtended == LLKHF_EXTENDED);

namespace vtx::app {

namespace {

enum : UINT {
    kCmdConfig = WM_APP + 1,   // lParam: Settings* (hook thread owns it)
    kCmdForeground,            // lParam: Foreground* (hook thread owns it)
    kCmdDisableHere,           // Direct proved unusable in the current field: stop hooking
    kCmdSuspend,               // wParam 1 = game / fullscreen: type nothing (game_mode.cpp)
    kCmdSyncHooks,             // the chord armed / disarmed: add or drop the mouse hook
    kCmdQuit,
};

// ---------------------------------------------------------------- hook-thread state
constexpr UINT_PTR kSplitTimer = 1;  // on HookState::sink: the next pending chunk (Java AWT)
constexpr UINT_PTR kSettleTimer = 2;  // on HookState::sink: is fgHwnd still the window in front? (#225)
bool isUnicodeInput(const INPUT& in) { return in.type == INPUT_KEYBOARD && (in.ki.dwFlags & KEYEVENTF_UNICODE); }
bool isKeyDownInput(const INPUT& in) { return in.type == INPUT_KEYBOARD && !(in.ki.dwFlags & KEYEVENTF_KEYUP); }

struct Foreground {
    FgApp app;
    std::wstring exe;
    DWORD tid = 0;
    HWND hwnd = nullptr;
    bool install = false;
    bool direct = false;  // Direct mode (verify echo) vs explicit hookFallback
    bool fresh = false;   // a foreground change (not a mid-focus re-publish)
    bool adopt = false;   // TIP handover: the word in progress reached the app as typed (1.3.16)
    bool inlineAutocomplete = false;  // TIP handover: Chromium address bar (#173)
    bool omniboxGuess = false;        // no TIP says what the field is, in a Chromium browser window (#225)
    bool resync = false;              // asked for by the hook thread (#225, ForegroundResync), not a foreground event
};

struct HookState {
    Settings settings;
    TypingSession session;
    RateBreaker breaker;
    HookWatchdog watchdog;
    HHOOK kbHook = nullptr;
    HHOOK mouseHook = nullptr;
    HWND sink = nullptr;       // message-only window: raw input for the watchdog
    bool rawInput = false;     // raw input registered (only while the keyboard hook is in)
    DWORD fgThread = 0;
    HWND fgHwnd = nullptr;     // window the hooked typing belongs to
    std::wstring fgExe;        // lowercase
    bool wanted = false;       // hooks should be installed
    bool direct = false;
    FgApp app;
    HookArming arming;
    bool sending = false;      // inside the hook's own SendInput (its events come back through keyboardProc)
    HWND ackHwnd = nullptr;    // window carrying kDirectOnProp (the TIP stays out there)
    bool ownForeground = false;  // the foreground window is ours (Settings): Unicode there (tcvn3.h)
    uint32_t armedPublished = 0;  // kDirectArmedProp value on ackHwnd (0 = none; #206)
    uint64_t editSeq = 0;      // bumps on every injected edit (echo checks use the latest)
    bool suspended = false;    // game / fullscreen / Chế độ game: every key passes through
    // Observe-only Ctrl+Shift watcher (input_switch.h): keeps the keyboard hook installed
    // while the switch hotkey is Ctrl+Shift, so the chord also works while ANOTHER
    // keyboard is the window's input method. Never eats a key. The mouse hook joins only
    // while the chord is armed (hookNeeds).
    bool watchChord = false;
    ModifierChord chord;
    // (2026-12, chord_watch.h) The watcher reads Raw Input instead: no keyboard hook unless
    // the hook types. `chord` above is then unused (settings chordWatch = "hook": as before).
    bool rawChord = true;
    RawChordWatcher rawWatch;
    // ⌫ back into the word just typed (hook_reopen.h): what the hook saw typed since the
    // caret was last certain. Dropped on anything it cannot account for.
    ReopenTrail trail;
    // A TIP handover mid-word (WPF list, 1.3.16): the word the TIP let through as typed is
    // taken over at the first key instead of waiting for a boundary (word_adopt.h).
    WordAdoption adoption;
    // Java AWT window (JetBrains, Swing; direct_policy.h splitsCorrection): Backspaces and
    // the text after them go out kSplitCorrectionDelayMs apart; keys typed meanwhile queue
    // behind the pending text. Sent from the hook callback and from kSplitTimer.
    bool splitHost = false;
    SplitInjection<INPUT> split{&isUnicodeInput};
    // Chromium address bar handed over by the TIP (#173, direct_policy.h usesPlaceholderEdit):
    // replaces go out as U+202F, Backspace x (N + 1), text; the user's ⌫ drops the word.
    bool inlineAutocomplete = false;
    // (#225) No TIP behind the hook in a Chromium browser window (portable build, an explicit
    // hook rule): the address bar is guessed from the user's clicks and keys
    // (omnibox_guess.h) and typed like the one the TIP hands over.
    bool guessable = false;
    OmniboxGuess guess;
    POINT lastPress = {};        // the last mouse press anywhere (it may have brought a browser to the front)
    HWND lastPressRoot = nullptr;  // the top-level window under it when the button went down
    DWORD lastPressTime = 0;
    bool lastPressKnown = false;
    // (#207) The last caret-moving input the hook saw (screen_view.h): the TIP's view of the
    // address bar is taken only when it was made while the browser handled that input.
    InputMoment input;
    // (#225) fgHwnd is not the window in front: the UI thread is asked to evaluate the real
    // one (direct_policy.h ForegroundResync: rate limit, and whether typing may start at once).
    ForegroundResync resync;
    size_t settleStep = 0;  // which kForegroundSettleMs check kSettleTimer is waiting for
    // (#225) As of the last syncHooks: the hook types in a window of ours, so Raw Input is
    // off and the Ctrl+Shift watcher reads the hook's keys (chord_watch.h ownWindowNeedsHookAlone).
    bool hookAlone = false;
    PassedKeyLog passedLog;  // debug log: why keys go through uncomposed, once per reason and window
};
HookState* h = nullptr;        // hook thread only
DWORD g_hookTid = 0;
HANDLE g_hookThread = nullptr;
HANDLE g_hookReady = nullptr;
HWND g_chordTarget = nullptr;  // main window: receives g_chordMsg when the chord completes
UINT g_chordMsg = 0;
HWND g_resyncTarget = nullptr;  // main window: receives g_resyncMsg (#225, hookForegroundResync)
UINT g_resyncMsg = 0;
bool g_suspendedUi = false;    // UI thread: last hookSetSuspended (replayed to a new hook thread)

// ---------------------------------------------------------------- UI-thread state
struct UiState {
    Settings settings;
    HWINEVENTHOOK fgHook = nullptr;
    bool fgHookOwn = false;      // fgHook also reports our own windows (portable / hook mode)
    bool directFromTip = false;  // TIP asked for direct mode for the current field
    bool adoptTyped = false;     // ...and its word in progress passed as typed (kDirectAdoptTyped)
    bool inlineAutocomplete = false;  // ...and the field is a Chromium address bar (#173)
    // The window evaluated last — the one fgApp describes and the hook thread is told
    // (#225: one window for all of it, direct_policy.h foregroundToEvaluate).
    HWND fgHwnd = nullptr;
    std::string fgNote;  // debug log: that window, and the event's when it named another one
    std::wstring fgExe;
    FgApp fgApp;
    DWORD fgThread = 0;
};
UiState* u = nullptr;
void (*g_elevationNotify)(const std::wstring&, bool) = nullptr;
std::set<std::wstring> g_warnedExes;

// Collects the edits a TypingSession wants and turns them into ONE SendInput batch:
// backspaces first, then the text — SendInput inserts the whole array atomically, so a
// user key can never land between them (hook-based input methods batch the same way).
class HookSink final : public TextSink {
public:
    std::vector<INPUT> inputs;
    unsigned backspaces = 0, units = 0;
    bool inlineAutocomplete = false;  // Chromium address bar: the U+202F placeholder sequence
    // TCVN3 into an ANSI window: the character to send for each byte (tcvn3.h AnsiMap).
    const tcvn3::AnsiMap* ansi = nullptr;
    // (#207) The TIP's view of the address bar around the caret, for this key only
    // (screen_view.h): the session may re-edit the word before the caret from it.
    const ScreenView* view = nullptr;
    bool blind() override { return true; }  // nothing can be read back from here
    bool reEditContext() override { return view != nullptr; }
    std::u16string textBeforeCaret(int max) override {
        if (!view || max <= 0) return {};
        const std::u16string& b = view->before;
        return b.size() <= static_cast<size_t>(max) ? b : b.substr(b.size() - static_cast<size_t>(max));
    }
    char16_t charAfterCaret() override { return view ? view->after : 0; }
    bool hasSelection() override { return view && view->selection; }
    bool replaceBeforeCaret(const std::u16string& expect, const std::u16string& insert) override {
        // VK_BACK as a virtual key (never a Unicode 0x08), then Unicode text: see
        // direct_policy.h directEditEvents (terminals / AI CLIs expect DEL from Backspace).
        // In a Chromium address bar a replace starts with U+202F and deletes it too (#173).
        for (const DirectKeyEvent& e : directEditEvents(static_cast<unsigned>(expect.size()), insert, inlineAutocomplete)) {
            if (e.up) continue;  // addVk / addUnicode emit down + up
            if (e.unicode) addUnicode(static_cast<char16_t>(e.unit));
            else addVk(e.vk);
        }
        backspaces += static_cast<unsigned>(expect.size());
        units += static_cast<unsigned>(insert.size());
        return true;
    }
    bool compositionActive() override { return false; }
    bool setComposition(const std::u16string&, int, bool) override { return false; }
    void endComposition(const std::u16string&) override {}
    void endCompositionAsIs() override {}

    void addVk(WORD vkey) {
        // A real key event: scan code included (console readers look at it).
        addKeys(replayKeyInjection(vkey, 0, 0, static_cast<uint16_t>(MapVirtualKeyW(vkey, MAPVK_VK_TO_VSC))));
    }
    // The user's own key, replayed after our edits: its scan code and extended bit kept,
    // or an arrow / Home / End / Del / numpad Enter would arrive as its numpad twin.
    void addUserKey(const KBDLLHOOKSTRUCT& kb) {
        addKeys(replayKeyInjection(kb.vkCode, kb.scanCode, kb.flags,
                                   static_cast<uint16_t>(MapVirtualKeyW(kb.vkCode, MAPVK_VK_TO_VSC))));
    }
    void addKeys(const std::array<KeyInjection, 2>& keys) {
        for (const KeyInjection& k : keys) {
            INPUT in = {};
            in.type = INPUT_KEYBOARD;
            in.ki.wVk = k.vk;
            in.ki.wScan = k.scan;
            in.ki.dwFlags = k.flags;
            in.ki.dwExtraInfo = kInjectedMagic;
            inputs.push_back(in);
        }
    }
    void addUnicode(char16_t c) {
        c = tcvn3::unitForWindow(c, ansi);
        INPUT in[2] = {};
        for (int i = 0; i < 2; ++i) {
            in[i].type = INPUT_KEYBOARD;
            in[i].ki.wScan = static_cast<WORD>(c);
            in[i].ki.dwFlags = KEYEVENTF_UNICODE | (i ? KEYEVENTF_KEYUP : 0);
            in[i].ki.dwExtraInfo = kInjectedMagic;
            inputs.push_back(in[i]);
        }
    }
};

// The VietTelex keyboard is the foreground app's input method and it is in Vietnamese
// (the TIP's kTipLangProp first — the only truth for consoles; see foreground.h).
bool foregroundVietnamese() { return fgVietnamese(h->fgHwnd, h->app); }

void markNoDirect(DWORD tid, const char* why);
void publishArmed();

// The Ctrl+Shift watcher, whichever way it sees keys (hook thread).
// (#225) Raw Input, or — chordWatch = "hook", and wherever the hook types in a window of
// ours (chord_watch.h ownWindowNeedsHookAlone) — the keyboard hook's own keys.
bool chordOnRawInput() { return chordReadsRawInput(h->rawChord, h->wanted, h->ownForeground); }
bool chordArmed() { return chordOnRawInput() ? h->rawWatch.armed() : h->chord.armed(); }
void chordDisarm() {
    h->chord.disarm();
    h->rawWatch.click();
}

// Hook thread: a debug line is queued, never written inside the hook callback (a slow disk
// would hold every key; foreground.h appLogDeferred).
void hookLog(const std::string& msg) { appLogDeferred("hook", msg); }

// The caret may have moved / the text is unknown: forget the word and the ⌫ trail.
void dropWord() {
    h->session.caretMoved();
    h->trail.invalidate();
    h->adoption.drop();
}

// (#225) The window in front (`fgNow`) is not the hook's: ask the UI thread to evaluate it
// (hookForegroundResync), at most as often as ForegroundResync allows. True = asked now.
bool askResync(uintptr_t fgNow) {
    if (!g_resyncTarget ||
        !h->resync.ask(fgNow, reinterpret_cast<uintptr_t>(h->fgHwnd), GetTickCount()))
        return false;
    return PostMessageW(g_resyncTarget, g_resyncMsg, 0, 0) != FALSE;
}

// ---- Address bar guess (#225, omnibox_guess.h) ------------------------------------------
// Typed like a Chromium address bar: the TIP said so (#173), or the hook guesses so.
bool addressBarEdits() { return h->inlineAutocomplete || h->guess.on(); }

void guessLog(bool was, const char* why) {
    if (was == h->guess.on() || !appLogging()) return;
    hookLog(std::string(h->guess.on() ? "address bar guess: on (" : "address bar guess: off (") + why + ")");
}

bool systemIBeamShowing() {
    CURSORINFO ci = {};
    ci.cbSize = sizeof ci;
    return GetCursorInfo(&ci) && (ci.flags & CURSOR_SHOWING) && ci.hCursor &&
           ci.hCursor == LoadCursorW(nullptr, IDC_IBEAM);
}

// The foreground browser window and its web content, from the window manager alone (no
// message is sent to the browser, nothing is asked of its accessibility tree).
struct BrowserLayout {
    PxRect window;
    PxRect content[8];
    size_t n = 0;
};
PxRect pxRect(const RECT& r) { return {r.left, r.top, r.right, r.bottom}; }
BOOL CALLBACK collectContent(HWND w, LPARAM lp) {
    auto* b = reinterpret_cast<BrowserLayout*>(lp);
    char cls[40];
    RECT r;
    if (IsWindowVisible(w) && GetClassNameA(w, cls, sizeof cls) && !lstrcmpA(cls, kChromiumContentClass()) &&
        GetWindowRect(w, &r)) {
        if (b->n < sizeof b->content / sizeof b->content[0]) b->content[b->n++] = pxRect(r);
    }
    return TRUE;
}
bool browserLayout(HWND root, BrowserLayout& out) {
    RECT r;
    if (!root || !GetWindowRect(root, &r)) return false;
    out.window = pxRect(r);
    EnumChildWindows(root, collectContent, reinterpret_cast<LPARAM>(&out));
    return true;
}

// The top-level window under a screen point (asked when the button goes down: a press may
// close the window it was on).
HWND rootAt(POINT pt) {
    HWND under = WindowFromPoint(pt);
    return under ? GetAncestor(under, GA_ROOT) : nullptr;
}

// A mouse button went down at `pt` (screen pixels) on the top-level window `pressRoot`.
// `activating`: the press that brought this browser window to the front, looked at only
// now — the pointer is asked for at the first key (the browser has handled the click by
// then).
void guessPress(POINT pt, HWND pressRoot, bool activating) {
    if (!h->guessable) return;
    const bool was = h->guess.on();
    HWND root = h->fgHwnd ? GetAncestor(h->fgHwnd, GA_ROOT) : nullptr;
    BrowserLayout b;
    const Px at{pt.x, pt.y};
    const bool ui = root && pressRoot == root && browserLayout(root, b) &&
                    onBrowserUi(b.window, b.content, b.n, at);
    h->guess.press(ui, ui && !activating && systemIBeamShowing(), at);
    guessLog(was, "mouse press");
    if (ui && h->guess.wantsPointer() && appLogging())
        hookLog(activating ? "address bar guess: the press that brought this window to the front was on the browser's own UI -> pointer looked at at the next key"
                           : "address bar guess: press on the browser's own UI, pointer not a text pointer yet -> looked at again at the next key");
}

// A key went down (the user's, or someone else's synthetic one).
void guessKey(uint32_t vkCode, const Modifiers& m, bool injected) {
    if (!h->guessable) return;
    const bool was = h->guess.on();
    if (h->guess.wantsPointer()) {
        POINT pt = {};
        const bool have = GetCursorPos(&pt) != 0;
        h->guess.pointerAtFirstKey(have && systemIBeamShowing(), Px{pt.x, pt.y});
    }
    OmniboxKey e = omniboxKeyEffect(vkCode, m);
    if (injected && e == OmniboxKey::Focus) e = OmniboxKey::Leave;  // not the user's own shortcut
    bool toolbar = false;
    if (e == OmniboxKey::Focus) {
        HWND root = h->fgHwnd ? GetAncestor(h->fgHwnd, GA_ROOT) : nullptr;
        BrowserLayout b;
        toolbar = browserLayout(root, b) && hasToolbarStrip(toolbarStripPx(b.window, b.content, b.n), GetDpiForWindow(root));
    }
    h->guess.key(e, toolbar);
    guessLog(was, e == OmniboxKey::Focus ? "address bar shortcut" : e == OmniboxKey::Leave ? "key" : "text pointer at the first key");
}

void guessClear(const char* why) {
    const bool was = h->guess.on();
    h->guess.clear();
    guessLog(was, why);
}

// (#207) The TIP's view of the address bar on the foreground root (screen_view.h), if it shows
// the field after the last input the hook saw (`seen`: that moment, taken before this key).
bool addressBarViewForKey(const InputMoment& seen, ScreenView& out) {
    HWND root = h->fgHwnd ? GetAncestor(h->fgHwnd, GA_ROOT) : nullptr;
    if (!root) return false;
    uint32_t stamp = 0;
    if (!readScreenView(
            [root](const wchar_t* name) {
                return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(GetPropW(root, name)));
            },
            stamp, out))
        return false;
    if (seen.viewIsCurrent(stamp)) return true;
    if (appLogging() && !out.before.empty() && !out.selection)
        hookLog("address bar: the field's view predates the last key / click -> no re-edit for this key");
    return false;
}

// The TIP's record of the word in progress on the foreground root (typed_word.h).
uint32_t typedWordOnForeground() {
    HWND root = h->fgHwnd ? GetAncestor(h->fgHwnd, GA_ROOT) : nullptr;
    return root ? static_cast<uint32_t>(reinterpret_cast<uintptr_t>(GetPropW(root, kTypedWordProp))) : 0;
}

// ---- Java AWT split corrections (direct_policy.h splitsCorrection) ---------------------
void stopSplitTimer() {
    if (h->sink) KillTimer(h->sink, kSplitTimer);
}

// The language of the keyboard layout registered with this "Layout Id" (the Fxxx high word of
// a keyboard handle: Dvorak, US-International…): the low word of its name under Keyboard
// Layouts. 0 = not found.
uint16_t specialLayoutLanguage(uint16_t layoutId) {
    HKEY root;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Keyboard Layouts", 0,
                      KEY_READ, &root) != ERROR_SUCCESS)
        return 0;
    uint16_t lang = 0;
    WCHAR name[16];
    for (DWORD i = 0; !lang; ++i) {
        DWORD n = 16;
        if (RegEnumKeyExW(root, i, name, &n, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
        WCHAR id[16] = {};
        DWORD sz = sizeof id - sizeof(WCHAR);
        if (RegGetValueW(root, name, L"Layout Id", RRF_RT_REG_SZ, nullptr, id, &sz) != ERROR_SUCCESS) continue;
        if (wcstoul(id, nullptr, 16) == layoutId)
            lang = static_cast<uint16_t>(wcstoul(name, nullptr, 16) & 0xFFFFu);
    }
    RegCloseKey(root);
    return lang;
}

// "Bảng mã: TCVN3 (ABC)" and the focused window is not Unicode: the character to send for
// each TCVN3 byte so that the window receives that byte (tcvn3.h AnsiMap). Windows converts a
// typed character for an ANSI window with the code page of the LAYOUT that thread types with
// (tcvn3.h ansiLanguageOfKeyboard: 1252 under VietTelex's own keyboard, whose layout is US;
// 1258 under the Vietnamese layout, where U+00E3 does not exist). Null = a Unicode window (or
// the setting is off): characters go as they are. One table, rebuilt when the keyboard
// changes (hook thread only).
const tcvn3::AnsiMap* ansiMapForFocus() {
    if (!h->settings.outputTcvn3) return nullptr;
    GUITHREADINFO gi = {};
    gi.cbSize = sizeof gi;
    HWND focus = h->fgThread && GetGUIThreadInfo(h->fgThread, &gi) && gi.hwndFocus ? gi.hwndFocus : h->fgHwnd;
    if (!focus || IsWindowUnicode(focus)) return nullptr;
    const uint32_t hkl = static_cast<uint32_t>(
        reinterpret_cast<uintptr_t>(GetKeyboardLayout(GetWindowThreadProcessId(focus, nullptr))) & 0xFFFFFFFFu);
    static bool built = false;
    static uint32_t builtFor = 0;
    static tcvn3::AnsiMap map;
    if (!built || hkl != builtFor) {
        const uint16_t lang = tcvn3::ansiLanguageOfKeyboard(hkl, specialLayoutLanguage);
        DWORD cp = 0;
        if (!GetLocaleInfoW(MAKELCID(lang, SORT_DEFAULT), LOCALE_IDEFAULTANSICODEPAGE | LOCALE_RETURN_NUMBER,
                            reinterpret_cast<LPWSTR>(&cp), sizeof cp / sizeof(WCHAR)) ||
            !cp)
            cp = GetACP();  // a language without an ANSI code page: Windows uses the system's
        map = tcvn3::makeAnsiMap([cp](uint8_t byte) -> char16_t {
            const char in = static_cast<char>(byte);
            WCHAR out[4] = {};
            return MultiByteToWideChar(cp, MB_ERR_INVALID_CHARS, &in, 1, out, 4) == 1 ? static_cast<char16_t>(out[0])
                                                                                     : char16_t(0);
        });
        built = true;
        builtFor = hkl;
        if (appLogging()) {
            char kbd[16];
            snprintf(kbd, sizeof kbd, "%08X", hkl);
            hookLog("TCVN3: ANSI window, keyboard " + std::string(kbd) + ", code page " + std::to_string(cp));
        }
    }
    return &map;
}

void verifyLatestEdit() {
    if (!echoCheckedAfterEdit(h->direct, addressBarEdits()) || !h->session.wordActive()) return;
    // TCVN3 in an ANSI window: what a reader gets back went through the app's code page —
    // nothing to compare the word with.
    if (ansiMapForFocus()) return;
    directVerifyAfterEdit(h->fgHwnd, h->fgThread, h->session.shownOnScreen(), ++h->editSeq);
}

// Pending text no longer belongs where it would land (another window, the hook stopping).
void splitDrop(const char* why) {
    if (!h->split.busy()) return;
    const bool pending = h->split.pending();
    h->split.clear();
    stopSplitTimer();
    if (!pending) return;  // the last text was only settling: nothing is lost
    dropWord();
    hookLog(std::string("split correction: pending text dropped, word reset (") + why + ")");
}

// One SendInput of a split chunk. Blocked / cut short: like the one-batch path, the screen
// is unknown and this field goes to composition.
SendOutcome splitSend(std::vector<INPUT>& ev) {
    if (ev.empty()) return SendOutcome::Ok;
    const UINT total = static_cast<UINT>(ev.size());
    h->sending = true;
    const UINT sent = SendInput(total, ev.data(), sizeof(INPUT));
    h->sending = false;
    const SendOutcome out = classifySend(sent, total);
    if (out != SendOutcome::Ok) {
        hookLog("SendInput " + std::to_string(sent) + "/" + std::to_string(total) + " events (split correction)");
        h->split.clear();
        stopSplitTimer();
        dropWord();
        markNoDirect(h->fgThread, "SendInput refused");
        PostThreadMessageW(g_hookTid, kCmdDisableHere, 0, 0);
    }
    return out;
}

// A batch the hook would send in one SendInput: what may go now goes, the rest waits for
// kSplitTimer (one chunk per tick: each tick is one pause).
SendOutcome splitSubmit(const std::vector<INPUT>& batch) {
    const bool wasBusy = h->split.busy();
    std::vector<INPUT> now = h->split.submit(batch);
    // (Re)started also when text goes out while the previous text settles: one full pause
    // after the latest text. Never while something waits (its own pause is running).
    if (h->split.busy() && (!wasBusy || !now.empty()))
        SetTimer(h->sink, kSplitTimer, kSplitCorrectionDelayMs, nullptr);
    return splitSend(now);
}

// Everything pending at once, then `after` (the key that cannot wait: a shortcut, a click).
void splitFlush(const std::vector<INPUT>& after, const char* why) {
    std::vector<INPUT> all = h->split.drain();
    stopSplitTimer();
    if (all.empty() && after.empty()) return;
    if (!all.empty() && appLogging()) hookLog(std::string("split correction: pending text sent at once (") + why + ")");
    all.insert(all.end(), after.begin(), after.end());
    if (splitSend(all) == SendOutcome::Ok) verifyLatestEdit();
}

void splitTick() {
    if (!h->split.pending()) {  // nothing waits: the last text has settled (#225)
        const bool settled = h->split.busy();
        h->split.next();
        stopSplitTimer();
        if (settled) verifyLatestEdit();
        return;
    }
    const uintptr_t fgNow = reinterpret_cast<uintptr_t>(GetForegroundWindow());
    if (!injectionAllowed(fgNow, reinterpret_cast<uintptr_t>(h->fgHwnd), false)) {
        splitDrop("foreground changed");
        // (#225) Have the window in front evaluated: the words after this one are typed.
        if (askResync(fgNow) && appLogging())
            hookLog("split correction: foreground changed " +
                    foregroundMismatchLog(fgNow, reinterpret_cast<uintptr_t>(h->fgHwnd), ResyncNote::Requested));
        return;
    }
    if (!injectionModifiersSafe(GetAsyncKeyState(VK_CONTROL) < 0, GetAsyncKeyState(VK_MENU) < 0,
                                GetAsyncKeyState(VK_LWIN) < 0 || GetAsyncKeyState(VK_RWIN) < 0))
        return splitDrop("modifier held");
    std::vector<INPUT> chunk = h->split.next();
    if (!h->split.busy()) stopSplitTimer();
    if (splitSend(chunk) == SendOutcome::Ok && !h->split.busy()) verifyLatestEdit();
}

// A key the hook lets through as is. Behind pending split text it must not overtake: it
// is eaten and replayed after that text (a shortcut cannot wait: the text goes at once).
// While the last text only settles (#225) a character goes through as is; any other key
// (Backspace, Enter, arrows) waits for the end of that pause.
LRESULT passKey(int code, WPARAM wp, LPARAM lp, const KBDLLHOOKSTRUCT& kb, const KeyInput& k) {
    if (!splitHoldsKey(h->split.busy(), h->split.pending(), k.kind == KeyKind::Char, h->split.paced())) {
        // Paced host (#225): this key is an edit too — the next one keeps its distance.
        if (h->split.paced() && k.kind != KeyKind::Chord && (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN)) {
            h->split.noteEdit();
            SetTimer(h->sink, kSplitTimer, kSplitCorrectionDelayMs, nullptr);
        }
        return CallNextHookEx(nullptr, code, wp, lp);
    }
    HookSink s;
    if (k.kind == KeyKind::Char) s.addUnicode(static_cast<char16_t>(k.ch));
    else s.addUserKey(kb);
    if (k.kind == KeyKind::Chord) splitFlush(s.inputs, "shortcut");
    else splitSubmit(s.inputs);
    return 1;
}

LRESULT CALLBACK keyboardProc(int code, WPARAM wp, LPARAM lp) {
    if (code != HC_ACTION || !h) return CallNextHookEx(nullptr, code, wp, lp);
    const auto* kb = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lp);
    if (isOwnInjected(kb->dwExtraInfo)) {  // never re-process ours
        // Debug log (2.0.8): a key with the marker that this hook did not send — one the text
        // service retyped for the app (#134). Its class and the modifiers, never the key.
        if (!h->sending && appLogging() && (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN)) {
            uint8_t mods = 0;
            if (GetAsyncKeyState(VK_CONTROL) < 0) mods |= kModCtrl;
            if (GetAsyncKeyState(VK_SHIFT) < 0) mods |= kModShift;
            if (GetAsyncKeyState(VK_MENU) < 0) mods |= kModAlt;
            if (GetAsyncKeyState(VK_LWIN) < 0 || GetAsyncKeyState(VK_RWIN) < 0) mods |= kModWin;
            hookLog(std::string("key with our marker, not from the hook's own typing (retyped by the text service, or a text tool): ") +
                    keyClassForLog(kb->vkCode, mods) + ", modifiers down " + modifiersForLog(mods) +
                    " -> passed on untouched (hook " + (h->arming.armed() ? "armed" : "not armed") + ")");
        }
        return CallNextHookEx(nullptr, code, wp, lp);
    }
    h->watchdog.lowLevelKey(GetTickCount64());
    const bool down = wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN;
    if (h->watchChord && !chordOnRawInput() && !(kb->flags & LLKHF_INJECTED)) {
        // GetAsyncKeyState is not updated for this event yet: apply it ourselves.
        if (isChordModifierVk(kb->vkCode)) {
            uint8_t before = 0;
            if (GetAsyncKeyState(VK_CONTROL) < 0) before |= kModCtrl;
            if (GetAsyncKeyState(VK_SHIFT) < 0) before |= kModShift;
            if (GetAsyncKeyState(VK_MENU) < 0) before |= kModAlt;
            if (GetAsyncKeyState(VK_LWIN) < 0 || GetAsyncKeyState(VK_RWIN) < 0) before |= kModWin;
            const bool wasArmed = h->chord.armed();
            const bool completed = h->chord.note(chordHeldAfter(before, kb->vkCode, down));
            const bool buttonHeld = completed && (GetAsyncKeyState(VK_LBUTTON) < 0 ||
                                                  GetAsyncKeyState(VK_RBUTTON) < 0 ||
                                                  GetAsyncKeyState(VK_MBUTTON) < 0);
            if (chordToggleAllowed(completed, down, h->suspended, buttonHeld) && g_chordTarget)
                PostMessageW(g_chordTarget, g_chordMsg, 0, 0);  // decided on the UI thread
            if (wasArmed != h->chord.armed()) PostThreadMessageW(g_hookTid, kCmdSyncHooks, 0, 0);
        } else if (down && h->chord.armed()) {
            h->chord.disarm();  // Ctrl+Shift+T etc. is not the switch chord
            PostThreadMessageW(g_hookTid, kCmdSyncHooks, 0, 0);
        }
    }
    if (!down) return CallNextHookEx(nullptr, code, wp, lp);
    if (!h->wanted || h->suspended) {  // watching only / game / fullscreen: typing unseen
        h->trail.invalidate();
        guessClear("hook not typing");
        return CallNextHookEx(nullptr, code, wp, lp);
    }
    Modifiers m;
    m.shift = GetAsyncKeyState(VK_SHIFT) < 0;
    m.ctrl = GetAsyncKeyState(VK_CONTROL) < 0;
    m.alt = GetAsyncKeyState(VK_MENU) < 0;
    m.win = GetAsyncKeyState(VK_LWIN) < 0 || GetAsyncKeyState(VK_RWIN) < 0;
    m.capsLock = (GetKeyState(VK_CAPITAL) & 1) != 0;
    // (#225) What this key says about the address bar, before anything else looks at it.
    guessKey(kb->vkCode, m, (kb->flags & LLKHF_INJECTED) != 0);
    if (kb->flags & LLKHF_INJECTED) {  // someone else's synthetic input: do not compose over it
        splitFlush({}, "other synthetic input");
        dropWord();
        return CallNextHookEx(nullptr, code, wp, lp);
    }
    KeyInput k = classifyKey(kb->vkCode, m);
    // (#207) The last input before this key (the address bar view must show the field after
    // it); from now on this key is the last one. Shift / Ctrl alone move no caret.
    const InputMoment inputBefore = h->input;
    if (k.kind != KeyKind::Modifier) h->input.key(kb->time);
    if (k.kind == KeyKind::Modifier || k.kind == KeyKind::Other) {
        // Alt alone (menu bar), Win (Start, Win+Space), F-keys & co: the ⌫ trail is unsure.
        if (k.kind == KeyKind::Other || modifierDropsTrail(kb->vkCode)) h->trail.invalidate();
        // Behind pending split text: Ctrl/Alt/Win or an F-key would act before that text
        // lands (and turn its Backspaces into Ctrl+Backspace): the text goes now, the key
        // right after it. Shift / Caps Lock change nothing pending and pass.
        if (h->split.pending() && !keyPassesPendingSplit(kb->vkCode)) {
            HookSink s;
            s.addUserKey(*kb);
            splitFlush(s.inputs, "modifier / function key");
            return 1;
        }
        return CallNextHookEx(nullptr, code, wp, lp);
    }
    const bool boundary = k.kind == KeyKind::Boundary || k.kind == KeyKind::Navigation || k.kind == KeyKind::Chord ||
                          (k.kind == KeyKind::Char && k.ch == U' ');
    h->resync.key(boundary);  // (#225) is anything mid-word, should a resync be answered now?
    // (#225) No word in progress: is the hook's window still the one in front? A foreground
    // update that named a passing window, or a change that raised no event, left every later
    // edit to be dropped at the injection check, for good. Here nothing is lost yet: the key
    // goes through as it is, no word starts for the wrong window (its language, its password
    // box, its address bar are another app's), and the UI thread is asked to evaluate the
    // real one.
    if (!h->session.wordActive()) {
        const uintptr_t fgNow = reinterpret_cast<uintptr_t>(GetForegroundWindow());
        if (ForegroundResync::differs(fgNow, reinterpret_cast<uintptr_t>(h->fgHwnd))) {
            const bool asked = askResync(fgNow);
            splitDrop("foreground changed");
            dropWord();
            // A letter went by unseen: its word is not the engine's, whatever the answer is
            // (the same window after all: an activation was on its way). Typing starts at the
            // next boundary, as after a handover mid-word.
            if (!boundary) {
                h->arming.engaged(false, kb->time);
                publishArmed();
            }
            if (asked && appLogging())
                hookLog("foreground window is not the hook's: key passed as typed " +
                        foregroundMismatchLog(fgNow, reinterpret_cast<uintptr_t>(h->fgHwnd), ResyncNote::Requested));
            return CallNextHookEx(nullptr, code, wp, lp);
        }
    }
    // Engaged mid-focus on a TIP handover whose word passed as typed (WPF list): take that
    // word over at this first key (word_adopt.h) instead of waiting for a boundary.
    if (h->adoption.pending()) {
        if (foregroundVietnamese()) {
            const WordAdoption::Start st = h->adoption.begin(typedWordOnForeground(), k, h->session);
            if (st != WordAdoption::Start::Unknown) {
                h->arming.armNow(kb->time);
                publishArmed();
            }
            h->trail.invalidate();
            if (appLogging())
                hookLog(std::string("TIP handover: word in progress ") +
                                   (st == WordAdoption::Start::Adopted   ? (h->adoption.owes() ? "adopted (screen fixed with this key)" : "adopted")
                                    : st == WordAdoption::Start::Nothing ? "none, typing from this key"
                                                                         : "unknown, waiting for a boundary"));
        } else {
            h->adoption.drop();
        }
    }
    // Engaged mid-focus: the TIP may be composing this word — start at the next boundary.
    const bool armedForKey = h->arming.key(boundary, kb->time);
    publishArmed();  // (#206) armed by this boundary: the TIP learns from when (no-op otherwise)
    if (!armedForKey || (!h->session.wordActive() && !foregroundVietnamese())) {
        h->trail.invalidate();  // not typed by us (English, yielding, password field...)
        h->adoption.drop();
        // (#225) Why, once per reason and window (debug log; never the key).
        if (appLogging() && h->passedLog.due(reinterpret_cast<uintptr_t>(h->fgHwnd), kb->time)) {
            const PassReason why = !armedForKey ? PassReason::WaitingForWordBoundary
                                                : static_cast<PassReason>(fgPassReason(h->fgHwnd, h->app));
            if (h->passedLog.note(why, reinterpret_cast<uintptr_t>(h->fgHwnd)))
                hookLog(passedKeyLog(why, reinterpret_cast<uintptr_t>(h->fgHwnd)));
        }
        return passKey(code, wp, lp, *kb, k);
    }
    h->passedLog.typed();
    // Chromium address bar (#173): the user's ⌫ may only remove the inline suggestion, not a
    // letter. It goes through; the hook no longer knows the word — forget it (and the trail).
    if (k.kind == KeyKind::Backspace && userBackspaceDropsWord(addressBarEdits())) {
        dropWord();
        return passKey(code, wp, lp, *kb, k);
    }
    // An adopted word whose raw letters still differ from the session's text: ⌫ deletes the
    // last raw letter (the app does it), the rest is adopted again.
    if (h->adoption.owes() && k.kind == KeyKind::Backspace) {
        h->adoption.backspace(h->session);
        return passKey(code, wp, lp, *kb, k);
    }
    switch (h->trail.before(k, h->session)) {
        case ReopenTrail::Before::Reopened:
            // ⌫ deletes the separator after the last word, which is back in the engine: the
            // app deletes it, the next keys edit the word. Nothing injected.
            if (appLogging()) hookLog("backspace: last word reopened");
            return passKey(code, wp, lp, *kb, k);
        case ReopenTrail::Before::Popped: h->session.noteKeyPassedBy(k); return passKey(code, wp, lp, *kb, k);
        case ReopenTrail::Before::Normal: break;
    }
    HookSink sink;
    sink.inlineAutocomplete = addressBarEdits();
    sink.ansi = ansiMapForFocus();  // null unless TCVN3 is on and the window is ANSI
    // Adopted word: the raw letters on screen become the session's text first, in this
    // key's batch, before the key's own edit (word_adopt.h).
    const bool fixing = h->adoption.owes();
    if (fixing) {
        const WordAdoption::Fix fix = h->adoption.takeFix();
        sink.replaceBeforeCaret(fix.expect, fix.insert);
    }
    // (#207) Chromium address bar, a letter at a word start: the TIP's view of the field lets
    // the session reach back into the word before the caret ("tieng|" + e -> "tiêng"), as the
    // TIP does in a page. Only with "Sửa dấu từ đã gõ" on.
    ScreenView view;
    if (!fixing && h->inlineAutocomplete && h->settings.reEditWord && k.kind == KeyKind::Char &&
        !h->session.wordActive() && addressBarViewForKey(inputBefore, view))
        sink.view = &view;
    bool eaten = false;
    if (!h->session.wantsKey(k)) {
        // Like the TIP: the session still hears a key it lets through ("=" ">" of a "=>"
        // shortcut key, boundaries for the engine's glued separators).
        h->session.noteKeyPassedBy(k);
        if (!fixing) {
            h->trail.after(k, h->session, false, false, false);
            return passKey(code, wp, lp, *kb, k);
        }
        h->trail.invalidate();
    } else {
        eaten = h->session.handleKey(k, sink);
    }
    if (sink.view && appLogging() && h->session.wordActive() && h->session.shown().size() > 1)
        hookLog("address bar: re-edit of the word before the caret (TIP's view, word length " +
                std::to_string(h->session.shown().size()) + ")");
    sink.view = nullptr;  // the next key types blind again
    if (sink.inputs.empty()) {
        h->trail.after(k, h->session, true, eaten, false);
        return eaten ? 1 : passKey(code, wp, lp, *kb, k);
    }
    // Edits + a key that should still reach the app: the key must come AFTER our
    // edits, so swallow it and replay it at the end of the batch.
    if (!eaten) {
        if (k.kind == KeyKind::Char) sink.addUnicode(static_cast<char16_t>(k.ch));
        else sink.addUserKey(*kb);
    }
    if (!h->breaker.allow(GetTickCount64(), static_cast<uint32_t>(sink.inputs.size()))) {
        splitDrop("rate breaker");
        dropWord();
        return CallNextHookEx(nullptr, code, wp, lp);
    }
    // Focus moved between the key and the injection: the edit belongs to another
    // window now — drop it, reset the word, let the key go. (#225) And have the window in
    // front evaluated: the words after this one are typed. Both handles go to the log.
    const uintptr_t fgAtInjection = reinterpret_cast<uintptr_t>(GetForegroundWindow());
    if (!injectionAllowed(fgAtInjection, reinterpret_cast<uintptr_t>(h->fgHwnd), false)) {
        splitDrop("foreground changed");
        dropWord();
        const bool asked = askResync(fgAtInjection);
        hookLog("foreground changed before injection: edit dropped, word reset " +
                foregroundMismatchLog(fgAtInjection, reinterpret_cast<uintptr_t>(h->fgHwnd),
                                      resyncNote(fgAtInjection, asked)));
        return CallNextHookEx(nullptr, code, wp, lp);
    }
    // A modifier pressed since the key (or AltGr) would turn our VK_BACK into Ctrl+Backspace
    // (BS 0x08 in terminals, delete-word elsewhere) / Alt+Backspace: drop the edit instead.
    if (!injectionModifiersSafe(GetAsyncKeyState(VK_CONTROL) < 0, GetAsyncKeyState(VK_MENU) < 0,
                                GetAsyncKeyState(VK_LWIN) < 0 || GetAsyncKeyState(VK_RWIN) < 0)) {
        dropWord();
        hookLog("modifier held at injection: edit dropped, word reset");
        return CallNextHookEx(nullptr, code, wp, lp);
    }
    // Java AWT (JetBrains): the text goes kSplitCorrectionDelayMs after the Backspaces, and
    // behind anything still pending (splitSubmit). Failure handling is splitSend's.
    if (h->splitHost) {
        const SendOutcome out = splitSubmit(sink.inputs);
        if (appLogging())
            hookLog(std::string("split correction: ") + std::to_string(sink.backspaces) + " backspaces, " +
                               std::to_string(sink.units) + " units, " + std::to_string(h->split.pendingChunks()) +
                               " chunk(s) waiting, key class " + std::to_string(static_cast<int>(k.kind)));
        if (out != SendOutcome::Ok) return out == SendOutcome::NothingSent ? CallNextHookEx(nullptr, code, wp, lp) : 1;
        h->trail.after(k, h->session, true, eaten, true);
        if (!h->split.busy()) verifyLatestEdit();  // else when the last chunk is out
        return 1;
    }
    const UINT total = static_cast<UINT>(sink.inputs.size());
    h->sending = true;
    const UINT sent = SendInput(total, sink.inputs.data(), sizeof(INPUT));
    h->sending = false;
    const SendOutcome out = classifySend(sent, total);
    if (appLogging())
        hookLog("SendInput " + std::to_string(sent) + "/" + std::to_string(total) + " events (" +
                           std::to_string(sink.backspaces) + " backspaces, " + std::to_string(sink.units) +
                           " units) key class " + std::to_string(static_cast<int>(k.kind)));
    if (out != SendOutcome::Ok) {
        // Blocked (UIPI, secure input) or cut short: the screen is unknown. This field
        // goes to composition (TIP) for the rest of the focus.
        dropWord();
        markNoDirect(h->fgThread, "SendInput refused");
        PostThreadMessageW(g_hookTid, kCmdDisableHere, 0, 0);
        return out == SendOutcome::NothingSent ? CallNextHookEx(nullptr, code, wp, lp) : 1;
    }
    h->trail.after(k, h->session, true, eaten, true);
    verifyLatestEdit();
    return 1;
}

LRESULT CALLBACK mouseProc(int code, WPARAM wp, LPARAM lp) {
    // (#207) A release may move the caret too (Chromium selects all on a focusing click).
    if (code == HC_ACTION && h && (wp == WM_LBUTTONUP || wp == WM_RBUTTONUP || wp == WM_MBUTTONUP))
        h->input.buttonUp(reinterpret_cast<const MSLLHOOKSTRUCT*>(lp)->time);
    if (code == HC_ACTION && h && (wp == WM_LBUTTONDOWN || wp == WM_RBUTTONDOWN || wp == WM_MBUTTONDOWN)) {
        h->input.buttonDown(reinterpret_cast<const MSLLHOOKSTRUCT*>(lp)->time);
        if (chordArmed()) {
            chordDisarm();  // a click between press and release is not a toggle
            PostThreadMessageW(g_hookTid, kCmdSyncHooks, 0, 0);  // watcher only: drop this hook
        }
        // Pending split text (JetBrains) goes now — best effort: it lands after this click.
        splitFlush({}, "click");
        dropWord();  // caret probably moved
        h->lastPress = reinterpret_cast<const MSLLHOOKSTRUCT*>(lp)->pt;
        h->lastPressTime = reinterpret_cast<const MSLLHOOKSTRUCT*>(lp)->time;
        h->lastPressRoot = rootAt(h->lastPress);
        h->lastPressKnown = true;
        guessPress(h->lastPress, h->lastPressRoot, false);  // (#225) ...into the address bar?
        h->arming.click(reinterpret_cast<const MSLLHOOKSTRUCT*>(lp)->time);
        h->resync.click();  // (#225) nothing is mid-word after a click
        publishArmed();
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

// Marks the focused field of `tid` NoDirect (the TIP composes there) and logs it.
void markNoDirect(DWORD tid, const char* why) {
    GUITHREADINFO gi = {};
    gi.cbSize = sizeof gi;
    HWND field = (tid && GetGUIThreadInfo(tid, &gi)) ? gi.hwndFocus : nullptr;
    if (!field) field = h ? h->fgHwnd : nullptr;
    if (field) SetPropW(field, kNoDirectProp, reinterpret_cast<HANDLE>(1));
    if (h && h->fgHwnd && field != h->fgHwnd) SetPropW(h->fgHwnd, kNoDirectProp, reinterpret_cast<HANDLE>(1));
    appLogDeferred("direct", std::string("direct mode -> composition for this field: ") + why);
}

// kDirectOnProp: the TIP stays out of a window only while this is set (handover ack).
void setAck(HWND w) {
    if (h->ackHwnd == w) return;
    if (h->ackHwnd) {
        RemovePropW(h->ackHwnd, kDirectOnProp);
        if (h->armedPublished) RemovePropW(h->ackHwnd, kDirectArmedProp);
    }
    h->armedPublished = 0;
    h->ackHwnd = w;
    // Value = our main window: the TIP ignores the ack once this app is gone (killed: no
    // cleanup), instead of leaving the field to nobody (app_policy.h propFromLiveApp).
    if (w) SetPropW(w, kDirectOnProp, reinterpret_cast<HANDLE>(g_mainWnd));
}

// (#206) kDirectArmedProp next to the ack: from when the hook types (app_policy.h
// hookTookKey). Written only when it changes — once per arming, never per key.
void publishArmed() {
    const uint32_t v = h->ackHwnd ? h->arming.published() : 0;
    if (v == h->armedPublished) return;
    if (v) SetPropW(h->ackHwnd, kDirectArmedProp, reinterpret_cast<HANDLE>(static_cast<uintptr_t>(v)));
    else RemovePropW(h->ackHwnd, kDirectArmedProp);
    h->armedPublished = v;
}

// The modifier keys the system reports held right now (chord_watch.h kKey* bits).
uint8_t systemModifierKeys() {
    static const struct { int vk; uint8_t key; } kKeys[] = {
        {VK_LSHIFT, kKeyLShift}, {VK_RSHIFT, kKeyRShift}, {VK_LCONTROL, kKeyLCtrl}, {VK_RCONTROL, kKeyRCtrl},
        {VK_LMENU, kKeyLAlt},    {VK_RMENU, kKeyRAlt},    {VK_LWIN, kKeyLWin},      {VK_RWIN, kKeyRWin},
    };
    uint8_t keys = 0;
    for (const auto& k : kKeys)
        if (GetAsyncKeyState(k.vk) < 0) keys |= k.key;
    return keys;
}

// Raw input (RIDEV_INPUTSINK: every key system-wide, posted — Windows does not wait for
// us): the Ctrl+Shift watcher's keys (chord_watch.h) and the hook watchdog's second key
// signal while the keyboard hook is installed.
void setRawInput(bool on) {
    if (on == h->rawInput || (on && !h->sink)) return;
    RAWINPUTDEVICE rid = {};
    rid.usUsagePage = 0x01;  // generic desktop
    rid.usUsage = 0x06;      // keyboard
    rid.dwFlags = on ? RIDEV_INPUTSINK : RIDEV_REMOVE;
    rid.hwndTarget = on ? h->sink : nullptr;  // RIDEV_REMOVE requires a null target
    if (RegisterRawInputDevices(&rid, 1, sizeof rid) || !on) h->rawInput = on;
    // Keys before this were not seen: start from what is held now, not armed.
    if (h->rawInput) h->rawWatch.start(systemModifierKeys());
}

void removeLowLevelHooks() {
    if (h->kbHook) UnhookWindowsHookEx(h->kbHook);
    if (h->mouseHook) UnhookWindowsHookEx(h->mouseHook);
    h->kbHook = h->mouseHook = nullptr;
}

void removeHooks() {
    removeLowLevelHooks();
    setRawInput(false);
}

WatchNeeds needs() {
    return watchNeeds(h->wanted, h->watchChord, chordArmed(), h->suspended, h->rawChord, h->ownForeground);
}
// Keyboard hook: typing (h->wanted), or the chord watcher in its "hook" mode; never while
// suspended.
bool hooksNeeded() { return needs().keyboard; }

void syncHooks() {
    // (#225) The watcher changes its source (our own window came to the front or left it,
    // with the hook typing there): what the other source armed is void.
    if (const bool alone = ownWindowNeedsHookAlone(h->wanted, h->ownForeground); alone != h->hookAlone) {
        h->hookAlone = alone;
        chordDisarm();
        if (appLogging())
            hookLog(alone ? "our own window in front: Raw Input off while the hook types there (Windows would not "
                            "call the keyboard hook); Ctrl+Shift read from the hook"
                          : "Raw Input back (the hook no longer types in a window of ours)");
    }
    const WatchNeeds n = needs();
    HINSTANCE inst = GetModuleHandleW(nullptr);
    if (n.keyboard && !h->kbHook) {
        h->kbHook = SetWindowsHookExW(WH_KEYBOARD_LL, keyboardProc, inst, 0);
        h->watchdog.hookInstalled(GetTickCount64());
        if (appLogging())
            hookLog(std::string(h->kbHook ? "keyboard hook installed (" : "keyboard hook NOT installed (") +
                    (h->wanted ? "typing" : "Ctrl+Shift watcher, hook mode") + ")");
    } else if (!n.keyboard && h->kbHook) {
        UnhookWindowsHookEx(h->kbHook);
        h->kbHook = nullptr;
        if (appLogging()) hookLog("keyboard hook removed");
    }
    if (n.mouse && !h->mouseHook) {
        h->mouseHook = SetWindowsHookExW(WH_MOUSE_LL, mouseProc, inst, 0);
    } else if (!n.mouse && h->mouseHook) {
        UnhookWindowsHookEx(h->mouseHook);
        h->mouseHook = nullptr;
    }
    setRawInput(n.rawInput);
    if (n.keyboard != h->watchdog.active()) h->watchdog.setActive(n.keyboard, GetTickCount64());
}

// The watchdog saw Windows drop the keyboard hook (LowLevelHooksTimeout): reinstall.
void reinstallHooks() {
    // (#225) Said in the log: "keyboard hook installed" alone read like a normal install.
    hookLog("keyboard hook saw no key for 1 s while Raw Input saw one: reinstalling");
    h->trail.invalidate();  // keys typed while the hook was gone were not seen
    removeLowLevelHooks();  // raw input stays: it is alive (it just told us)
    syncHooks();
    h->watchdog.hookInstalled(GetTickCount64());
}

void applyWanted(bool on) {
    h->trail.invalidate();
    if (on == h->wanted && (!hooksNeeded() || h->kbHook)) return;
    h->wanted = on;
    syncHooks();
    h->session.resetContext();
}

void configureSession(const Settings& s) {
    h->settings = s;
    SessionOptions o;
    // "Tự sửa từ phía trước" needs to read the text back (never blind): off here.
    o.engineFlags = s.engineFlags() & ~static_cast<uint32_t>(VTX_RETRO_ENGLISH);
    o.autoRestore = s.autoRestore;
    // Re-edit / re-open by reading the text back: impossible from here. "Sửa dấu từ đã gõ"
    // works by ⌫ only, from the hook's own trail (hook_reopen.h).
    o.reEditWord = false;
    o.shortcuts = &h->settings.shortcuts;
    // Bảng mã: TCVN3 (ABC) — the session encodes what it sends; never into our own windows.
    o.tcvn3 = tcvn3::appliesTo(s.outputTcvn3, h->ownForeground);
    h->session.configure(o);
    h->trail.setEnabled(s.reEditWord);
    h->trail.invalidate();
    h->session.setOutputMode(OutputMode::InPlace);
    const bool watch = chordWatcherWanted(parseSwitchHotkey(s.switchHotkey));
    const bool raw = chordWatchUsesRawInput(s.chordWatch);
    if (watch != h->watchChord || raw != h->rawChord) {
        h->watchChord = watch;
        h->rawChord = raw;
        chordDisarm();
        syncHooks();
        hookLog(!watch ? "Ctrl+Shift watcher off"
                       : raw ? "Ctrl+Shift watcher on (raw input, no permanent keyboard hook)"
                             : "Ctrl+Shift watcher on (keyboard hook)");
    }
}

// The Ctrl+Shift watcher on Raw Input (chord_watch.h): what keyboardProc did for it, after
// the key instead of in front of it. `injected`: no device behind the event (SendInput).
void rawChordKey(const RAWKEYBOARD& rk, bool down, bool injected) {
    const RawKey key = classifyRawKey(rk.VKey, rk.MakeCode, (rk.Flags & RI_KEY_E0) != 0, (rk.Flags & RI_KEY_E1) != 0);
    // The system's key state is only comparable when no later key is waiting behind this one.
    const bool caughtUp = key.kind == RawKeyKind::Modifier && !injected && HIWORD(GetQueueStatus(QS_RAWINPUT)) == 0;
    const RawChordWatcher::Result r = h->rawWatch.key(key, down, injected, caughtUp, caughtUp ? systemModifierKeys() : 0);
    if (r.completed) {
        const bool buttonHeld = GetAsyncKeyState(VK_LBUTTON) < 0 || GetAsyncKeyState(VK_RBUTTON) < 0 ||
                                GetAsyncKeyState(VK_MBUTTON) < 0;
        if (chordToggleAllowed(true, down, h->suspended, buttonHeld) && g_chordTarget)
            PostMessageW(g_chordTarget, g_chordMsg, 0, 0);  // decided on the UI thread
    }
    if (r.armedChanged) syncHooks();  // the mouse hook joins while Ctrl+Shift are held
}

// (#225) Some time after a foreground update (kForegroundSettleMs): the activation has
// settled. Is the hook's window the one in front? (The update may have named a window that
// was only passing; the last change of foreground may have raised no event.) Usually before
// the user's first key there: no word is lost.
void startSettleChecks() {
    h->settleStep = 0;
    if (h->sink) SetTimer(h->sink, kSettleTimer, kForegroundSettleMs[0], nullptr);
}
void settleTick() {
    KillTimer(h->sink, kSettleTimer);
    if (!h->suspended) {
        const uintptr_t fgNow = reinterpret_cast<uintptr_t>(GetForegroundWindow());
        if (askResync(fgNow) && appLogging())
            hookLog("foreground settled on another window than the hook's " +
                    foregroundMismatchLog(fgNow, reinterpret_cast<uintptr_t>(h->fgHwnd), ResyncNote::Requested));
    }
    if (++h->settleStep < sizeof kForegroundSettleMs / sizeof kForegroundSettleMs[0])
        SetTimer(h->sink, kSettleTimer, kForegroundSettleMs[h->settleStep], nullptr);
}

LRESULT CALLBACK sinkProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_TIMER && wp == kSplitTimer) {
        if (h) splitTick();
        return 0;
    }
    if (msg == WM_TIMER && wp == kSettleTimer) {
        if (h) settleTick();
        return 0;
    }
    if (msg == WM_INPUT && h && h->rawInput) {
        RAWINPUT ri;
        UINT sz = sizeof ri;
        if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &ri, &sz, sizeof(RAWINPUTHEADER)) != UINT(-1) &&
            ri.header.dwType == RIM_TYPEKEYBOARD) {
            const RAWKEYBOARD& rk = ri.data.keyboard;
            const bool down = !(rk.Flags & RI_KEY_BREAK);
            if (h->watchChord && chordOnRawInput() && !h->suspended) rawChordKey(rk, down, ri.header.hDevice == nullptr);
            // (#225) The hook does not type for its window (no keyboard hook then: no key is
            // seen there). If that window is not the one in front, the one in front may want
            // the hook: have it evaluated. After the key, never in front of it.
            if (down && !h->wanted && !h->suspended) {
                h->resync.unseen();  // a key the hook knows nothing about: a word may be half typed
                const uintptr_t fgNow = reinterpret_cast<uintptr_t>(GetForegroundWindow());
                if (askResync(fgNow) && appLogging())
                    hookLog("foreground window is not the hook's (hook not typing) " +
                            foregroundMismatchLog(fgNow, reinterpret_cast<uintptr_t>(h->fgHwnd), ResyncNote::Requested));
            }
            // Raw input sees every key; if the LL hook has not for a while, Windows removed it.
            if (down && hooksNeeded() && h->watchdog.rawKey(GetTickCount64())) reinstallHooks();
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

DWORD WINAPI hookThreadMain(void*) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    h = new HookState();
    WNDCLASSW wc = {};
    wc.lpfnWndProc = sinkProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"VietTelexHookSink";
    RegisterClassW(&wc);
    // Raw input is registered by syncHooks, only while a keyboard hook is installed.
    h->sink = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
    MSG msg;
    PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);  // create the queue
    SetEvent(g_hookReady);
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.hwnd == nullptr) {
            switch (msg.message) {
                case kCmdConfig: {
                    std::unique_ptr<Settings> s(reinterpret_cast<Settings*>(msg.lParam));
                    configureSession(*s);
                    break;
                }
                case kCmdForeground: {
                    std::unique_ptr<Foreground> f(reinterpret_cast<Foreground*>(msg.lParam));
                    const ForegroundUpdate up = foregroundUpdate(reinterpret_cast<uintptr_t>(h->fgHwnd), h->wanted,
                                                                 reinterpret_cast<uintptr_t>(f->hwnd));
                    const bool wasEngaged = up.keepArming;
                    if (!f->install || up.resetWord) splitDrop("foreground changed");
                    if (up.resetWord) {
                        // Another window: the word in progress is the old window's
                        // (applyWanted resets nothing while the hook stays installed).
                        dropWord();
                        h->session.resetContext();
                    }
                    h->splitHost = f->install && splitsCorrection(f->app.windowClass);
                    h->split.setPaced(h->splitHost && pacesEveryEdit(narrowAscii(f->app.identity)) ? &isKeyDownInput
                                                                                                    : nullptr);
                    h->fgExe = f->exe;
                    h->app = f->app;
                    h->fgThread = f->tid;
                    h->fgHwnd = f->hwnd;
                    h->direct = f->direct;
                    {
                        // Our own window (portable: the hook types in Settings too) stays Unicode.
                        DWORD pid = 0;
                        if (f->hwnd) GetWindowThreadProcessId(f->hwnd, &pid);
                        const bool own = pid == GetCurrentProcessId();
                        if (own != h->ownForeground) {
                            h->ownForeground = own;
                            if (h->settings.outputTcvn3) configureSession(Settings(h->settings));
                        }
                    }
                    applyWanted(f->install);
                    // (#225) A window of ours came to the front or left it: Raw Input goes /
                    // comes back (chord_watch.h ownWindowNeedsHookAlone) even when the hook
                    // stays installed (applyWanted then changes nothing).
                    syncHooks();
                    const bool typing = f->install && f->direct;
                    const bool inlineAc = typing && f->inlineAutocomplete;
                    if (inlineAc != h->inlineAutocomplete)
                        hookLog(inlineAc ? "address bar (inline autocomplete): replaces as U+202F + backspaces + text"
                                         : "address bar mode off");
                    h->inlineAutocomplete = inlineAc;
                    // (#225) The guess lives as long as the hook types in this window.
                    h->guessable = f->install && f->omniboxGuess;
                    if (!h->guessable || up.resetWord) guessClear("another window / hook not typing");
                    // A click on the address bar of a browser in the background brings the
                    // window to the front: that press came before this message.
                    HWND root = f->hwnd ? GetAncestor(f->hwnd, GA_ROOT) : nullptr;
                    if (h->guessable && up.resetWord && h->lastPressKnown &&
                        pressActivatedWindow(h->lastPressTime, GetTickCount(), root && h->lastPressRoot == root))
                        guessPress(h->lastPress, h->lastPressRoot, true);
                    setAck(typing ? root : nullptr);
                    if (!f->install) {
                        h->arming.disengaged();
                        h->adoption.drop();
                        h->input.reset();
                    } else if (!wasEngaged) {  // same window: keep state
                        h->arming.engaged(f->fresh, GetTickCount());
                        // (#225) Asked for by the hook itself, and nothing is mid-word there
                        // (no key since the foreground changed, or the last one was a
                        // boundary or a click): the hook types from the next key.
                        if (f->resync && h->resync.typesAtOnce()) h->arming.armNow(GetTickCount());
                        h->adoption.engaged(!f->fresh && f->adopt);
                        h->input.reset();  // (#207) no input seen since the hook engaged here
                    }
                    publishArmed();
                    // (#225) A foreground event: nothing typed there yet. Then look again
                    // once the activation has settled.
                    if (f->fresh) h->resync.foregroundChanged();
                    startSettleChecks();
                    break;
                }
                case kCmdDisableHere:
                    splitDrop("Direct stopped here");
                    h->trail.invalidate();
                    applyWanted(false);
                    setAck(nullptr);
                    h->arming.disengaged();
                    h->adoption.drop();
                    h->inlineAutocomplete = false;
                    guessClear("hook not typing");
                    hookLog("stopped for this field (Direct fell back to composition)");
                    break;
                case kCmdSuspend: {
                    const bool on = msg.wParam != 0;
                    if (on == h->suspended) break;
                    if (on) splitDrop("suspended");
                    h->suspended = on;
                    h->trail.invalidate();
                    guessClear("hook not typing");
                    chordDisarm();
                    h->session.resetContext();
                    h->adoption.drop();
                    // Unhooked while suspended (nothing to type, the chord is ignored). A
                    // resume mid-word: typing starts at the next boundary.
                    syncHooks();
                    if (!on && h->wanted) h->arming.engaged(false);
                    publishArmed();
                    hookLog(h->suspended ? "suspended (game / fullscreen): hooks removed" : "resumed");
                    break;
                }
                case kCmdSyncHooks: syncHooks(); break;
                case kCmdQuit: PostQuitMessage(0); break;
                default: break;
            }
            continue;
        }
        DispatchMessageW(&msg);
    }
    removeHooks();
    setAck(nullptr);
    if (h->sink) DestroyWindow(h->sink);
    delete h;
    h = nullptr;
    return 0;
}

// The hook thread starts the first time something needs a hook (the Ctrl+Shift watcher,
// a hook / Direct app in the foreground) and then stays. A new thread gets the current
// settings and suspend state first; foreground updates follow in order.
void ensureHookThread() {
    if (g_hookThread) return;
    g_hookReady = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_hookThread = CreateThread(nullptr, 0, hookThreadMain, nullptr, 0, &g_hookTid);
    if (g_hookThread && g_hookReady) WaitForSingleObject(g_hookReady, 2000);
    if (!g_hookThread) return;
    if (u) {
        auto* s = new Settings(u->settings);
        if (!PostThreadMessageW(g_hookTid, kCmdConfig, 0, reinterpret_cast<LPARAM>(s))) delete s;
    }
    if (g_suspendedUi) PostThreadMessageW(g_hookTid, kCmdSuspend, 1, 0);
}

// ---------------------------------------------------------------- UI thread
// Mandatory integrity RID of a process (0x2000 medium, 0x3000 high). False = unreadable.
bool integrityOf(HANDLE process, DWORD& rid) {
    HANDLE tok = nullptr;
    if (!OpenProcessToken(process, TOKEN_QUERY, &tok)) return false;
    BYTE buf[128];
    DWORD len = 0;
    bool ok = GetTokenInformation(tok, TokenIntegrityLevel, buf, sizeof buf, &len);
    if (ok) {
        auto* til = reinterpret_cast<TOKEN_MANDATORY_LABEL*>(buf);
        rid = *GetSidSubAuthority(til->Label.Sid, *GetSidSubAuthorityCount(til->Label.Sid) - 1);
    }
    CloseHandle(tok);
    return ok;
}

bool processIntegrity(DWORD pid, DWORD& rid) {
    bool known = false;
    if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
        known = integrityOf(p, rid);
        CloseHandle(p);
    }
    return known;
}

// (#225) The foreground window is a Chromium browser's own window: with no TIP telling the
// hook what the field is, the address bar is guessed (omnibox_guess.h).
bool guessesAddressBar() {
    return isChromiumBrowserWindowClass(u->fgApp.windowClass.c_str()) &&
           isChromiumNativeOmniboxBrowser(narrow(u->fgExe));
}

// Portable build (core/portable.h): no TIP behind the hook, so the hook types in EVERY app
// except "Luôn tiếng Anh" apps and password boxes, and stays out wherever the installed
// VietTelex keyboard (or another Vietnamese keyboard) is active. fgVietnamese re-checks the
// yield and the password box at each word start (Win+Space / Tab within one window).
void publishForegroundPortable(bool fresh, bool resync) {
    const AppMode mode = resolveAppMode(narrow(u->fgExe), u->settings.appModes);
    HWND fg = u->fgHwnd;  // (#225) the window u->fgApp describes
    DWORD pid = 0, fgRid = 0, ourRid = 0x2000;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    const bool known = processIntegrity(pid, fgRid);
    integrityOf(GetCurrentProcess(), ourRid);
    const bool yieldHere = portable::yields(fgTipProp(fg), fgYieldLangId(u->fgApp));
    const bool password = focusedPasswordField(u->fgThread);
    const portable::HookPlan plan = portable::hookPlan(mode, password, yieldHere);
    bool hookOn = plan.install;
    const char* why = hookOn ? (portableMode() ? "portable" : "hook typing") : yieldHere ? "Vietnamese keyboard active (yield)"
                                          : password  ? "password field"
                                                      : "always English";
    if (hookOn && !directUsable(known, fgRid, ourRid)) {
        hookOn = false;
        why = known ? "target integrity higher (UIPI)" : "target integrity unreadable";
        if (g_elevationNotify && !u->fgExe.empty() && !g_warnedExes.count(u->fgExe)) {
            g_warnedExes.insert(u->fgExe);
            g_elevationNotify(u->fgExe, false);
        }
    }
    if (appLogging())
        appLog("hook", "portable foreground " + narrowAscii(u->fgExe) + " class " + u->fgApp.windowClass + " -> " +
                           (hookOn ? "hook" : "no hook") + " (" + why + ")" + (fresh ? "" : " [mid-focus]") +
                           (resync ? " [resync]" : "") + u->fgNote);
    if (!hookOn && !g_hookThread) return;
    ensureHookThread();
    auto* f = new Foreground{u->fgApp, u->fgExe, u->fgThread, fg, hookOn, plan.direct, fresh};
    f->omniboxGuess = hookOn && guessesAddressBar();
    f->resync = resync;
    if (!PostThreadMessageW(g_hookTid, kCmdForeground, 0, reinterpret_cast<LPARAM>(f))) delete f;
}

void publishForeground(bool fresh, bool resync = false) {
    if (hookTyping()) return publishForegroundPortable(fresh, resync);  // portable, or hook mode (hook_mode.h)
    const AppMode mode = resolveAppMode(narrow(u->fgExe), u->settings.appModes);
    HWND fg = u->fgHwnd;  // (#225) as in the portable path
    DWORD pid = 0, fgRid = 0, ourRid = 0x2000;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    const bool known = processIntegrity(pid, fgRid);
    integrityOf(GetCurrentProcess(), ourRid);
    const bool direct = mode == AppMode::Direct || u->directFromTip;
    bool hookOn = mode == AppMode::HookFallback || direct;
    const char* why = hookOn ? "rule/handover" : "no hook rule";
    // A field already marked NoDirect keeps composing. A console's reported thread is
    // cmd's (no GUI info): check the window itself too.
    GUITHREADINFO gi = {};
    gi.cbSize = sizeof gi;
    HWND field = (u->fgThread && GetGUIThreadInfo(u->fgThread, &gi) && gi.hwndFocus) ? gi.hwndFocus : fg;
    if (direct && ((field && GetPropW(field, kNoDirectProp)) || (fg && GetPropW(fg, kNoDirectProp)))) {
        hookOn = false;
        why = "field marked NoDirect";
    }
    // UIPI: SendInput cannot reach a higher-integrity app. Direct simply does not run
    // there — the TIP (in-process) composes instead. Explicit hookFallback apps get the
    // one-time notice, since nothing else types for them.
    if (hookOn && !directUsable(known, fgRid, ourRid)) {
        hookOn = false;
        why = known ? "target integrity higher (UIPI)" : "target integrity unreadable";
        if (!direct && g_elevationNotify && !u->fgExe.empty() && !g_warnedExes.count(u->fgExe)) {
            g_warnedExes.insert(u->fgExe);
            g_elevationNotify(u->fgExe, false);
        }
    }
    if (appLogging()) {
        char rid[48];
        wsprintfA(rid, " integrity 0x%lx/0x%lx", fgRid, ourRid);
        appLog("hook", "foreground " + narrowAscii(u->fgExe) + " class " + u->fgApp.windowClass + " rule " +
                           std::to_string(static_cast<int>(mode)) + (u->directFromTip ? " +tip-handover" : "") +
                           (u->directFromTip && u->inlineAutocomplete ? " (address bar)" : "") +
                           " -> " + (hookOn ? (direct ? "DIRECT (hook types)" : "hookFallback") : "no hook") + " (" +
                           why + ")" + rid + (fresh ? "" : " [mid-focus]") + (resync ? " [resync]" : "") +
                           u->fgNote);
    }
    directVerifyFocusChanged();
    if (!hookOn && !g_hookThread) return;  // nothing to hook, and no hook thread to tell
    ensureHookThread();
    auto* f = new Foreground{u->fgApp, u->fgExe, u->fgThread, fg,          hookOn,
                             direct,   fresh,    u->adoptTyped, u->directFromTip && u->inlineAutocomplete};
    f->omniboxGuess = hookOn && !u->directFromTip && guessesAddressBar();  // the TIP knows its field
    f->resync = resync;
    if (!PostThreadMessageW(g_hookTid, kCmdForeground, 0, reinterpret_cast<LPARAM>(f))) delete f;
}

// `hwnd` becomes the window the UI thread's picture is about: the app described, and the
// window the hook thread is told (publishForeground). `eventWindow`: the window the
// foreground event named (null = no event), for the debug log.
void describeForeground(HWND hwnd, HWND eventWindow, HWND foregroundNow) {
    u->fgHwnd = hwnd;
    u->fgNote = foregroundWindowsLog(reinterpret_cast<uintptr_t>(hwnd), reinterpret_cast<uintptr_t>(eventWindow),
                                     reinterpret_cast<uintptr_t>(foregroundNow));
    u->fgApp = describeWindow(hwnd);
    u->fgExe = u->fgApp.identity;
    u->fgThread = u->fgApp.tid;
}

// The window now described is evaluated from scratch. `fresh`: a foreground change; false =
// asked for by the hook thread (`resync`), which then waits for a word boundary unless
// nothing is mid-word there.
void evaluateForeground(bool fresh, bool resync) {
    u->directFromTip = false;  // a new window: the TIP re-evaluates its field
    u->adoptTyped = false;
    u->inlineAutocomplete = false;
    publishForeground(fresh, resync);
}

// EVENT_SYSTEM_FOREGROUND for `hwnd` (or the window in front at start / on a settings
// change). (#225) ONE window is evaluated — described, checked, handed to the hook: the one
// in front now; the event's only when nothing is in front (direct_policy.h
// foregroundToEvaluate).
void onForeground(HWND hwnd) {
    if (!u) return;
    HWND now = GetForegroundWindow();
    HWND target = reinterpret_cast<HWND>(foregroundToEvaluate(
        reinterpret_cast<uintptr_t>(hwnd), hwnd && IsWindow(hwnd), reinterpret_cast<uintptr_t>(now)));
    if (!target) return;
    describeForeground(target, hwnd, now);
    evaluateForeground(true, false);
}

void CALLBACK winEventProc(HWINEVENTHOOK, DWORD event, HWND hwnd, LONG idObject, LONG, DWORD, DWORD) {
    if (event == EVENT_SYSTEM_FOREGROUND && idObject == OBJID_WINDOW) onForeground(hwnd);
}

}  // namespace

void hookConfigure(const Settings& s) {
    if (!u) u = new UiState();
    u->settings = s;
    debugContextApply(s);  // appSetLogging + the debug-log header
    if (g_hookThread) {
        auto* copy = new Settings(s);
        if (!PostThreadMessageW(g_hookTid, kCmdConfig, 0, reinterpret_cast<LPARAM>(copy))) delete copy;
    } else if (chordWatcherWanted(parseSwitchHotkey(s.switchHotkey))) {
        ensureHookThread();  // posts these settings
    }
    // Always watch the foreground: built-in Direct rules (consoles, terminals) exist.
    // Portable / hook mode: our own windows too (the welcome's try box, Settings' fields) —
    // there is no TIP to type in them. The setting can change the mode while running.
    if (u->fgHook && u->fgHookOwn != hookTyping()) {
        UnhookWinEvent(u->fgHook);
        u->fgHook = nullptr;
    }
    if (!u->fgHook) {
        u->fgHookOwn = hookTyping();
        u->fgHook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, winEventProc, 0, 0,
                                    WINEVENT_OUTOFCONTEXT | (u->fgHookOwn ? 0 : WINEVENT_SKIPOWNPROCESS));
    }
    // (#225) Nothing in front right now (an activation on its way): the window evaluated
    // last is evaluated again with the new settings; its foreground event follows.
    if (HWND now = GetForegroundWindow()) onForeground(now);
    else if (u->fgHwnd) publishForeground(false);
}

void hookSetDirectFromTip(bool on, bool adoptTyped, bool inlineAutocomplete) {
    if (!u || u->directFromTip == on) return;
    // (#225) A request comes from the TIP of the window in front. When that is not the window
    // evaluated last (its foreground event is late, or lost), describe it first: the handover
    // would go out with the previous app's description. No foreground window right now: the
    // window evaluated last stays (it used to go out as "no window": every edit dropped).
    // A release is about the window the handover was for: nothing to look up.
    if (on) {
        HWND now = GetForegroundWindow();
        if (foregroundMovedOn(reinterpret_cast<uintptr_t>(u->fgHwnd), reinterpret_cast<uintptr_t>(now)))
            describeForeground(now, nullptr, now);
    }
    u->directFromTip = on;
    u->adoptTyped = on && adoptTyped;
    u->inlineAutocomplete = on && inlineAutocomplete;
    appLog("hook", std::string("TIP handover: direct ") + (on ? "requested" : "released") +
                       (u->adoptTyped ? " (word in progress passed as typed)" : "") +
                       (u->inlineAutocomplete ? " (address bar)" : ""));
    publishForeground(false);
}

void hookSetElevationNotifier(void (*notify)(const std::wstring& exe, bool composes)) { g_elevationNotify = notify; }

// (#225) The TIP never asks for the hook in an app above us (#134), so publishForeground
// never saw the blocked handover: nothing was logged and no notice shown. The TIP now says
// so once per focus; checked against the foreground here (the message alone proves nothing),
// logged once per app, with the notice where composition misbehaves (Java AWT).
void hookNoteHandoverBlocked() {
    if (!u || u->fgExe.empty() || g_warnedExes.count(u->fgExe)) return;
    HWND fg = GetForegroundWindow();
    DWORD pid = 0, fgRid = 0, ourRid = 0x2000;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    const bool known = processIntegrity(pid, fgRid);
    integrityOf(GetCurrentProcess(), ourRid);
    if (directUsable(known, fgRid, ourRid)) return;  // not above us: nothing to say
    g_warnedExes.insert(u->fgExe);
    const bool notice = elevatedHandoverNotice(u->fgApp.windowClass);
    appLog("hook", "TIP handover blocked: " + narrowAscii(u->fgExe) + " class " + u->fgApp.windowClass +
                       " runs above VietTelex.exe (UIPI) -> the TIP composes there" +
                       (notice ? ", notice shown (Java AWT: composition may double words)" : ""));
    if (notice && g_elevationNotify) g_elevationNotify(u->fgExe, true);
}

void hookSetChordTarget(HWND wnd, UINT msg) {
    g_chordTarget = wnd;
    g_chordMsg = msg;
}

void hookSetResyncTarget(HWND wnd, UINT msg) {
    g_resyncTarget = wnd;
    g_resyncMsg = msg;
}

// (#225) The hook thread found that its window is not the one in front. Evaluate the
// window that is in front NOW, as a foreground change would (app mode, password box, yield,
// UIPI), except that the hook waits for a word boundary when a word may be half typed there.
HWND hookForegroundResync() {
    if (!u) return nullptr;
    HWND now = GetForegroundWindow();
    if (!now) return nullptr;  // activation on its way: the hook asks again at a later key
    if (now == u->fgHwnd) {
        // Already the window evaluated last (its update was on its way to the hook thread, or
        // never got there): tell the hook again; a TIP handover in this window stays.
        publishForeground(false, true);
        return nullptr;
    }
    describeForeground(now, nullptr, now);
    evaluateForeground(false, true);
    return now;
}

void hookDisableCurrentField() {
    if (g_hookTid) PostThreadMessageW(g_hookTid, kCmdDisableHere, 0, 0);
}

void hookSetSuspended(bool on) {
    g_suspendedUi = on;
    if (g_hookThread) PostThreadMessageW(g_hookTid, kCmdSuspend, on ? 1 : 0, 0);
}

void hookShutdown() {
    directVerifyShutdown();
    if (u && u->fgHook) UnhookWinEvent(u->fgHook);
    if (g_hookThread) {
        PostThreadMessageW(g_hookTid, kCmdQuit, 0, 0);
        WaitForSingleObject(g_hookThread, 2000);
        CloseHandle(g_hookThread);
        g_hookThread = nullptr;
    }
    appLogDrain();  // the hook thread's queued lines (debugFileFlush below them at exit)
    if (appLogging()) debugFileFlush();
    if (g_hookReady) CloseHandle(g_hookReady);
    g_hookReady = nullptr;
    delete u;
    u = nullptr;
}

}  // namespace vtx::app
