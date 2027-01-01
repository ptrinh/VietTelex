// hook_mode.h — the installed build typing with the keyboard hook in EVERY app, the way the
// portable build does (core/portable.h), instead of through its text service (TSF).
//
// Why: where Windows' text services do not run in the session, the text service is never
// loaded into any app: VietTelex installs, its windows open, and `tieengs` stays `tieengs`
// (first seen on a user-mode NT kernel running Windows 11's programs: the IMM part of win32k
// is absent and ctfmon is not started). The low-level keyboard hook and SendInput need neither.
//
// Decisions only (unit-tested on any OS); the Win32 side is app/src/foreground.cpp (the
// measurement, the state) and the `hookTyping()` branches in main.cpp, hook_fallback.cpp and
// welcome.cpp — each is the portable build's existing branch.
//
//   * Setting `hookTyping` (Settings → Chung → Hỗ trợ): "auto" (default), "on", "off".
//   * auto: the hook types everywhere only when text services cannot work in this session
//     (textServicesUsable). On a Windows where they work nothing changes: the text service
//     types, the hook only in Direct / hook apps as before.
//   * on: as the portable build on any Windows: the hook types wherever no Vietnamese
//     keyboard is the window's input method, and stays out where one is (the installed
//     VietTelex keyboard included), so a tone is never added twice.
//   * off: never (the text service only), whatever the measurement says.
#pragma once
#include <cstdint>
#include <string>

namespace vtx {

enum class HookTyping : uint8_t { Auto, On, Off };  // order == the Settings combo

inline HookTyping parseHookTyping(const std::string& s) {
    if (s == "on") return HookTyping::On;
    if (s == "off") return HookTyping::Off;
    return HookTyping::Auto;
}

inline const char* hookTypingName(HookTyping v) {
    switch (v) {
        case HookTyping::On: return "on";
        case HookTyping::Off: return "off";
        default: return "auto";
    }
}

// What VietTelex.exe measures once at start, on its UI thread (foreground.cpp measureInputStack).
// The defaults are a Windows where text services work.
struct InputStack {
    // The process is on the interactive window station (WSF_VISIBLE). A service / SSH session
    // has no input method at all (SM_IMMENABLED is 0 there on every Windows) and nobody types
    // in it: never a reason to change mode.
    bool interactive = true;
    // GetSystemMetrics(SM_IMMENABLED): win32k's input-method support is on for the session.
    // Without it neither imm32 nor msctf is started in a GUI thread, so no text service loads.
    bool immEnabled = true;
    // A window of this thread got its default IME window (ImmGetDefaultIMEWnd): the same fact
    // seen from the other side.
    bool imeWindow = true;
};

// Text services can type in this session. False only when BOTH measurements say no, on the
// interactive window station (measured 01/01/2027: Windows 11 desktop session 1 / true / true;
// the same machine over SSH, session 0: 0 / false / false; the user-mode NT kernel's desktop:
// 1 / false / false).
inline bool textServicesUsable(const InputStack& s) { return !s.interactive || s.immEnabled || s.imeWindow; }

// The hook types in every app (the portable build's typing path).
inline bool hookTypesEverywhere(bool portableBuild, HookTyping setting, bool servicesUsable) {
    if (portableBuild) return true;
    switch (setting) {
        case HookTyping::On: return true;
        case HookTyping::Off: return false;
        default: return !servicesUsable;
    }
}

// The keyboard language the hook yields to (portable::yields, trayStateFor): a Vietnamese
// keyboard selected in a window only types there when text services work. Where they do not,
// the installed VietTelex keyboard is often the window's language and types nothing: the hook
// must not wait for it.
inline unsigned yieldLangId(bool servicesUsable, unsigned fgLangId) { return servicesUsable ? fgLangId : 0; }

// One line for the debug-log header and `VietTelex.exe --input-mode <file>`.
inline std::string describeInputMode(bool portableBuild, HookTyping setting, const InputStack& s) {
    const bool usable = textServicesUsable(s);
    std::string out = hookTypesEverywhere(portableBuild, setting, usable) ? "hook types in every app" : "text service (TSF)";
    out += portableBuild ? " (portable build)" : std::string(" (hookTyping ") + hookTypingName(setting) + ")";
    out += std::string("; text services ") + (usable ? "usable" : "NOT usable") + ": interactive " +
           (s.interactive ? "1" : "0") + ", SM_IMMENABLED " + (s.immEnabled ? "1" : "0") + ", default IME window " +
           (s.imeWindow ? "1" : "0");
    return out;
}

}  // namespace vtx
