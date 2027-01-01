// foreground.h — who the foreground app is and whether it is in Vietnamese, for the hook
// and the tray (1.1.5), plus the per-app Việt/Anh store on the app side and the app's
// debug log. See direct_policy.h (hostIdentity, foregroundLanguage) and app_language.h.
#pragma once
#include <windows.h>

#include <string>

#include "hotkey.h"

namespace vtx::app {

struct FgApp {
    std::wstring identity;  // lower-case exe; consoles -> conhost.exe
    std::string windowClass;
    DWORD tid = 0;          // GetWindowThreadProcessId (a console's CLIENT thread)
    DWORD pid = 0;
    bool console = false;
};
FgApp describeWindow(HWND hwnd);

// Vietnamese for the hook / tray (TIP prop first; see foregroundLanguage()). Portable:
// the app's own memory unless it yields there (core/portable.h).
bool fgVietnamese(HWND fg, const FgApp& app);
// Debug log only, when fgVietnamese said no: why (direct_policy.h PassReason, as an int).
int fgPassReason(HWND fg, const FgApp& app);
// kTipLangProp on the window's root (1 VI, 2 EN, 0 none) and its thread's input language
// (LOWORD of GetKeyboardLayout, 0 unknown).
int fgTipProp(HWND fg);
unsigned fgLangId(const FgApp& app);
// Portable: the state of an app with no memory yet (!Settings::startEnglish).
void setPortableDefaultVietnamese(bool on);

// ---- hook typing (core/hook_mode.h) -------------------------------------------------------
// Measures Windows' text services once (the first call, on the UI thread, before any window of
// ours exists) and applies the `hookTyping` setting. Called at start and whenever the settings
// change; true when hookTyping() changed.
bool applyHookTyping(const std::string& setting);
// The hook types in every app: the portable build, or the installed build in hook mode. Every
// typing decision of the portable build asks this; where the settings live is portableMode().
// Any thread.
bool hookTyping();
// fgLangId for a "does a Vietnamese keyboard type there?" question (portable::yields,
// trayStateFor): 0 where text services cannot work (hook_mode.h yieldLangId).
unsigned fgYieldLangId(const FgApp& app);
// The mode and the measurement behind it, one line (debug-log header, --input-mode).
std::string inputModeLine();
// The thread's focused control is a classic Win32 password box (core/portable.h).
bool focusedPasswordField(DWORD tid);
// The thread's focused control: a classic password box, and / or a field its own process
// marked "keys as typed" (ime/core/app_policy.h kAsTypedProp). One GetGUIThreadInfo.
struct FocusedField {
    bool password = false;
    bool asTyped = false;
};
FocusedField focusedField(DWORD tid);
// Our own windows: this field takes its keys as typed (a program's file name, a shortcut's
// key) — the text service (installed) and the hook (portable) both leave it alone. Unmark
// before the window goes (WM_NCDESTROY).
void markFieldAsTyped(HWND field);
void unmarkFieldAsTyped(HWND field);

// HKCU\Software\VietTelex\AppLanguage\<identity>, default true (portable: settings.ini).
bool storedVietnamese(const std::wstring& identity);
void storeVietnamese(const std::wstring& identity, bool on);
// Rewrites %LOCALAPPDATA%\VietTelex\applang.txt from HKCU (AppContainers read it).
void mirrorAppLanguage();

// The Ctrl+Shift chord completed (hook_fallback.cpp watcher). When the foreground window
// is on ANOTHER keyboard (input_switch.h foreignChordAction): store Việt for that app and
// ask the window for the Vietnamese input language. True = requested (show "V").
bool activateVietTelexForChord(SwitchHotkey hotkey, bool suspended);

// debug.log (component = "app", "hook", "direct", "verify"); gated on settings.debugLogging.
void appSetLogging(bool on);
bool appLogging();
void appLog(const char* component, const std::string& msg);
// The keyboard hook's thread: the line is queued (with its time) and written by a pool
// thread, never inside the hook callback (core/log_queue.h). `component`: a string literal.
void appLogDeferred(const char* component, const std::string& msg);
// Writes every queued line now (app exit, after the hook thread stopped).
void appLogDrain();

std::string narrowAscii(const std::wstring& w);

}  // namespace vtx::app
