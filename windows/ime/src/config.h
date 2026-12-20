// config.h — process-wide TIP configuration: settings snapshot, this process's exe
// name / app mode, and the per-app Vietnamese/English memory.
//
// The TIP never parses the registry settings the app owns; it reads the binary
// snapshot %LOCALAPPDATA%\VietTelex\settings.bin (written by VietTelex.exe, readable
// from AppContainers). Reload is event-driven: activation, focus changes, and right
// after a menu command — a cheap file-time check, no timer, no polling thread.
#pragma once
#include <memory>
#include <string>

#include "app_policy.h"
#include "globals.h"
#include "settings.h"

namespace vtx::tip::config {

// Call from ActivateEx. `secure` = TF_TMAE_SECUREMODE (UAC / lock screen): defaults
// only, never touches user data.
void init(bool secure);

// Re-read settings.bin if its timestamp changed. Returns the settings generation
// (incremented on every successful change); callers take a new snapshot when it moves.
unsigned long refresh();
unsigned long generation();
// The current settings: an immutable snapshot shared by every thread manager of this
// process (never null). A reload makes a new one; holders keep theirs alive.
std::shared_ptr<const Settings> snapshot();

bool secureMode();
bool inAppContainer();
const std::string& exeName();  // lowercase, e.g. "notepad.exe"
AppMode appMode();             // resolved for exeName() with current overrides

// Per-app Vietnamese/English memory (default Vietnamese). Stored under
// HKCU\Software\VietTelex\AppLanguage\<exe> (DWORD) outside AppContainer/secure mode.
bool vietnamese();
void setVietnamese(bool on);
void reloadVietnamese();  // pick up a toggle made in another process of the same app
// The app a focused context belongs to, when the process is only a host (WebView2):
// per-app mode and Việt/Anh memory then follow that app. See appIdentity().
void setActiveApp(const std::wstring& exeBaseName);
// That app identity, lowercase (exeName() unless a WebView2 host follows its owner).
std::string activeApp();

// The #139 latch remembered across runs (session.h restoreAsyncLag): a web (async) store
// of the active app lagged in an earlier run. HKCU\Software\VietTelex\WebStoreLag\<exe>
// (DWORD 1); read once per app identity per process. AppContainer / secure desktop: never
// read or written (HKCU is off limits there) — such a host pays the first word per run,
// as before. A low-IL process that cannot write HKCU leaves it unremembered.
bool webStoreLagged();
void rememberWebStoreLag();

// Debug log (settings.debugLogging): %LOCALAPPDATA%\VietTelex\debug.log (debug_file.h),
// component "tip". Decisions, key classes and lengths only — never typed characters.
void log(const char* msg);
void log(const std::string& msg);
bool logging();

}  // namespace vtx::tip::config
