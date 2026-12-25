// raise.h — typing into apps that run as administrator (#225). Pure decisions, unit-tested;
// the Win32 side is app/src/raise_win.cpp.
//
// The hook (Direct / hook fallback) cannot type into a window of a HIGHER integrity level
// than VietTelex.exe (UIPI). Two opt-in ways around it, both OFF by default, never both on:
//
//   uiAccessMode   VietTelex starts as VietTelexUia.exe: the same program linked with a
//                  manifest that says uiAccess="true". Windows gives such a process the
//                  right to drive input into elevated windows WITHOUT making it an
//                  administrator — but only if the file is Authenticode-signed with a chain
//                  to a trusted root and sits in a secure location (%ProgramFiles%, %WinDir%;
//                  policy "User Account Control: Only elevate UIAccess applications that are
//                  installed in secure locations", on by default). So: installed build only,
//                  never the portable zip, never an unsigned dev build.
//   adminAtStartup VietTelex starts through a scheduled task registered "run with highest
//                  privileges": one UAC consent when the switch is turned on, none at logon.
//                  Works for the installed and the portable build, for a user who is in the
//                  Administrators group. A keyboard tool running with the highest privileges
//                  is the bigger exposure: uiAccessMode is preferred where it works.
//
// Why exclusive: an elevated process already reaches everything uiAccess adds, so both on
// would only mean two start paths to keep consistent. Turning one on turns the other off;
// if both are ever found on (hand-edited registry), adminAtStartup wins.
//
// Zero cost when off: one settings read at start decides, nothing runs per key, no extra
// process exists. When on, the plain VietTelex.exe that autostart / the Start menu runs
// lives for a few milliseconds: it starts the raised instance and exits. If that start
// fails it stays, runs normally and says why (RaiseFailure) — typing never depends on it.
#pragma once
#include <string>
#include <vector>

#include "settings.h"

namespace vtx::app {

enum class RaiseMode { Off, UiAccess, Admin };
inline RaiseMode raiseMode(const Settings& s) {
    return s.adminAtStartup ? RaiseMode::Admin : s.uiAccessMode ? RaiseMode::UiAccess : RaiseMode::Off;
}
// A switch moved in Settings: turning one on turns the other off.
void setRaiseSwitch(Settings& s, bool Settings::*field, bool on);
inline bool isRaiseSwitch(bool Settings::*field) {
    return field == &Settings::uiAccessMode || field == &Settings::adminAtStartup;
}

// What this process is (read from its own token) and how it was started.
struct RaiseState {
    RaiseMode mode = RaiseMode::Off;
    bool portable = false;
    bool hasUiAccess = false;  // TokenUIAccess
    bool elevated = false;     // TokenElevation
    bool raisedArg = false;    // "--raised": started BY a raise attempt — never raises again
    bool appRunning = false;   // an instance already runs: hand over to it, start nothing
    bool oneShot = false;      // installer / uninstaller / helper invocations
};
enum class RaiseStart { Stay, RelaunchUiAccess, RunAdminTask };
RaiseStart planRaiseStart(const RaiseState& s);

// Started by a raise attempt, yet without what the mode promises (Windows started the
// uiAccess variant without the right; the task did not run elevated): say so once.
enum class RaiseFailure { None, UiAccessNotGranted, NotElevated };
RaiseFailure raiseOutcome(const RaiseState& s);

// ---- uiAccess: can the switch work on this machine? --------------------------------
enum class UiAccessBlock { None, Portable, NoVariant, NotSecureLocation, NotSigned };
UiAccessBlock uiAccessAvailability(bool portable, bool variantExists, bool secureLocation, bool signedTrusted);
// `dir` (the folder of VietTelexUia.exe) is %ProgramFiles%, %ProgramFiles(x86)% or %WinDir%,
// or below one of them. Case-insensitive, whole path components only; an empty root never
// matches. (Windows excludes a few user-writable subfolders of %WinDir%; an install never
// lands there, and Windows itself has the last word at launch.)
bool inSecureLocation(const std::wstring& dir, const std::wstring& programFiles, const std::wstring& programFilesX86,
                      const std::wstring& winDir);
constexpr const wchar_t* kUiAccessExeName = L"VietTelexUia.exe";
// The program everything outside this process is pointed at — startup entry, scheduled task,
// UAC helper, update watcher copy: always VietTelex.exe, also while the uiAccess variant
// runs. (The variant in a startup entry would keep its right with the switch off; a copy of
// it outside the secure folder does not start at all.)
std::wstring plainExePath(const std::wstring& runningExe);

// ---- admin: can the switch work for this user? --------------------------------------
// TOKEN_ELEVATION_TYPE: 1 = default (standard user, or UAC off), 2 = full, 3 = limited (an
// administrator running unelevated). Only an administrator can have a task "run with
// highest privileges" raise anything; for a standard user the task would run as before.
enum class AdminBlock { None, NotAdministrator };
AdminBlock adminAvailability(int elevationType, bool elevated);

// ---- the scheduled task --------------------------------------------------------------
// One task per user, at the root of the task library, named after the user's SID so two
// administrators of one PC never share (or delete) each other's.
constexpr const wchar_t* kAdminTaskPrefix = L"VietTelex elevated start (";
std::wstring adminTaskName(const std::wstring& userSid);
bool isAdminTaskName(const std::wstring& name);  // any user's: what uninstall removes
// Task Scheduler 1.2 XML. No trigger starts it: the normal autostart (or the user) starts
// VietTelex.exe, which runs the task and leaves. The one time trigger lies in the past and
// only carries the expiry: with DeleteExpiredTaskAfter the task removes ITSELF `endBoundary`
// (local ISO time, "2027-03-25T00:00:00") after the last elevated start renewed it — a
// portable folder deleted by hand leaves no task behind for good.
std::wstring adminTaskXml(const std::wstring& exePath, const std::wstring& userSid, const std::wstring& endBoundary);
constexpr int kAdminTaskLifeDays = 90;
// `schtasks /query /fo csv /nh` output -> the names (without the leading "\") of every
// user's VietTelex task. Tolerates quotes, CR LF and localized other columns.
std::vector<std::wstring> adminTasksInCsv(const std::wstring& csv);

}  // namespace vtx::app
