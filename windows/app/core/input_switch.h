// input_switch.h — what Settings says about remembering Việt/Anh per app (1.1.5).
//
// Two different mechanisms, depending on how the user switches:
//   * in-TIP switch (Ctrl+Shift, Alt+Z, tray): VietTelex remembers Việt/Anh per app
//     itself (app_language.h);
//   * Windows input source (Win+Space, the taskbar VIE/ENG button, VietTelex <-> ENG):
//     Windows decides. Per-app memory is its "Let me use a different input method for
//     each app window" option = SystemParametersInfo(SPI_GET/SETTHREADLOCALINPUTSETTINGS)
//     (documented since Windows 8; stored per user, default off = one input method for
//     the whole session).
// Pure; unit-tested. The Win32 side is in settings_window.cpp.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

#include "hotkey.h"

namespace vtx {

enum class PerAppInput { On, Off, Unknown };

// SPI_GETTHREADLOCALINPUTSETTINGS result -> state (call failed = Unknown).
inline PerAppInput perAppInputFromSpi(bool callSucceeded, int value) {
    if (!callSucceeded) return PerAppInput::Unknown;
    return value ? PerAppInput::On : PerAppInput::Off;
}

// Which sentence describes the switch-hotkey choice.
enum class HotkeyNote {
    TipRemembers,     // Ctrl+Shift / Alt+Z: VietTelex remembers per app
    WindowsPerApp,    // Win+Space or Off, Windows option on: each app window keeps its own
    WindowsGlobal,    // Win+Space or Off, Windows option off: one input method everywhere
    WindowsUnknown,   // …option unreadable
};
HotkeyNote hotkeyNote(SwitchHotkey h, PerAppInput windows);

// What a click on the "per-app input method (Windows)" switch does. Windows' value could not
// be read: its own page.
enum class PerAppAction { Disable, Enable, OpenSettings };
inline PerAppAction perAppAction(PerAppInput s) {
    return s == PerAppInput::On ? PerAppAction::Disable
                                : s == PerAppInput::Off ? PerAppAction::Enable : PerAppAction::OpenSettings;
}
// After the attempt, re-read: not what was asked for -> open Windows Settings instead.
inline bool perAppNeedsSettingsPage(bool wanted, PerAppInput afterSet) {
    return afterSet != (wanted ? PerAppInput::On : PerAppInput::Off);
}

// Windows Settings page holding "Advanced keyboard settings" (Windows 10 1803+ and 11:
// Typing; the option itself is under Advanced keyboard settings there).
constexpr const wchar_t* kTypingSettingsUri = L"ms-settings:typing";

// ---- Ctrl+Shift while ANOTHER keyboard is active (2026-10 field report) ---------------
// "Mở ứng dụng lên thì phải Win+Space về VietTelex rồi mới Ctrl+Shift được": the Ctrl+Shift
// chord is recognised inside the TIP's key sink, which only runs while VietTelex is the
// window's active input profile. With "different input method for each app window" on
// and another keyboard (ENG) as Windows' default input method, every new window starts on
// ENG and the chord does nothing. Two fixes:
//   1. (root cause, one click, with consent) make VietTelex Windows' default input method
//      — SetDefaultLayoutOrTip (input.dll) — so new windows start in VietTelex;
//   2. (always) VietTelex.exe watches the Ctrl+Shift chord with its low-level hook (observe
//      only, never eats a key) and, when the foreground window is NOT in VietTelex, asks
//      that window to switch to the Vietnamese input language (WM_INPUTLANGCHANGEREQUEST,
//      what the taskbar language indicator does) and stores Việt for the app.
constexpr unsigned kLangViVN = 0x042A;

// Held modifier set (hotkey.h kMod* bits) after a low-level key event: `before` = state
// read with GetAsyncKeyState (not yet updated for this event), `vk` = the event's key.
uint8_t chordHeldAfter(uint8_t before, unsigned vk, bool down);
bool isChordModifierVk(unsigned vk);

// Install the observe-only chord watcher? Only for the Ctrl+Shift choice (Alt+Z is a
// PreserveKey of the TIP — eating it in other keyboards would break apps' Alt+Z).
inline bool chordWatcherWanted(SwitchHotkey h) { return h == SwitchHotkey::CtrlShift; }

// (2026-12: superseded by chord_watch.h watchNeeds — the watcher reads Raw Input and the
// keyboard hook is in only while it types; this is its "hook" mode, rawChord = false.)
// Which low-level hooks VietTelex.exe's hook thread keeps installed (2026-10 perf audit H1).
//   keyboard: typing (hook / Direct mode) or the observe-only chord watcher;
//   mouse:    typing (a click resets the word), or — for the watcher alone — ONLY while
//             Ctrl+Shift are held together (chord armed: a click then cancels the toggle).
//             A permanent WH_MOUSE_LL woke the high-priority hook thread on every mouse
//             move for every default install.
//   suspended (game / fullscreen / Chế độ game): nothing — every key passes anyway and the
//             chord is ignored there (foreignChordAction).
// Raw input (the hook watchdog's second key signal) is registered exactly while the
// keyboard hook is.
struct HookNeeds {
    bool keyboard = false;
    bool mouse = false;
};
inline HookNeeds hookNeeds(bool typing, bool watchChord, bool chordArmed, bool suspended) {
    HookNeeds n;
    if (suspended) return n;
    n.keyboard = typing || watchChord;
    n.mouse = typing || (watchChord && chordArmed);
    return n;
}

// The watcher saw the chord complete (ModifierChord::note returned true). Toggle only on
// the release, outside games, and with no mouse button held (Ctrl+Shift+drag / click
// selection — a click that arrived before the mouse hook was in).
inline bool chordToggleAllowed(bool completed, bool keyDown, bool suspended, bool mouseButtonHeld) {
    return completed && !keyDown && !suspended && !mouseButtonHeld;
}

//   RelayToTip (#225): the TIP is active there. It toggles by itself where the app shows it the
//   keys; Chromium / Electron do not, so it is always told, and drops the repeat (hotkey.h
//   ChordEcho).
enum class ForeignChord { Ignore, ActivateVietTelex, RelayToTip };
// The chord completed. `tipProp` = kTipLangProp on the foreground root (1/2 = the TIP is
// active there), `fgLangId` = LOWORD(GetKeyboardLayout(thread)) of
// the foreground thread (0 = unknown), `suspended` = game / fullscreen / Chế độ game.
// Both TIP signals must say "not VietTelex" — a UWP CoreWindow carries the prop on a
// different root than the frame, and its thread layout is still vi-VN.
ForeignChord foreignChordAction(SwitchHotkey h, int tipProp, unsigned fgLangId, bool suspended);

// ---- ITfInputProcessorProfileMgr::ActivateProfile flags (2.0.8) ---------------------------
// The Windows SDK's msctf.h values. The mingw-w64 header the release is built with does not
// define them, and the fallback written for it had TF_IPPMF_FORSESSION = 0x00000001 — that
// is TF_IPPMF_ENABLEPROFILE. So "select VietTelex for the session" never asked for the
// session: it enabled the profile and marked it for the calling thread only (first start
// after install on a machine with an English keyboard: the welcome's try box stayed ENG
// until Win+Space; installed 2.0.7).
constexpr uint32_t kIppmfForProcess = 0x10000000;
constexpr uint32_t kIppmfForSession = 0x20000000;
constexpr uint32_t kIppmfEnableProfile = 0x00000001;
constexpr uint32_t kIppmfDisableProfile = 0x00000002;
// "If the current input language does not match the profile's, only MARK the profile: it is
// activated when that language is switched to" (without it the call fails in that case).
// So on an English keyboard ActivateProfile switches nothing by itself and still returns
// S_OK: the language switch has to follow (WM_INPUTLANGCHANGEREQUEST, welcomeSelectStep).
constexpr uint32_t kIppmfDontCareCurrentInputLanguage = 0x00000004;
// What selectVietTelexForSession / activateLayoutForSession pass: for the session, and no
// failure when another language is current. Never ENABLE/DISABLE: the user's list is
// changed only by InstallLayoutOrTip (addKeyboardForUser), never as a side effect.
constexpr uint32_t sessionSelectFlags() { return kIppmfForSession | kIppmfDontCareCurrentInputLanguage; }

// ---- the welcome window selects VietTelex once it is in front (2.0.8) -----------------------
// planKeyboardAtStart's "select" runs before any window of ours exists: on a machine whose
// current input language is English it can only mark the profile (above), and
// SetDefaultLayoutOrTip is for threads started later. The first thing the user does is type
// in the welcome's try box — "tieengs vieetj" stayed raw there until Win+Space.
// Once the welcome window is active, on its own thread: mark the profile again, then ask
// Windows for the Vietnamese input language in the try box (the taskbar button's own
// message), and CHECK: the text service puts kTipLangProp on the window it is active in.
// `tipActiveHere` = that property is on the welcome window; `requests` = language requests
// made so far (each followed by a short wait). After kWelcomeSelectRequests without the
// text service showing up the window says so and offers the action (a button + Win+Space) —
// it never claims "ready" over a keyboard that is still English.
// Portable: no text service; the hook types in the box whatever the keyboard.
enum class WelcomeSelect { Done, Request, AskUser };
constexpr int kWelcomeSelectRequests = 3;
constexpr unsigned kWelcomeSelectWaitMs = 350;  // between a request and its check
constexpr WelcomeSelect welcomeSelectStep(bool portable, bool tipActiveHere, int requests) {
    return portable || tipActiveHere ? WelcomeSelect::Done
                                     : requests < kWelcomeSelectRequests ? WelcomeSelect::Request
                                                                         : WelcomeSelect::AskUser;
}

// The input-locale handle to request for Vietnamese: the first HKL of the user's list whose
// language is vi-VN (GetKeyboardLayoutList), 0 = VietTelex/Vietnamese is not in the list.
uintptr_t pickVietnameseHkl(const uintptr_t* hkls, size_t count);
// (2.0.8, welcome window) The same, preferring VietTelex's own input locale when Windows'
// Vietnamese keyboard is loaded too (what an older uninstall left in the session): the
// Vietnamese language over VietTelex's substitute layout (registration.h kSubstituteLayout,
// the US keyboard) — low word 0x042A, high word the layout's. Else the first Vietnamese one.
uintptr_t pickVietTelexHkl(const uintptr_t* hkls, size_t count, uint32_t substituteLayout);

// "Make VietTelex the default input method" card (Kiểu gõ page). `defaultLangId` =
// LOWORD of SPI_GETDEFAULTINPUTLANG (0 = unknown). Only for the in-TIP hotkeys: with
// Win+Space the user switches through Windows anyway.
enum class DefaultInputAdvice { None, MakeVietTelexDefault };
DefaultInputAdvice defaultInputAdvice(SwitchHotkey h, unsigned defaultLangId);
// SetDefaultLayoutOrTip profile-list string "0x042A:{CLSID}{PROFILE}" (documented format).
std::string defaultLayoutOrTipSpec(unsigned langId, const std::string& clsid, const std::string& profile);

// ---- "Override for default input method" (Windows 8+; field report 1.3.14) -------------
// Windows Settings → Typing → Advanced keyboard settings → "Override for default input
// method": the keyboard every new window starts with, whatever the language order. The
// reporter (Windows 10, fresh 1.3.14) still had to pick "Vietnamese - VietTelex" there by
// hand after SetDefaultLayoutOrTip. Windows keeps it in
// HKCU\Control Panel\International\User Profile, value InputMethodOverride, as
// "<LANGID>:{CLSID}{PROFILE}" (what the documented Set-WinDefaultInputMethodOverride cmdlet
// stores). The app writes that value itself and never starts a shell: a hidden shell
// launch got the exe removed by antivirus heuristics (issue #157).
std::string inputMethodOverrideSpec(unsigned langId, const std::string& clsid, const std::string& profile);
enum class OverrideState {
    None,       // no override: the first language's default keyboard
    VietTelex,  // the override is VietTelex
    Other,      // another keyboard (e.g. Windows' own Vietnamese one) is forced as default
};
// `present` = the registry value exists. Case-insensitive; "0x" and a trailing ';' tolerated.
OverrideState overrideState(bool present, const std::string& value, unsigned langId, const std::string& clsid,
                            const std::string& profile);
// The Kiểu gõ card with the override known: VietTelex there -> nothing to offer; another
// keyboard forced -> offer (even when that keyboard is a Vietnamese one: the default
// language is then vi-VN although VietTelex is not what new windows get); none -> by
// language as before.
DefaultInputAdvice defaultInputAdvice(SwitchHotkey h, unsigned defaultLangId, OverrideState o);

// Welcome window: pre-tick "make VietTelex the default input method"? Same rule as the
// Kiểu gõ card — a fresh install leaves Windows on the old keyboard (ENG), and a user
// coming from a hook-based input method has never needed Win+Space, so nothing types Vietnamese until it is switched.
inline bool welcomeOffersDefaultInput(SwitchHotkey h, unsigned defaultLangId) {
    return defaultInputAdvice(h, defaultLangId) == DefaultInputAdvice::MakeVietTelexDefault;
}

// ---- Windows' own Ctrl+Shift (2026-10 field report, user of another input method) -----------------------
// "Không gõ được tiếng Việt, không chuyển được Việt/Anh dù đã đặt Ctrl+Shift." Windows has
// two input hotkeys of its own, in HKCU\Keyboard Layout\Toggle (REG_SZ "1".."4"):
//   "Language Hotkey" (older builds: "Hotkey")  between input languages   (VIE <-> ENG)
//   "Layout Hotkey"                              between keyboards of one language
// 1 = Left Alt+Shift, 2 = Ctrl+Shift, 3 = not assigned, 4 = grave accent (`).
// Defaults when a value is absent: language = Left Alt+Shift, layout = Ctrl+Shift.
// With VietTelex's Ctrl+Shift:
//   * language = Ctrl+Shift: one press flips VietTelex Việt->Anh AND Windows VIE->ENG; the
//     next press brings VIE back with VietTelex still in Anh (remembered per app). The
//     taskbar says VIE and nothing types Vietnamese.
//   * layout = Ctrl+Shift (the default) and another Vietnamese keyboard in the list
//     (Microsoft Vietnamese Telex, the legacy layout): the press also jumps from VietTelex
//     to that keyboard.
// Fix (only on the user's click): move Windows' hotkeys off Ctrl+Shift, then
// SystemParametersInfo(SPI_SETLANGTOGGLE) so Windows re-reads them (documented).
enum class WinToggle : uint8_t { AltShift = 1, CtrlShift = 2, None = 3, Grave = 4 };
// One registry value; `present` false (missing) or anything but "1".."4" -> `dflt`.
WinToggle parseWinToggle(bool present, const std::string& value, WinToggle dflt);
const char* winToggleValue(WinToggle t);  // "1".."4"

struct WinToggles {
    WinToggle language = WinToggle::AltShift;
    WinToggle layout = WinToggle::CtrlShift;
};
// From the raw values: "Language Hotkey" wins over the legacy "Hotkey".
WinToggles readWinToggles(bool hasLanguage, const std::string& language, bool hasLegacy, const std::string& legacy,
                          bool hasLayout, const std::string& layout);

enum class WinHotkeyClash { None, LanguageSwitch, LayoutSwitch };
WinHotkeyClash winHotkeyClash(SwitchHotkey ours, const WinToggles& w, bool otherVietnameseKeyboard);

// The values to write: Ctrl+Shift between languages -> Left Alt+Shift (Windows' default);
// a Ctrl+Shift layout hotkey, or one now equal to the language hotkey -> not assigned.
struct WinToggleFix {
    bool changeLanguage = false;
    WinToggle language = WinToggle::AltShift;
    bool changeLayout = false;
    WinToggle layout = WinToggle::None;
};
WinToggleFix winToggleFix(const WinToggles& w);

}  // namespace vtx
