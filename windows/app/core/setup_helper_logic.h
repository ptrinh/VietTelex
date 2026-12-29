// setup_helper_logic.h — pure decisions of VietTelexSetupHelper.exe (the MSI's own helper,
// run from the Binary table so it exists before any file is installed). Unit-tested.
//
//   --quit-app          (immediate, as the user, before InstallValidate) ask every
//                       VietTelex.exe to close (WM_CLOSE to its hidden window), wait, then
//                       terminate only processes whose image name is VietTelex.exe.
//   --release-tip <dir>… (deferred, SYSTEM, after InstallInitialize and BEFORE the old
//                       product is removed) rename every in-use VietTelexTIP*.dll out of
//                       the way and schedule its deletion at the next reboot. The TIP is
//                       loaded into other apps and cannot be closed; renaming a loaded DLL
//                       is allowed, so MSI never meets a file in use and never asks for a
//                       reboot. Apps keep the old copy mapped until they exit; new
//                       processes load the new, version-named DLL.
#pragma once
#include <string>
#include <vector>

namespace vtx {

constexpr const wchar_t* kAppExeName = L"VietTelex.exe";
constexpr unsigned kQuitGraceMs = 3000;  // WM_CLOSE -> wait this long -> terminate

// Case-insensitive file-name match; only the exact app image may ever be terminated.
bool isAppImage(const std::wstring& imagePathOrName);

// TIP DLLs VietTelex has shipped: VietTelexTIP.dll, VietTelexTIP_arm64.dll,
// VietTelexTIP_x64.dll and the version-named VietTelexTIP_1_0_6.dll /
// VietTelexTIP_arm64_1_0_6.dll ... (case-insensitive, ".dll" only).
bool isTipDllName(const std::wstring& fileName);

// Leftover renamed copies: "<anything>.old" created by releaseName().
bool isReleasedLeftover(const std::wstring& fileName);

// "VietTelexTIP_1_0_6.dll" + stamp -> "VietTelexTIP_1_0_6.dll.<stamp>.old"
std::wstring releaseName(const std::wstring& fileName, unsigned long long stamp);

// Name of a released DLL parked in the TEMP folder until it can be deleted. `tag` keeps
// same-named DLLs of different install folders (x64 + x86 both hold
// VietTelexTIP_1_3_5.dll) apart: "VietTelexTIP_1_3_5.dll" + 1 + 42 ->
// "VietTelexTIP_1_3_5.dll.1.42.old". Still matches isReleasedLeftover().
std::wstring parkedName(const std::wstring& fileName, unsigned tag, unsigned long long stamp);

// Compares two volume roots as GetVolumePathNameW returns them ("C:\" vs "c:" -> true;
// case-insensitive, trailing separators ignored) for the TEMP folder and an install
// folder: a rename only works within one volume, so a different one means "park in place".
bool sameVolumeRoot(const std::wstring& rootA, const std::wstring& rootB);

// Uninstall: is this running image the app from one of the install folders? (Never any
// other process, and never a VietTelex.exe somewhere else, e.g. a portable copy.)
bool isInstalledAppImage(const std::wstring& imagePath, const std::vector<std::wstring>& installDirs);

// Version-stamped DLL base names for a release ("1.0.6" -> "_1_0_6"). Dots would break
// the ARM64X forwarder's module references, so they become underscores.
std::string versionSuffix(const std::string& version);

// Version encoded in a TIP DLL name: "VietTelexTIP_arm64_1_0_8.dll" -> "1.0.8";
// unversioned names (<= 1.0.5) -> "0". Empty when not a TIP DLL.
std::string tipDllVersion(const std::wstring& fileName);

// ReleaseTip only moves DLLs of this package's version or OLDER (`--max-version`): run
// from an old package being removed by a newer one, it must never touch the newer files,
// even where UPGRADINGPRODUCTCODE is not set (Wine's RemoveExistingProducts).
bool shouldRelease(const std::wstring& fileName, const std::string& maxVersion);

// Parses the helper's command line (already split into arguments).
struct HelperArgs {
    bool quitApp = false;
    bool releaseTip = false;
    bool uninstall = false;          // --remove=ALL (a real uninstall, not an upgrade)
    std::string maxVersion;          // --max-version X.Y.Z (empty = no limit)
    std::vector<std::wstring> dirs;  // --release-tip targets
};
HelperArgs parseHelperArgs(const std::vector<std::wstring>& argv);

// ---- the app comes back after an install that closed it (2.0.8) ---------------------------
// VM report: VietTelex.exe was running, `msiexec /i <newer>.msi /passive` — and afterwards
// it was not: QuitApp closes it (its files are replaced) and LaunchApp only runs with a
// full or reduced UI (UILevel >= 4, never on REINSTALL). winget and other quiet installers
// use /passive or /qn, so every such upgrade left the tray icon and the hook gone until the
// next sign-in. The MSI cannot hand a value from one EXE action to another, so:
//   QuitApp    (`--remove=[REMOVE] --quit-app`) leaves a mark in the user's registry when it
//              closed a running app and the run is not an uninstall;
//   SetupUser  (`--setup-user --ui=[UILevel] --reinstall=[REINSTALL]`, as the same user, at
//              the end) takes the mark away and starts the app in the background — unless
//              LaunchApp is about to start it (then that one opens Settings, as before).
// A normal start of the app also takes a stale mark away (an install that was cancelled).
constexpr const wchar_t* kRestartMarkKey = L"Software\\VietTelex";  // HKCU
constexpr const wchar_t* kRestartMarkValue = L"restartAfterInstall";  // REG_DWORD 1
// QuitApp: `closed` = running apps it asked to close.
bool marksRestartAfterInstall(int closed, bool uninstall);
// `--ui=<UILevel>` (2 none, 3 basic / passive, 4 reduced, 5 full; -1 = not given) and
// `--reinstall=<REINSTALL>` (anything but empty = a repair).
struct InstallRunArgs {
    int uiLevel = -1;
    bool reinstall = false;
};
InstallRunArgs parseInstallRunArgs(const std::vector<std::wstring>& argv);
// The MSI's LaunchApp condition: NOT REMOVE AND NOT REINSTALL AND UILevel >= 4.
bool launchAppRuns(const InstallRunArgs& run);
// SetupUser: start the app (in the background) now? Never from Active Setup (a sign-in:
// the Run entry starts it).
bool startsAppAfterInstall(bool restartMarked, const InstallRunArgs& run, bool activeSetup);

}  // namespace vtx

namespace vtx {

// Single-instance handoff (VietTelex.exe starting while another instance runs). The main
// window's title carries the version ("VietTelex 1.0.6"); instances from before 1.0.6
// titled it just "VietTelex". A NEWER exe must replace an older running one — otherwise
// the fresh LaunchApp after an upgrade only re-activates the old process (seen on real
// Windows: Settings still said 1.0.4 after installing 1.0.5).
enum class Handoff { PassToRunning, ReplaceRunning };
Handoff decideHandoff(const std::wstring& runningTitle, const std::string& ourVersion);
std::wstring mainWindowTitle(const std::string& version);  // "VietTelex <version>"

}  // namespace vtx

namespace vtx {

// In-app update handoff ("Kiểm tra cập nhật" -> signed MSI):
//   1. app starts `msiexec /i <msi>` and a DETACHED watcher (a copy of VietTelex.exe in
//      %TEMP%, so no installed file is held) with `--wait-install <msiexec pid>`;
//   2. app exits at once (tray icon removed, mutex released) — it is one of the files
//      the MSI replaces, so it must not wait;
//   3. the MSI's LaunchApp starts the NEW app, which opens Settings;
//   4. when msiexec exits the watcher starts the installed app if none is running (UAC
//      cancelled / install failed: the old version comes back instead of nothing).
constexpr const wchar_t* kWatcherFileName = L"VietTelex-update-watcher.exe";
// (2026-11) "Gỡ cài đặt VietTelex" uses the same watcher (`uninstall`: "--uninstall" added):
// a cancelled UAC prompt / MSI dialog brings the app back instead of leaving nothing
// running. After a real uninstall nothing is installed, so nothing starts; the watcher then
// writes no log (the folder was just erased: "gỡ sạch").
std::wstring watcherArgs(unsigned long msiexecPid, bool uninstall = false);
bool parseWaitInstallArg(const std::vector<std::wstring>& argv, unsigned long& pid);
bool parseWatcherUninstallArg(const std::vector<std::wstring>& argv);
// msiexec by its full path in the system folder (GetSystemDirectoryW), never by a bare name
// a search path could resolve elsewhere. "" when the folder is unknown.
std::wstring msiexecPath(const std::wstring& systemDir);
enum class AfterInstall { Nothing, LaunchInstalled };
// msiexec's exit code decides: 0 / 3010 / 1641 = success (the MSI's LaunchApp started the
// new app — never start another); anything else (1602 cancelled, 1603 failed, ...) =
// bring back whatever is still installed, if nothing is running. `exitKnown` false (the
// process could not be queried): only relaunch when no instance is running.
AfterInstall afterInstallAction(bool exitKnown, unsigned long exitCode, bool appAlreadyRunning,
                                bool installedExeExists);
bool msiexecSucceeded(unsigned long exitCode);
// Log files (under %LOCALAPPDATA%\VietTelex): msiexec's verbose log and the watcher's.
std::wstring updateLogName(const std::string& version);  // "update-1.1.0.log"
constexpr const wchar_t* kWatcherLogName = L"update-watcher.log";

}  // namespace vtx

namespace vtx {

// Hook fallback vs UIPI: a low-level hook in a medium-integrity VietTelex.exe cannot
// SendInput into a HIGHER-integrity (elevated / admin) foreground window — typing there
// silently fails. Warn once per app, non-modally. Integrity = mandatory-label RID
// (0x2000 medium, 0x3000 high, 0x4000 system); unknown (token unreadable) = higher.
bool hookNeedsElevationWarning(bool hookMode, bool fgIntegrityKnown, unsigned long fgIntegrity,
                               unsigned long ourIntegrity, bool alreadyWarned);

}  // namespace vtx
