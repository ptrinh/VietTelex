#include <cstdio>
#include <vector>

#include "app_messages.h"
#include "breaker.h"
#include "test.h"
#include "text_action_logic.h"
#include "text_tool_ipc.h"
#include "update_check.h"

using namespace vtx;

TEST(version_compare) {
    CHECK(compareVersions("0.10.0", "0.9.3") > 0);
    CHECK(compareVersions("1.0", "1.0.0") == 0);
    CHECK(compareVersions("1.0.1", "1.0") > 0);
    CHECK(compareVersions("0.1.0", "0.1.0.1") < 0);
    CHECK(isNewer("0.2.0", "0.1.9"));
    CHECK(!isNewer("0.1.0", "0.1.0"));
}

TEST(stable_json_windows_object) {
    const char* j = R"({
      "version": "1.7.12",
      "url": "https://github.com/ptrinh/viettelex/releases/tag/v1.7.12",
      "build": 108,
      "windows": { "version": "0.2.0",
                   "x64": "https://github.com/ptrinh/viettelex/releases/download/win-v0.2.0/VietTelex-0.2.0-x64.msi",
                   "arm64": "https://github.com/ptrinh/viettelex/releases/download/win-v0.2.0/VietTelex-0.2.0-arm64.msi",
                   "notes": "https://github.com/ptrinh/viettelex/releases/tag/win-v0.2.0" }
    })";
    WindowsRelease r;
    CHECK(parseStableJson(j, r));
    CHECK_EQ(r.version, std::string("0.2.0"));
    CHECK(isTrustedDownloadUrl(r.x64));
    CHECK(isTrustedDownloadUrl(r.arm64));
}

TEST(stable_json_without_windows_is_no_update) {
    WindowsRelease r;
    CHECK(!parseStableJson(R"({"version":"1.7.12","url":"x","build":108})", r));
    CHECK(!parseStableJson(R"({"windows": {"x64":"a"}})", r));
    CHECK(!parseStableJson("garbage", r));
    // "windows" appearing inside a string value is not the key.
    CHECK(!parseStableJson(R"({"url":"\"windows\" soon"})", r));
}

TEST(download_url_allowlist) {
    CHECK(!isTrustedDownloadUrl("http://github.com/ptrinh/viettelex/releases/download/a.msi"));
    CHECK(!isTrustedDownloadUrl("https://evil.example/VietTelex.msi"));
    CHECK(!isTrustedDownloadUrl("https://github.com/ptrinh/viettelex/releases/download/../../x"));
    CHECK(!isTrustedDownloadUrl("https://viettelex.com.evil.example/a.msi"));
}

TEST(rate_breaker_trips_and_recovers) {
    RateBreaker b(10, 100, 1000);
    CHECK(b.allow(0, 5));
    CHECK(b.allow(10, 5));
    CHECK(!b.allow(20, 1));    // 11 > 10 inside the window
    CHECK(b.tripped(500));
    CHECK(!b.allow(900, 1));
    CHECK(b.allow(1100, 1));   // cooldown over
    CHECK_EQ(b.trips(), 1u);
    CHECK(b.allow(1300, 10));  // new window
}

#include "uninstall.h"

TEST(uninstall_guid_validation) {
    CHECK(isGuidString("{4822CAE4-A773-47FC-A9E1-30E16D0A6F4C}"));
    CHECK(isGuidString("{4822cae4-a773-47fc-a9e1-30e16d0a6f4c}"));
    CHECK(!isGuidString("4822CAE4-A773-47FC-A9E1-30E16D0A6F4C"));
    CHECK(!isGuidString("{4822CAE4-A773-47FC-A9E1-30E16D0A6F4C} & calc"));
    CHECK(!isGuidString("{4822CAE4XA773-47FC-A9E1-30E16D0A6F4C}"));
    CHECK(!isGuidString(""));
}

TEST(uninstall_product_lookup) {
    const std::string x64 = "{68939A18-0B26-465E-BE51-F6F903FA4999}";
    const std::string arm = "{39889E85-E65B-46F3-B083-185FE3FDC31D}";
    std::vector<std::string> asked;
    RelatedProducts fake = [&](const std::string& up) {
        asked.push_back(up);
        if (up == kUpgradeCodeX64) return std::vector<std::string>{"garbage", x64};
        if (up == kUpgradeCodeArm64) return std::vector<std::string>{arm};
        return std::vector<std::string>{};
    };
    CHECK_EQ(findInstalledProductCode(fake, false), x64);  // invalid entries skipped
    CHECK_EQ(asked.front(), std::string(kUpgradeCodeX64));
    asked.clear();
    CHECK_EQ(findInstalledProductCode(fake, true), arm);
    CHECK_EQ(asked.front(), std::string(kUpgradeCodeArm64));
    RelatedProducts none = [](const std::string&) { return std::vector<std::string>{}; };
    CHECK(findInstalledProductCode(none, false).empty());  // dev build -> Settings fallback
}

TEST(uninstall_command_line) {
    CHECK_EQ(uninstallParameters("{68939A18-0B26-465E-BE51-F6F903FA4999}"),
             std::string("/x {68939A18-0B26-465E-BE51-F6F903FA4999}"));
    CHECK(uninstallParameters("{bad}").empty());
}

TEST(version_display_strips_build_field) {
    CHECK_EQ(versionForDisplay("1.0.4.0"), std::string("1.0.4"));
    CHECK_EQ(versionForDisplay("1.0.0.0"), std::string("1.0.0"));
    CHECK_EQ(versionForDisplay("1.2.3.4"), std::string("1.2.3.4"));
    CHECK_EQ(versionForDisplay("1.0.4"), std::string("1.0.4"));
    CHECK_EQ(versionForDisplay("2.0"), std::string("2.0"));
}

#include "setup_helper_logic.h"

TEST(helper_only_terminates_the_app_image) {
    CHECK(isAppImage(L"C:\\Program Files\\VietTelex\\VietTelex.exe"));
    CHECK(isAppImage(L"viettelex.EXE"));
    CHECK(!isAppImage(L"C:\\Windows\\explorer.exe"));
    CHECK(!isAppImage(L"VietTelexSetupHelper.exe"));
    CHECK(!isAppImage(L"VietTelex.exe.bak"));
}

TEST(helper_tip_dll_names) {
    for (const wchar_t* n : {L"VietTelexTIP.dll", L"VietTelexTIP_arm64.dll", L"VietTelexTIP_x64.dll",
                             L"VietTelexTIP_1_0_6.dll", L"viettelextip_arm64_1_0_6.DLL", L"VietTelexTIP_x64_2_10_0.dll",
                             L"C:\\Program Files\\VietTelex\\VietTelexTIP_1_0_6.dll"})
        CHECK(isTipDllName(n));
    for (const wchar_t* n : {L"VietTelex.exe", L"VietTelexTIP.dll.123.old", L"VietTelexTIPx.dll", L"VietTelexTIP_.dll",
                             L"VietTelexTIP_1.0.6.dll", L"VietTelexTIP_arm.dll", L"other.dll"})
        CHECK(!isTipDllName(n));
    CHECK(isReleasedLeftover(L"VietTelexTIP.dll.42.old"));
    CHECK(!isReleasedLeftover(L"notes.old"));
    CHECK(releaseName(L"VietTelexTIP_1_0_6.dll", 42) == std::wstring(L"VietTelexTIP_1_0_6.dll.42.old"));
    CHECK_EQ(versionSuffix("1.0.6"), std::string("_1_0_6"));
}

TEST(helper_args) {
    HelperArgs a = parseHelperArgs({L"--quit-app"});
    CHECK(a.quitApp && !a.releaseTip);
    a = parseHelperArgs({L"--release-tip", L"C:\\Program Files\\VietTelex\\", L"C:\\Program Files (x86)\\VietTelex\\\""});
    CHECK(a.releaseTip && !a.quitApp);
    CHECK_EQ(a.dirs.size(), size_t(2));
    CHECK(a.dirs[0] == std::wstring(L"C:\\Program Files\\VietTelex"));
    CHECK(a.dirs[1] == std::wstring(L"C:\\Program Files (x86)\\VietTelex"));
    CHECK(parseHelperArgs({L"--bogus"}).dirs.empty());
    // exactly what the MSI passes: "[INSTALLFOLDER]." "[INSTALLFOLDER86]."
    a = parseHelperArgs({L"--release-tip", L"C:\\Program Files\\VietTelex\\.", L"C:\\Program Files (x86)\\VietTelex\\."});
    CHECK_EQ(a.dirs.size(), size_t(2));
    CHECK(a.dirs[0] == std::wstring(L"C:\\Program Files\\VietTelex"));
    CHECK(a.dirs[1] == std::wstring(L"C:\\Program Files (x86)\\VietTelex"));
}

TEST(single_instance_handoff_by_version) {
    CHECK(mainWindowTitle("1.0.6") == std::wstring(L"VietTelex 1.0.6"));
    // pre-1.0.6 instances have the bare title -> always replaced by the new exe
    CHECK(decideHandoff(L"VietTelex", "1.0.6") == Handoff::ReplaceRunning);
    CHECK(decideHandoff(L"VietTelex 1.0.5.0", "1.0.6") == Handoff::ReplaceRunning);
    CHECK(decideHandoff(L"VietTelex 1.0.6", "1.0.6") == Handoff::PassToRunning);   // same: yield
    CHECK(decideHandoff(L"VietTelex 1.0.7", "1.0.6") == Handoff::PassToRunning);   // newer runs
    CHECK(decideHandoff(L"VietTelex 1.0.10", "1.0.9") == Handoff::PassToRunning);  // numeric compare
    CHECK(decideHandoff(L"VietTelex 1.0.9", "1.0.10") == Handoff::ReplaceRunning);
    CHECK(decideHandoff(L"VietTelex x", "1.0.6") == Handoff::ReplaceRunning);      // garbage
}

TEST(update_handoff_sequence) {
    CHECK(watcherArgs(4242) == std::wstring(L"--wait-install 4242"));
    unsigned long pid = 0;
    CHECK(parseWaitInstallArg({L"--wait-install", L"4242"}, pid) && pid == 4242);
    CHECK(!parseWaitInstallArg({L"--wait-install", L"0"}, pid));
    CHECK(!parseWaitInstallArg({L"--wait-install", L"12a"}, pid));
    CHECK(!parseWaitInstallArg({L"--wait-install"}, pid));
    CHECK(!parseWaitInstallArg({L"--wait-install", L"99999999999"}, pid));
    // after msiexec exits: success codes -> the MSI's LaunchApp already started the new app
    for (unsigned long ok : {0ul, 3010ul, 1641ul}) {
        CHECK(msiexecSucceeded(ok));
        CHECK(afterInstallAction(true, ok, false, true) == AfterInstall::Nothing);
    }
    // cancelled (1602) / failed (1603) / other: bring the installed version back
    for (unsigned long bad : {1602ul, 1603ul, 1618ul, 1ul}) {
        CHECK(!msiexecSucceeded(bad));
        CHECK(afterInstallAction(true, bad, false, true) == AfterInstall::LaunchInstalled);
        CHECK(afterInstallAction(true, bad, true, true) == AfterInstall::Nothing);   // already running
        CHECK(afterInstallAction(true, bad, false, false) == AfterInstall::Nothing); // nothing installed
    }
    CHECK(afterInstallAction(false, 0, false, true) == AfterInstall::LaunchInstalled);  // exit unknown
    CHECK(afterInstallAction(false, 0, true, true) == AfterInstall::Nothing);
    CHECK(updateLogName("1.1.0") == std::wstring(L"update-1.1.0.log"));
}


// VM round (2.0.8): VietTelex.exe was running, `msiexec /i <newer>.msi /passive` — and it
// was not running afterwards. QuitApp closes it and LaunchApp only runs with UILevel >= 4.
TEST(install_restarts_the_app_it_closed) {
    // QuitApp marks only a run that closed something and leaves the product installed.
    CHECK(marksRestartAfterInstall(1, false));
    CHECK(marksRestartAfterInstall(2, false));
    CHECK(!marksRestartAfterInstall(0, false));  // nothing was running: nothing to bring back
    CHECK(!marksRestartAfterInstall(1, true));   // uninstall
    HelperArgs a = parseHelperArgs({L"--remove=", L"--quit-app"});  // install / upgrade: [REMOVE] is empty
    CHECK(a.quitApp && !a.uninstall);
    a = parseHelperArgs({L"--remove=ALL", L"--quit-app"});
    CHECK(a.quitApp && a.uninstall);

    // SetupUser's command line as the MSI formats it.
    InstallRunArgs passive = parseInstallRunArgs({L"--setup-user", L"--ui=3", L"--reinstall="});
    CHECK_EQ(passive.uiLevel, 3);
    CHECK(!passive.reinstall);
    const InstallRunArgs quiet = parseInstallRunArgs({L"--setup-user", L"--ui=2", L"--reinstall="});
    const InstallRunArgs full = parseInstallRunArgs({L"--setup-user", L"--ui=5", L"--reinstall="});
    const InstallRunArgs reduced = parseInstallRunArgs({L"--setup-user", L"--ui=4", L"--reinstall="});
    const InstallRunArgs repair = parseInstallRunArgs({L"--setup-user", L"--ui=5", L"--reinstall=ALL"});
    const InstallRunArgs old = parseInstallRunArgs({L"--setup-user"});  // a 2.0.7 command line
    CHECK_EQ(old.uiLevel, -1);
    CHECK_EQ(parseInstallRunArgs({L"--ui=x"}).uiLevel, -1);
    CHECK_EQ(parseInstallRunArgs({L"--ui="}).uiLevel, -1);

    // The report: passive upgrade over a running app -> it comes back.
    CHECK(startsAppAfterInstall(true, passive, false));
    CHECK(startsAppAfterInstall(true, quiet, false));
    CHECK(startsAppAfterInstall(true, repair, false));  // LaunchApp never runs on a repair
    CHECK(startsAppAfterInstall(true, old, false));     // level unknown: better twice asked than never
    // Full / reduced UI: LaunchApp opens Settings — not a second start.
    CHECK(launchAppRuns(full) && launchAppRuns(reduced));
    CHECK(!launchAppRuns(passive) && !launchAppRuns(quiet) && !launchAppRuns(repair) && !launchAppRuns(old));
    CHECK(!startsAppAfterInstall(true, full, false));
    CHECK(!startsAppAfterInstall(true, reduced, false));
    // It was not running before: a quiet install starts nothing (as before).
    CHECK(!startsAppAfterInstall(false, passive, false));
    CHECK(!startsAppAfterInstall(false, quiet, false));
    // Active Setup (a sign-in) never starts it: the Run entry does.
    CHECK(!startsAppAfterInstall(true, passive, true));
}

TEST(helper_release_never_touches_newer_dlls) {
    CHECK_EQ(tipDllVersion(L"VietTelexTIP.dll"), std::string("0"));
    CHECK_EQ(tipDllVersion(L"VietTelexTIP_arm64.dll"), std::string("0"));
    CHECK_EQ(tipDllVersion(L"VietTelexTIP_1_0_8.dll"), std::string("1.0.8"));
    CHECK_EQ(tipDllVersion(L"viettelextip_x64_1_0_10.DLL"), std::string("1.0.10"));
    CHECK(tipDllVersion(L"VietTelex.exe").empty());
    // new 1.0.8 install: moves its predecessors (and a same-version copy on repair)
    CHECK(shouldRelease(L"VietTelexTIP_1_0_7.dll", "1.0.8"));
    CHECK(shouldRelease(L"VietTelexTIP.dll", "1.0.8"));
    CHECK(shouldRelease(L"VietTelexTIP_1_0_8.dll", "1.0.8"));
    // old 1.0.7 package being removed by 1.0.8 (late RemoveExistingProducts)
    CHECK(!shouldRelease(L"VietTelexTIP_1_0_8.dll", "1.0.7"));
    CHECK(!shouldRelease(L"VietTelexTIP_arm64_1_0_10.dll", "1.0.9"));
    CHECK(!shouldRelease(L"VietTelex.exe", "1.0.8"));
    HelperArgs a = parseHelperArgs({L"--release-tip", L"C:\\x\\.", L"--max-version", L"1.0.7"});
    CHECK_EQ(a.maxVersion, std::string("1.0.7"));
    CHECK_EQ(a.dirs.size(), size_t(1));
}

// Store policy 10.2.7 (1.3.x failed it): an in-use TIP DLL parked as "*.old" NEXT TO the
// original kept C:\Program Files\VietTelex after uninstall. It is parked in TEMP now.
TEST(helper_uninstall_leaves_no_folder) {
    // x64 and x86 folders both hold VietTelexTIP_1_3_5.dll: parked names must differ
    const std::wstring a = parkedName(L"VietTelexTIP_1_3_5.dll", 0, 42);
    const std::wstring b = parkedName(L"VietTelexTIP_1_3_5.dll", 1, 42);
    CHECK(a == std::wstring(L"VietTelexTIP_1_3_5.dll.0.42.old"));
    CHECK(a != b);
    CHECK(isReleasedLeftover(a));
    CHECK(!isTipDllName(a));  // never mistaken for a live TIP DLL
    // rename only within a volume
    CHECK(sameVolumeRoot(L"C:\\", L"c:"));
    CHECK(sameVolumeRoot(L"C:\\", L"C:\\"));
    CHECK(!sameVolumeRoot(L"C:\\", L"D:\\"));
    CHECK(!sameVolumeRoot(L"", L""));  // unknown volume: never "same"
    // --remove=[REMOVE]: "ALL" on uninstall, empty on install / upgrade / repair
    HelperArgs h = parseHelperArgs({L"--max-version", L"1.3.6", L"--remove=ALL", L"--release-tip",
                                    L"C:\\Program Files\\VietTelex\\.", L"C:\\Program Files (x86)\\VietTelex\\."});
    CHECK(h.uninstall && h.releaseTip);
    CHECK_EQ(h.dirs.size(), size_t(2));
    CHECK(!parseHelperArgs({L"--remove=", L"--release-tip", L"C:\\x\\."}).uninstall);
    CHECK(!parseHelperArgs({L"--release-tip", L"C:\\x\\."}).uninstall);
    CHECK(parseHelperArgs({L"--remove=all"}).uninstall);
    CHECK_EQ(parseHelperArgs({L"--remove=ALL", L"--release-tip", L"C:\\x\\."}).dirs.size(), size_t(1));
    // terminate on uninstall: only the installed VietTelex.exe
    const std::vector<std::wstring> dirs = {L"C:\\Program Files\\VietTelex", L"C:\\Program Files (x86)\\VietTelex"};
    CHECK(isInstalledAppImage(L"C:\\Program Files\\VietTelex\\VietTelex.exe", dirs));
    CHECK(isInstalledAppImage(L"c:\\program files\\viettelex\\VIETTELEX.EXE", dirs));
    CHECK(!isInstalledAppImage(L"C:\\Users\\a\\Downloads\\VietTelex.exe", dirs));  // portable copy
    CHECK(!isInstalledAppImage(L"C:\\Program Files\\VietTelex\\other.exe", dirs));
    CHECK(!isInstalledAppImage(L"C:\\Program Files\\VietTelex\\sub\\VietTelex.exe", dirs));
    CHECK(!isInstalledAppImage(L"VietTelex.exe", dirs));
    CHECK(!isInstalledAppImage(L"C:\\Program Files\\VietTelex\\VietTelex.exe", {}));
}

TEST(hook_elevated_foreground_warning) {
    CHECK(hookNeedsElevationWarning(true, true, 0x3000, 0x2000, false));   // admin app
    CHECK(hookNeedsElevationWarning(true, false, 0, 0x2000, false));       // token unreadable
    CHECK(!hookNeedsElevationWarning(true, true, 0x2000, 0x2000, false));  // same level
    CHECK(!hookNeedsElevationWarning(false, true, 0x3000, 0x2000, false)); // not a hook app
    CHECK(!hookNeedsElevationWarning(true, true, 0x3000, 0x2000, true));   // warned already
}

#include "hook_watchdog.h"

TEST(hook_watchdog_reinstalls_silently_removed_hook) {
    HookWatchdog w(1000);
    CHECK(!w.rawKey(5000));            // not active: never
    w.setActive(true, 10000);
    w.lowLevelKey(10100);
    CHECK(!w.rawKey(10100));           // both saw the key
    CHECK(!w.rawKey(10900));           // within threshold
    // Windows removed the hook (LowLevelHooksTimeout): raw input keeps seeing keys,
    // the LL hook does not.
    CHECK(w.rawKey(11200));
    w.hookInstalled(11200);            // reinstalled
    CHECK(!w.rawKey(11300));
    w.lowLevelKey(11300);
    CHECK(!w.rawKey(12000));
    w.setActive(false, 12000);
    CHECK(!w.rawKey(99999));
}

#include "direct_policy.h"

TEST(direct_integrity_decision_table) {
    CHECK(directUsable(true, 0x2000, 0x2000));    // medium -> medium
    CHECK(directUsable(true, 0x1000, 0x2000));    // low (AppContainer-ish) target
    CHECK(!directUsable(true, 0x3000, 0x2000));   // admin app: UIPI blocks SendInput
    CHECK(!directUsable(true, 0x4000, 0x2000));   // system
    CHECK(!directUsable(false, 0, 0x2000));       // token unreadable = treat as higher
    CHECK(directUsable(true, 0x3000, 0x3000));    // VietTelex itself elevated
}

TEST(direct_sendinput_short_count) {
    CHECK(classifySend(8, 8) == SendOutcome::Ok);
    CHECK(classifySend(0, 8) == SendOutcome::NothingSent);
    CHECK(classifySend(3, 8) == SendOutcome::Partial);
    CHECK(injectionAllowed(42, 42, false));
    CHECK(!injectionAllowed(43, 42, false));      // focus moved between key and injection
    CHECK(!injectionAllowed(42, 42, true));       // secure desktop
    CHECK(!injectionAllowed(0, 42, false));
}

// #225 (portable, field log 2.0.3 / 2.0.5, Windows 11). The app was described from the
// foreground EVENT's window; its integrity and the window handed to the hook came from
// GetForegroundWindow() when the event was handled. Neither is the window the user ends up
// in for sure; one window is evaluated for all of it now.
TEST(foreground_evaluates_one_window_the_one_in_front) {
    const uintptr_t browser = 0x30a12, switcher = 0x10488, explorer = 0x20c44;
    CHECK_EQ(foregroundToEvaluate(browser, true, browser), browser);
    // Alt+Tab: the last event names the task switcher's window, the app is in front. (The
    // hook typed in the browser with explorer.exe's description: its Việt/Anh memory, its
    // app mode, no address bar.)
    CHECK_EQ(foregroundToEvaluate(switcher, true, browser), browser);
    // An activation on its way: no foreground window. (Logged "target integrity unreadable"
    // for a plain Explorer window: the hook was taken out, the administrator notice shown.)
    CHECK_EQ(foregroundToEvaluate(explorer, true, 0), explorer);
    // ...and the event's window is gone as well: nothing to evaluate, keep what we have.
    CHECK_EQ(foregroundToEvaluate(explorer, false, 0), uintptr_t{0});
    CHECK_EQ(foregroundToEvaluate(explorer, false, browser), browser);
    // At start / on a settings change there is no event.
    CHECK_EQ(foregroundToEvaluate(0, false, browser), browser);
    CHECK_EQ(foregroundToEvaluate(0, false, 0), uintptr_t{0});
    // A TIP handover request comes from the window in front: another one than the window
    // evaluated last is described first; "no window" never replaces the one we have (it went
    // to the hook as window 0, which injectionAllowed refuses for good).
    CHECK(foregroundMovedOn(switcher, browser));
    CHECK(!foregroundMovedOn(browser, browser));
    CHECK(!foregroundMovedOn(browser, 0));
    CHECK(foregroundMovedOn(0, browser));
    CHECK(!injectionAllowed(browser, 0, false));
    // The window in front when the event is handled may be one that is only passing: the
    // hook looks again once the activation has settled, soon enough to be before the first key.
    const size_t n = sizeof kForegroundSettleMs / sizeof kForegroundSettleMs[0];
    CHECK(n >= 1 && kForegroundSettleMs[0] >= 100 && kForegroundSettleMs[0] <= 500);
    unsigned total = 0;
    for (size_t i = 0; i < n; ++i) total += kForegroundSettleMs[i];
    CHECK(total <= 2000);
}

// The hook asks the UI thread to evaluate the window really in front when it is not its own.
// A mismatch that an answer does not cure must not turn every key into a request.
TEST(foreground_resync_asks_once_then_waits) {
    const uintptr_t browser = 0x30a12, taskbar = 0x10488, notepad = 0x2222;
    CHECK(ForegroundResync::differs(browser, taskbar));
    CHECK(!ForegroundResync::differs(browser, browser));
    CHECK(!ForegroundResync::differs(0, taskbar));  // no foreground window: nothing to ask for
    CHECK(ForegroundResync::differs(browser, 0));   // the hook never got a window
    ForegroundResync r;
    CHECK(!r.ask(browser, browser, 1000));           // nothing wrong: nothing asked
    CHECK(!r.ask(0, taskbar, 1000));
    CHECK(r.ask(browser, taskbar, 1000));            // the first key in the wrong state
    for (uint32_t t = 1010; t < 1000 + ForegroundResync::kSameWindowsGapMs; t += 90)
        CHECK(!r.ask(browser, taskbar, t));          // typing on: the same two windows, no spam
    CHECK(r.ask(browser, taskbar, 1000 + ForegroundResync::kSameWindowsGapMs));  // still wrong: once more
    // Other windows (the answer came, then another change went unseen): not held for 2 s,
    // only for the short gap.
    const uint32_t t0 = 1000 + ForegroundResync::kSameWindowsGapMs;
    CHECK(!r.ask(notepad, browser, t0 + ForegroundResync::kMinGapMs - 1));
    CHECK(r.ask(notepad, browser, t0 + ForegroundResync::kMinGapMs));
    // The tick count wraps after 49.7 days: differences only.
    ForegroundResync w;
    CHECK(w.ask(browser, taskbar, 0xFFFFFF00u));
    CHECK(!w.ask(browser, taskbar, 0x00000010u));    // 272 ms later
    CHECK(w.ask(browser, taskbar, 0xFFFFFF00u + ForegroundResync::kSameWindowsGapMs));
}

// When the answer comes: type from the next key only if nothing is mid-word in that window.
TEST(foreground_resync_types_at_once_only_between_words) {
    ForegroundResync r;
    CHECK(!r.typesAtOnce());      // nothing known: wait for a boundary
    r.foregroundChanged();        // a foreground event: nothing typed in that window yet
    CHECK(r.typesAtOnce());
    r.key(false);                 // a letter: its word is not the engine's from the start
    CHECK(!r.typesAtOnce());
    r.key(true);                  // ...then a space: the next word is
    CHECK(r.typesAtOnce());
    r.key(false);
    r.click();                    // a click: the caret is somewhere new
    CHECK(r.typesAtOnce());
    r.unseen();                   // keys the hook did not see (no keyboard hook there)
    CHECK(!r.typesAtOnce());
}

// The debug lines carry both window handles (hex) and what was done about it; no key, no text.
TEST(foreground_mismatch_log_lines) {
    CHECK_EQ(foregroundWindowsLog(0x30a12, 0, 0x30a12), std::string(" window 0x30a12"));  // no event
    CHECK_EQ(foregroundWindowsLog(0x30a12, 0x30a12, 0x30a12), std::string(" window 0x30a12"));
    CHECK_EQ(foregroundWindowsLog(0x30a12, 0x10488, 0x30a12),
             std::string(" window 0x30a12 (the event named 0x10488)"));
    CHECK_EQ(foregroundWindowsLog(0x30a12, 0x30a12, 0),
             std::string(" window 0x30a12 (the event's: no foreground window)"));
    CHECK(resyncNote(0x30a12, true) == ResyncNote::Requested);
    CHECK(resyncNote(0x30a12, false) == ResyncNote::AlreadyRequested);
    CHECK(resyncNote(0, false) == ResyncNote::NoForegroundWindow);
    CHECK_EQ(foregroundMismatchLog(0x30a12, 0x10488, ResyncNote::Requested),
             std::string("(foreground window 0x30a12, hook window 0x10488, resync requested)"));
    CHECK_EQ(foregroundMismatchLog(0x30a12, 0x10488, ResyncNote::AlreadyRequested),
             std::string("(foreground window 0x30a12, hook window 0x10488, resync already requested)"));
    CHECK_EQ(foregroundMismatchLog(0, 0x10488, ResyncNote::NoForegroundWindow),
             std::string("(foreground window none, hook window 0x10488, no resync: no foreground window)"));
    CHECK_EQ(foregroundMismatchLog(0x30a12, 0, ResyncNote::Requested),
             std::string("(foreground window 0x30a12, hook window none, resync requested)"));
}

// (#225) A key that goes through uncomposed says why in the debug log, once per reason and
// window (the field log of the portable build had no line between "-> hook" and the raw
// letters: English there, a password box, or a hook that never saw the key?).
TEST(passed_key_log_says_why_once) {
    CHECK(portablePassReason(true, true, false) == PassReason::VietnameseKeyboardThere);
    CHECK(portablePassReason(false, false, false) == PassReason::English);
    CHECK(portablePassReason(false, true, true) == PassReason::PasswordField);
    CHECK(portablePassReason(false, true, false) == PassReason::None);
    CHECK(portablePassReason(true, false, true) == PassReason::VietnameseKeyboardThere);  // fgVietnamese's order
    // (2.0.8) A field marked "keys as typed" (our Settings: a program's file name).
    CHECK(portablePassReason(false, true, false, true) == PassReason::AsTypedField);
    CHECK(portablePassReason(false, true, true, true) == PassReason::PasswordField);
    CHECK(portablePassReason(false, false, false, true) == PassReason::English);
    CHECK_EQ(passedKeyLog(PassReason::English, 0x30a12),
             std::string("key passed as typed: the app is in English (Anh) (window 0x30a12)"));
    for (PassReason r : {PassReason::WaitingForWordBoundary, PassReason::VietnameseKeyboardThere, PassReason::English,
                         PassReason::PasswordField, PassReason::AsTypedField, PassReason::NotVietnameseThere})
        CHECK(passReasonText(r)[0] != 0);

    PassedKeyLog log;
    CHECK(log.due(0x30a12, 1000));            // first passed key in this window: find out why
    CHECK(log.note(PassReason::English, 0x30a12));
    CHECK(!log.due(0x30a12, 1100));           // the next keys: not looked up again...
    CHECK(log.due(0x30a12, 3000));            // ...until 2 s later
    CHECK(!log.note(PassReason::English, 0x30a12));        // same reason, same window: no line
    CHECK(log.due(0x10488, 3100));            // another window: at once
    CHECK(log.note(PassReason::English, 0x10488));
    CHECK(log.due(0x10488, 5200));
    CHECK(log.note(PassReason::PasswordField, 0x10488));   // another reason there
    CHECK(!log.note(PassReason::None, 0x10488));
    log.typed();                              // the hook composed a key
    CHECK(log.due(0x10488, 5300));
    CHECK(log.note(PassReason::PasswordField, 0x10488));   // passed again: said again
    PassedKeyLog wrap;
    CHECK(wrap.due(1, 0xFFFFFF00u));
    CHECK(!wrap.due(1, 0x00000010u));         // the clock wrapped: 272 ms later
    CHECK(wrap.due(1, 0x00000800u));
}

TEST(direct_echo_verification_console_and_uia) {
    // fake console buffer row up to the cursor
    const std::u16string row = u"C:\\Users\\me> echo thử gõ";
    CHECK(echoMatches(row, u"gõ"));
    CHECK(!echoMatches(row, u"go"));              // our backspaces/Unicode did not land
    CHECK(!echoMatches(u"gõ", u"xgõ"));
    // UIA text range before the caret (Windows Terminal TextPattern / Qt ValuePattern)
    CHECK(echoMatches(u"tiếng việt", u"việt"));
    CHECK(!echoMatches(u"tiếng vieetj", u"việt"));
    CHECK(echoInValue(u"xin chào các bạn", u"chào"));   // Qt/Java ValuePattern
    CHECK(!echoInValue(u"xin chaof", u"chào"));
    CHECK(checkStillRelevant(7, 7));
    CHECK(!checkStillRelevant(7, 9));             // user typed on: not evidence
}

TEST(direct_echo_mismatch_counter_policy) {
    EchoPolicy p;
    CHECK(!p.record(1, 0, Echo::Mismatch));
    CHECK(!p.fellBack(1, 0));
    CHECK(p.record(1, 0, Echo::Mismatch));        // 2nd mismatch: fall back
    CHECK(p.fellBack(1, 0));
    CHECK(!p.record(1, 0, Echo::Mismatch));       // already fallen: reported once
    // a match in between resets the count
    CHECK(!p.record(2, 0, Echo::Mismatch));
    CHECK(!p.record(2, 0, Echo::Match));
    CHECK(!p.record(2, 0, Echo::Mismatch));
    CHECK(!p.fellBack(2, 0));
    // unverifiable hosts keep Direct
    for (int i = 0; i < 5; ++i) CHECK(!p.record(3, 0, Echo::Unverifiable));
    CHECK(!p.fellBack(3, 0));
    // per control within one window
    CHECK(!p.record(4, 1, Echo::Mismatch));
    CHECK(!p.record(4, 2, Echo::Mismatch));
    CHECK(!p.fellBack(4, 1) && !p.fellBack(4, 2));
    p.focusChanged();
    CHECK(!p.fellBack(1, 0));
}

// ---------------------------------------------------------------- 1.1.5
#include "app_language.h"
#include "app_policy.h"
#include "debug_header.h"
#include "debug_log.h"
#include "input_switch.h"
#include "keymap.h"
#include "session.h"
#include "settings.h"

TEST(console_window_identity_is_conhost) {
    // GetWindowThreadProcessId on a console window names its CLIENT; the TIP runs in
    // conhost.exe and the built-in Direct rule is keyed "conhost.exe".
    CHECK_EQ(hostIdentity("ConsoleWindowClass", "cmd.exe"), std::string("conhost.exe"));
    CHECK_EQ(hostIdentity("ConsoleWindowClass", "powershell.exe"), std::string("conhost.exe"));
    CHECK_EQ(hostIdentity("Notepad", "notepad.exe"), std::string("notepad.exe"));
    CHECK_EQ(hostIdentity("CASCADIA_HOSTING_WINDOW_CLASS", "windowsterminal.exe"), std::string("windowsterminal.exe"));
    CHECK(resolveAppMode("conhost.exe", {}) == AppMode::Direct);
    CHECK(resolveAppMode("cmd.exe", {}) != AppMode::Direct);  // the 1.1.4 lookup: no rule
}

TEST(foreground_language_decision) {
    CHECK(foregroundLanguage(1, true, false, false));   // TIP says Vietnamese: authoritative
    CHECK(!foregroundLanguage(2, false, true, true));   // TIP says English
    CHECK(!foregroundLanguage(0, true, true, true));    // console without the TIP's word: no
    CHECK(foregroundLanguage(0, false, true, true));    // normal window: HKL + memory
    CHECK(!foregroundLanguage(0, false, true, false));
    CHECK(!foregroundLanguage(0, false, false, true));
    // The hook skips the per-app memory lookup (a registry read per word start) exactly when
    // it cannot change the answer: every input, both stored values.
    for (int prop = 0; prop <= 3; ++prop)
        for (int console = 0; console <= 1; ++console)
            for (int hkl = 0; hkl <= 1; ++hkl) {
                const bool same = foregroundLanguage(prop, console != 0, hkl != 0, true) ==
                                  foregroundLanguage(prop, console != 0, hkl != 0, false);
                CHECK(foregroundLanguageNeedsStored(prop, console != 0, hkl != 0) == !same);
            }
    CHECK(!foregroundLanguageNeedsStored(1, false, true) && !foregroundLanguageNeedsStored(2, false, true));
    CHECK(foregroundLanguageNeedsStored(0, false, true));
}

TEST(hook_arming_waits_for_boundary_when_engaged_mid_focus) {
    HookArming a;
    a.engaged(true);
    CHECK(a.key(false));  // fresh window: at once
    a.engaged(false);     // handed over mid-word
    CHECK(!a.key(false));
    CHECK(!a.key(false));
    CHECK(!a.key(true));  // the boundary itself still belongs to the TIP's word
    CHECK(a.key(false));
    a.disengaged();
    CHECK(!a.key(false));
    a.click();
    CHECK(a.key(false));
    CHECK(tipStaysOut(true, true, false, true));
    CHECK(!tipStaysOut(true, false, false, true));  // no ack: compose
    CHECK(!tipStaysOut(true, true, true, true));
    CHECK(!tipStaysOut(true, true, false, false));
    CHECK(!tipStaysOut(false, true, false, true));
}

// ---- fake conhost: the TIP (loaded in conhost via ConsoleTSF) AND the hook, one screen.
namespace {
struct FakeConsole {
    std::u16string screen;      // cmd's line buffer as displayed
    std::u16string composition; // the TIP's composition (conversion area)
};

// The TIP's view of a console: nothing readable, composition committed into the line.
class ConsoleTipSink final : public TextSink {
public:
    explicit ConsoleTipSink(FakeConsole& c) : c_(c) {}
    std::u16string textBeforeCaret(int) override { return {}; }
    char16_t charAfterCaret() override { return 0; }
    bool hasSelection() override { return false; }
    bool replaceBeforeCaret(const std::u16string&, const std::u16string&) override { return false; }
    bool compositionActive() override { return active_; }
    bool setComposition(const std::u16string& t, int, bool) override {
        active_ = true;
        c_.composition = t;
        return true;
    }
    void endComposition(const std::u16string& f) override {
        if (!active_) return;
        c_.screen += f;
        c_.composition.clear();
        active_ = false;
    }
    void endCompositionAsIs() override { endComposition(c_.composition); }
    bool canReadContext() override { return false; }

private:
    FakeConsole& c_;
    bool active_ = false;
};

// The hook's SendInput batch, applied as conhost would: VK_BACK (with scan code) erases,
// KEYEVENTF_UNICODE inserts. Injected keys never reach the TIP (GetMessageExtraInfo).
class InjectSink final : public TextSink {
public:
    explicit InjectSink(FakeConsole& c) : c_(c) {}
    bool blind() override { return true; }
    std::u16string textBeforeCaret(int) override { return {}; }
    char16_t charAfterCaret() override { return 0; }
    bool hasSelection() override { return false; }
    bool replaceBeforeCaret(const std::u16string& expect, const std::u16string& insert) override {
        for (size_t i = 0; i < expect.size() && !c_.screen.empty(); ++i) c_.screen.pop_back();
        c_.screen += insert;
        sent = true;
        return true;
    }
    bool compositionActive() override { return false; }
    bool setComposition(const std::u16string&, int, bool) override { return false; }
    void endComposition(const std::u16string&) override {}
    void endCompositionAsIs() override {}
    bool sent = false;

private:
    FakeConsole& c_;
};

uint32_t vkOf(char c) { return c == ' ' ? 0x20 : static_cast<uint32_t>(c - 'a' + 'A'); }

struct ConsoleRig {
    enum class Build { V114, V115 };
    Build build;
    bool handoverMidFocus = false;  // the hook engages after typing started
    bool arming = true;             // 1.1.5 HookArming on/off (to show the race)
    int engageAfterKeys = 0;

    FakeConsole con;
    TypingSession tip, hook;
    Settings st;
    ConsoleRig(Build b) : build(b) {
        SessionOptions o;
        o.engineFlags = st.engineFlags();
        o.autoRestore = st.autoRestore;
        tip.configure(o);
        tip.setOutputMode(OutputMode::Composition);
        tip.setCompositionOnlyContext(true);
        o.reEditWord = false;
        hook.configure(o);
        hook.setOutputMode(OutputMode::InPlace);
    }

    std::u16string type(const std::string& keys) {
        // Hook side (VietTelex.exe): which app is this window?
        const std::string ownerExe = "cmd.exe";  // what GetWindowThreadProcessId reports
        const std::string id = build == Build::V114 ? ownerExe : hostIdentity("ConsoleWindowClass", ownerExe);
        const bool rule = resolveAppMode(id, {}) == AppMode::Direct;
        // 1.1.4: the TIP stays out on its own rule whenever the app runs. 1.1.5: only on ack.
        HookArming arm;
        bool engaged = false, acked = false;
        auto engage = [&](bool fresh) {
            engaged = rule;
            acked = engaged;
            arm.engaged(fresh || !arming);
        };
        if (!handoverMidFocus) engage(true);
        ConsoleTipSink tipSink(con);
        int n = 0;
        for (char c : keys) {
            if (handoverMidFocus && n++ == engageAfterKeys) engage(false);
            KeyInput k = classifyKey(vkOf(c), Modifiers{});
            const bool boundary = k.kind == KeyKind::Char && k.ch == U' ';
            // 1) WH_KEYBOARD_LL in VietTelex.exe
            if (engaged && arm.key(boundary || !arming) && hook.wantsKey(k)) {
                InjectSink inj(con);
                const bool eaten = hook.handleKey(k, inj);
                if (inj.sent) {
                    if (!eaten) con.screen += static_cast<char16_t>(k.ch);  // replayed after the batch
                    continue;
                }
                if (eaten) continue;
            }
            // 2) the TIP in conhost
            const bool tipOut = build == Build::V114 ? true /* rule Direct + app running */
                                                     : (!tip.wordActive() && tipStaysOut(true, acked, false, true));
            if (!tipOut && tip.wantsKey(k) && tip.handleKey(k, tipSink)) continue;
            // 3) conhost / cmd
            con.screen += static_cast<char16_t>(k.ch);
        }
        tip.flush(tipSink);
        return con.screen;
    }
};
}  // namespace

TEST(fake_conhost_reproduces_1_1_4_raw_words) {
    // Win10 cmd.exe report: nobody typed — hook keyed the window as cmd.exe (no rule),
    // the TIP stayed out on its conhost.exe Direct rule.
    ConsoleRig r(ConsoleRig::Build::V114);
    CHECK(r.type("gox thuwr tieengs vieetj") == u"gox thuwr tieengs vieetj");
}

TEST(fake_conhost_1_1_5_hook_types_everything) {
    ConsoleRig r(ConsoleRig::Build::V115);
    CHECK(r.type("gox thuwr tieengs vieetj ") == u"gõ thử tiếng việt ");
}

TEST(fake_conhost_handover_mid_word_needs_arming) {
    // The hook engages after "gox thu" (TIP handover arrives late). Without arming the
    // hook starts a fresh word at "w" while the TIP composes "thu": two typists, garbage.
    ConsoleRig bad(ConsoleRig::Build::V115);
    bad.handoverMidFocus = true;
    bad.arming = false;
    bad.engageAfterKeys = 7;
    CHECK(bad.type("gox thuwr tieengs ") != u"gõ thử tiếng ");
    ConsoleRig good(ConsoleRig::Build::V115);
    good.handoverMidFocus = true;
    good.engageAfterKeys = 7;
    CHECK(good.type("gox thuwr tieengs ") == u"gõ thử tiếng ");
}

TEST(hook_arming_publishes_when_it_started_typing) {
    // (#206) kDirectArmedProp: 0 while engaged but waiting, the arming key's time after.
    HookArming a;
    CHECK_EQ(a.published(), 0u);
    a.engaged(true, 5000);  // foreground change: every key of this window
    CHECK_EQ(a.published(), kArmedSinceEngaged);
    a.engaged(false, 6000);  // TIP handover mid-focus
    CHECK_EQ(a.published(), 0u);
    CHECK(!a.key(false, 6010));
    CHECK_EQ(a.published(), 0u);
    CHECK(!a.key(true, 6020));  // the space arms the hook (and still goes to the TIP)
    CHECK_EQ(a.published(), 6020u);
    CHECK(a.key(true, 6030));
    CHECK_EQ(a.published(), 6020u);  // the first arming time stays
    a.disengaged();
    CHECK_EQ(a.published(), 0u);
    a.engaged(false, 7000);
    a.click(7100);
    CHECK_EQ(a.published(), 7100u);
    a.engaged(false, 8000);
    a.armNow(8200);  // word adopted (word_adopt.h)
    CHECK_EQ(a.published(), 8200u);
    a.engaged(false, 9000);
    CHECK(!a.key(true, 0));  // a time of 0 / 1 never reads as "absent" / "since engaged"
    CHECK_EQ(a.published(), 2u);
}

TEST(tip_stays_out_only_for_keys_the_hook_took) {
    CHECK(!hookTookKey(0, 1234));                   // engaged, never armed: every key is the TIP's
    CHECK(hookTookKey(kArmedSinceEngaged, 0));      // fresh foreground: all of them the hook's
    CHECK(hookTookKey(kArmedSinceEngaged, 1234));
    CHECK(!hookTookKey(6020, 6019));                // typed before the arming space: the TIP's
    CHECK(hookTookKey(6020, 6020));                 // same millisecond: the hook's (never two typists)
    CHECK(hookTookKey(6020, 6100));
    CHECK(hookTookKey(0xFFFFFFF0u, 0x10));          // tick wrap-around
    CHECK(!hookTookKey(0x10, 0xFFFFFFF0u));
    // A 32-bit TIP reads the property a 64-bit app set: the value fits 32 bits.
    CHECK(hookTookKey(static_cast<uintptr_t>(armedPropValue(false, 6020)), 6020));
}

namespace {
// (#206) Excel's cell editor (EXCEL6, CUAS: composition only) after the TIP asked the hook to
// type there (Direct, no adoption) at the first word start — 1.3.47 report: A1 "vieetj
// tieengs" -> "...iệt tieengs". A key goes past the low-level hook when it is TYPED and
// reaches the TIP when Excel gets to it: a burst is all past the hook before Excel has
// handled its first key (opening the editor). `hookFrom` = the first key the hook was
// engaged for (npos: engaged after the whole cell went by); `injected` = keys from software
// (LLKHF_INJECTED), never handled by the hook. The ack is on the window from the TIP's second
// key on, and the TIP reads the hook's final arming time already then (the worst case: in a
// burst the hook arms before Excel gets to the keys typed ahead of the arming key).
struct ExcelEditorRig {
    bool fix = true;  // #206: kDirectArmedProp read with hookTookKey; else the ack alone
    size_t hookFrom = 0;
    bool injected = false;
    FakeConsole cell;
    TypingSession tip, hook;
    Settings st;
    ExcelEditorRig() {
        SessionOptions o;
        o.engineFlags = st.engineFlags();
        o.autoRestore = st.autoRestore;
        tip.configure(o);
        tip.setOutputMode(OutputMode::Composition);
        tip.setCompositionOnlyContext(true);
        o.reEditWord = false;
        hook.configure(o);
        hook.setOutputMode(OutputMode::InPlace);
    }
    static bool boundary(const KeyInput& k) { return k.kind == KeyKind::Char && k.ch == U' '; }
    static uint32_t timeOf(size_t i) { return 50000 + 40 * static_cast<uint32_t>(i); }
    std::u16string type(const std::string& keys) {
        // What the hook publishes, from the keys in the order they were typed.
        HookArming probe;
        for (size_t i = 0; i < keys.size(); ++i) {
            if (i == hookFrom) probe.engaged(false, timeOf(i));
            if (i >= hookFrom && !injected) probe.key(boundary(classifyKey(vkOf(keys[i]), Modifiers{})), timeOf(i));
        }
        const uint32_t armedProp = probe.published();
        HookArming arm;
        ConsoleTipSink tipSink(cell);
        for (size_t i = 0; i < keys.size(); ++i) {
            const KeyInput k = classifyKey(vkOf(keys[i]), Modifiers{});
            // 1) WH_KEYBOARD_LL in VietTelex.exe (hook_fallback.cpp keyboardProc)
            if (i == hookFrom) arm.engaged(false, timeOf(i));
            if (i >= hookFrom && !injected && arm.key(boundary(k), timeOf(i)) && hook.wantsKey(k)) {
                InjectSink inj(cell);
                const bool eaten = hook.handleKey(k, inj);
                if (inj.sent) {
                    if (!eaten) cell.screen += static_cast<char16_t>(k.ch);
                    continue;
                }
                if (eaten) continue;
            }
            // 2) the TIP in excel.exe (TextService::typingEnabled -> hookTypesThisKey)
            const bool acked = i > 0;
            const bool hookHasIt = fix ? acked && hookTookKey(armedProp, timeOf(i)) : acked;
            const bool tipOut = !tip.wordActive() && hookHasIt;
            if (!tipOut && tip.wantsKey(k) && tip.handleKey(k, tipSink)) continue;
            // 3) the cell editor
            cell.screen += static_cast<char16_t>(k.ch);
        }
        tip.flush(tipSink);
        return cell.screen;
    }
};
constexpr size_t kNever = static_cast<size_t>(-1);
}  // namespace

TEST(excel_cell_second_word_raw_when_the_hook_never_saw_a_boundary) {
    // 1.3.47: the hook was engaged after the burst went by (or the keys were injected): it
    // never armed, the TIP saw the ack and stayed out of word 2 — typed by nobody.
    ExcelEditorRig burst;
    burst.fix = false;
    burst.hookFrom = kNever;
    CHECK(burst.type("vieetj tieengs nawm ") == u"việt tieengs nawm ");
    ExcelEditorRig injected;
    injected.fix = false;
    injected.injected = true;
    CHECK(injected.type("vieetj tieengs nawm ") == u"việt tieengs nawm ");
    // Engaged in the middle of word 2: it arms at the space after it, word 2 stays raw.
    ExcelEditorRig late;
    late.fix = false;
    late.hookFrom = 9;
    CHECK(late.type("vieetj tieengs nawm ") == u"việt tieengs năm ");
}

TEST(excel_cell_every_word_typed_once_with_the_arming_time) {
    ExcelEditorRig burst;
    burst.hookFrom = kNever;
    CHECK(burst.type("vieetj tieengs nawm ") == u"việt tiếng năm ");
    ExcelEditorRig injected;
    injected.injected = true;
    CHECK(injected.type("vieetj tieengs nawm ") == u"việt tiếng năm ");
    // Word 2 went past the hook before it armed: the TIP's; word 3 the hook's.
    ExcelEditorRig late;
    late.hookFrom = 9;
    CHECK(late.type("vieetj tieengs nawm ") == u"việt tiếng năm ");
    // Typing at a human pace (the hook engaged right after the first key): the hook types
    // from word 2 on, as before (1.3.36), the TIP never types a word twice.
    ExcelEditorRig paced;
    paced.hookFrom = 1;
    CHECK(paced.type("vieetj tieengs nawm ") == u"việt tiếng năm ");
    ExcelEditorRig pacedOld;
    pacedOld.fix = false;
    pacedOld.hookFrom = 1;
    CHECK(pacedOld.type("vieetj tieengs nawm ") == u"việt tiếng năm ");
}

// (2.0.8) After an uninstall, programs that still had the text service loaded wrote a new
// %LOCALAPPDATA%\\VietTelex\\debug.log, folder and all. Only VietTelex.exe creates the folder; a
// text service host writes nowhere when the folder is gone, and stops logging when the
// settings snapshot is gone.
TEST(debug_log_text_service_never_brings_the_folder_back) {
    // VietTelex.exe: as before — creates the folder, then the file, temp folder as a last resort.
    for (LogFolder f : {LogFolder::Exists, LogFolder::Missing, LogFolder::Unknown}) {
        const LogOpenPlan app = logOpenPlan(true, f);
        CHECK(app.createFolder && app.primary && app.temp);
    }
    // The text service in some program: never creates the folder...
    for (LogFolder f : {LogFolder::Exists, LogFolder::Missing, LogFolder::Unknown})
        CHECK(!logOpenPlan(false, f).createFolder);
    // ...writes where it exists (temp folder when it may not write there: AppContainer)...
    CHECK(logOpenPlan(false, LogFolder::Exists).primary && logOpenPlan(false, LogFolder::Exists).temp);
    CHECK(logOpenPlan(false, LogFolder::Unknown).primary && logOpenPlan(false, LogFolder::Unknown).temp);
    // ...and nowhere at all once it is gone.
    const LogOpenPlan gone = logOpenPlan(false, LogFolder::Missing);
    CHECK(!gone.createFolder && !gone.primary && !gone.temp);
    // The snapshot is gone: logging stops in that process; otherwise it stays as it was.
    CHECK(!loggingAfterSnapshotCheck(true, true));
    CHECK(loggingAfterSnapshotCheck(true, false));
    CHECK(!loggingAfterSnapshotCheck(false, false));
    CHECK(!loggingAfterSnapshotCheck(false, true));
}

TEST(debug_log_line_format_and_rotation) {
    LogStamp t{2026, 9, 26, 14, 3, 7, 5};
    // Compact (1.3.18): time only (the date is on a day line), pid + exe on every line
    // (several processes append to one file), one line per entry.
    const std::string l = formatLogLine(t, 4312, "conhost.exe", "tip", "rule 4\nx");
    CHECK_EQ(l, std::string("14:03:07.005 4312 conhost.exe [tip] rule 4 x\r\n"));
    CHECK_EQ(formatLogLine(t, 1, "", nullptr, "a\tb\r"), std::string("14:03:07.005 1 ? [?] a b \r\n"));
    CHECK_EQ(formatDayLine(t), std::string("=== 2026-09-26 ===\r\n"));
    CHECK(!logNeedsRotation(0, 100));
    CHECK(!logNeedsRotation(1000, 100));
    CHECK(logNeedsRotation(kDebugLogMaxBytes - 10, 100));
    // An old session's file is rotated away (one old file kept: debug.1.log).
    CHECK(!logNeedsRotation(1000, 100, kDebugLogMaxIdleSeconds));
    CHECK(logNeedsRotation(1000, 100, kDebugLogMaxIdleSeconds + 1));
    CHECK(!logNeedsRotation(0, 100, kDebugLogMaxIdleSeconds * 2));  // empty: nothing to keep
}

TEST(debug_log_day_line_when_file_new_or_day_changed) {
    const LogStamp now{2026, 11, 8, 9, 0, 0, 0};
    CHECK(logNeedsDayLine(0, now, now));                                    // new / rotated file
    CHECK(!logNeedsDayLine(500, LogStamp{2026, 11, 8, 0, 0, 1, 0}, now));   // earlier today
    CHECK(logNeedsDayLine(500, LogStamp{2026, 11, 7, 23, 59, 59, 0}, now)); // yesterday
    CHECK(logNeedsDayLine(500, LogStamp{2026, 10, 8, 9, 0, 0, 0}, now));    // same day, other month
    CHECK(logNeedsDayLine(500, LogStamp{}, now));                           // file time unreadable
}

TEST(debug_log_collapses_identical_consecutive_lines) {
    LogCollapser c;
    const LogStamp t0{2026, 11, 8, 9, 33, 9, 647}, t1{2026, 11, 8, 9, 33, 9, 657},
        t2{2026, 11, 8, 9, 33, 11, 663};
    const std::string a = "applang restore msedge.exe -> vi from default";
    CHECK_EQ(c.offer(t0, 1000, 11512, "msedge.exe", "tip", a),
             std::string("09:33:09.647 11512 msedge.exe [tip] ") + a + "\r\n");
    for (int i = 0; i < 8; ++i) CHECK_EQ(c.offer(t1, 1010, 11512, "msedge.exe", "tip", a), std::string());
    CHECK_EQ(c.pending(), 8u);
    // The next different line writes the count first (with the last repeat's time).
    CHECK_EQ(c.offer(t2, 3000, 11512, "msedge.exe", "tip", "browser address bar"),
             std::string("09:33:11.663 11512 msedge.exe [tip] ^ repeated 8x more until 09:33:09.657\r\n"
                         "09:33:11.663 11512 msedge.exe [tip] browser address bar\r\n"));
    CHECK_EQ(c.pending(), 0u);
    // Same message from another component is another line.
    CHECK(!c.offer(t2, 3001, 11512, "msedge.exe", "hook", "browser address bar").empty());
    // A repeat after the window is written again (keeps the timeline readable).
    CHECK(!c.offer(t2, 3002 + kDebugLogRepeatWindowMs + 1, 11512, "msedge.exe", "hook", "browser address bar").empty());
    // drain(): the pending count at exit; nothing when none.
    CHECK_EQ(c.drain(t2, 11512, "msedge.exe"), std::string());
    CHECK(c.offer(t2, 3002 + kDebugLogRepeatWindowMs + 2, 11512, "msedge.exe", "hook", "browser address bar").empty());
    CHECK_EQ(c.drain(t2, 11512, "msedge.exe"),
             std::string("09:33:11.663 11512 msedge.exe [hook] ^ repeated 1x more until 09:33:11.663\r\n"));
    CHECK_EQ(c.drain(t2, 11512, "msedge.exe"), std::string());
}

TEST(debug_log_change_gate_logs_only_changes) {
    LogChangeGate g(3);
    CHECK(g.changed("msedge.exe", "vi from default"));
    CHECK(!g.changed("msedge.exe", "vi from default"));
    CHECK(g.changed("msedge.exe", "vi from registry"));
    CHECK(g.changed("notepad.exe", "en from registry"));
    CHECK(!g.changed("notepad.exe", "en from registry"));
    CHECK(g.changed("notepad.exe", "vi from registry"));
    CHECK(g.changed("explorer.exe", "vi from default"));
    // Bounded: a 4th key forgets the rest (worst case one extra line per app).
    CHECK(g.changed("typora.exe", "vi from default"));
    CHECK(g.changed("msedge.exe", "vi from registry"));
    CHECK(!g.changed("typora.exe", "vi from default"));
}

TEST(debug_header_process_context) {
    ProcessContext c;
    c.version = "1.3.17.0";
    c.module = "viettelextip_x64_1_3_17.dll";
    c.processMachine = 0x8664;
    c.osMachine = 0xAA64;
    c.osMajor = 10;
    c.osBuild = 26100;
    c.integrityRid = 0x1000;
    c.appContainer = true;
    CHECK_EQ(formatProcessContext(c),
             std::string("# context: VietTelex 1.3.17.0 viettelextip_x64_1_3_17.dll, x64 on arm64 (emulated), "
                         "Windows 10.0.26100, integrity low, not elevated, AppContainer"));
    c.module = "viettelex.exe";
    c.osMachine = 0x8664;
    c.integrityRid = 0x3000;
    c.elevated = true;
    c.appContainer = false;
    CHECK_EQ(formatProcessContext(c), std::string("# context: VietTelex 1.3.17.0 viettelex.exe, x64, "
                                                  "Windows 10.0.26100, integrity high, elevated"));
    c.processMachine = 0x014C;  // x86 TIP in a 32-bit app: WOW64, not emulation
    CHECK(formatProcessContext(c).find("x86 on x64,") != std::string::npos);
    CHECK_EQ(std::string(integrityName(0x2000)), std::string("medium"));
    CHECK_EQ(std::string(integrityName(0x2100)), std::string("medium+"));
    CHECK_EQ(std::string(integrityName(0x4000)), std::string("system"));
    CHECK_EQ(std::string(integrityName(0)), std::string("?"));
    CHECK_EQ(std::string(machineName(0xA641)), std::string("arm64ec"));
}

TEST(debug_header_windows_version) {
    CHECK_EQ(formatWindowsVersion(10, 0, 26100, 2314, "24H2", "Professional"),
             std::string("Windows 11 Professional 24H2 (10.0.26100.2314)"));
    CHECK_EQ(formatWindowsVersion(10, 0, 19045, 5011, "22H2", "Core"),
             std::string("Windows 10 Core 22H2 (10.0.19045.5011)"));
    CHECK_EQ(formatWindowsVersion(10, 0, 17763, 0, "", ""), std::string("Windows 10 (10.0.17763.0)"));
    CHECK_EQ(formatWindowsVersion(6, 3, 9600, 0, "", ""), std::string("Windows 6.3 (6.3.9600.0)"));
}

TEST(debug_header_redacts_user_profile) {
    const std::string home = "C:\\Users\\Nguyen An";
    CHECK_EQ(redactUserPath("C:\\Users\\Nguyen An\\AppData\\Local\\Programs\\VietTelex", home),
             std::string("~\\AppData\\Local\\Programs\\VietTelex"));
    CHECK_EQ(redactUserPath("c:\\users\\NGUYEN AN\\x", home), std::string("~\\x"));  // case-insensitive
    CHECK_EQ(redactUserPath("C:\\Users\\Nguyen An", home + "\\"), std::string("~"));
    // Another profile that merely starts with the same letters is not this user's.
    CHECK_EQ(redactUserPath("C:\\Users\\Nguyen Anh\\x", home), std::string("C:\\Users\\Nguyen Anh\\x"));
    CHECK_EQ(redactUserPath("\"C:\\Users\\Nguyen An\";D:\\x", home), std::string("\"~\";D:\\x"));
    CHECK_EQ(redactUserPath("C:\\Program Files\\VietTelex", home), std::string("C:\\Program Files\\VietTelex"));
    CHECK_EQ(redactUserPath("C:\\x", ""), std::string("C:\\x"));
}

TEST(debug_header_install_kind) {
    const std::vector<std::string> machine = {"C:\\Program Files", "C:\\Program Files (x86)"};
    const std::string user = "C:\\Users\\An\\AppData\\Local";
    CHECK(classifyInstall(false, false, "c:\\program files\\VietTelex\\VietTelex.exe", machine, user) ==
          InstallKind::MsiPerMachine);
    CHECK(classifyInstall(false, false, "C:\\Program Files (x86)\\VietTelex\\VietTelex.exe", machine, user) ==
          InstallKind::MsiPerMachine);
    CHECK(classifyInstall(false, false, "C:\\Users\\An\\AppData\\Local\\Programs\\VietTelex\\VietTelex.exe",
                          machine, user) == InstallKind::MsiPerUser);
    CHECK(classifyInstall(false, false, "C:\\Program Files Extra\\VietTelex.exe", machine, user) ==
          InstallKind::Other);
    CHECK(classifyInstall(false, true, "C:\\Program Files\\WindowsApps\\VietTelex_1.3.17.0_x64\\VietTelex.exe",
                          machine, user) == InstallKind::Store);
    CHECK(classifyInstall(true, false, "D:\\Tools\\VietTelex\\VietTelex.exe", machine, user) ==
          InstallKind::Portable);
    CHECK_EQ(std::string(installKindName(InstallKind::MsiPerUser)), std::string("MSI per-user"));
}

TEST(debug_header_tip_release_vs_app) {
    CHECK(sameRelease("1.3.17.0", "1.3.17"));
    CHECK(!sameRelease("1.3.17.0", "1.3.15"));   // the 1.3.15 tester case
    CHECK(!sameRelease("1.3.17.0", "1.3.1"));
    CHECK(!sameRelease("1.3.17.0", "0"));        // unversioned DLL name
    CHECK(!sameRelease("1.3.17.0", ""));
}

TEST(debug_header_settings_summary_and_layout) {
    Settings s;
    s.shortcuts[u"vn"] = u"Việt Nam";      // contents never appear, only the count
    s.appModes["secret-app.exe"] = AppMode::Off;
    s.appModes["wt.exe"] = AppMode::Direct;
    s.appModes["code.exe"] = AppMode::Direct;
    s.debugLogging = true;
    const std::string sum = formatSettingsSummary(s);
    CHECK(sum.compare(0, 11, "Telex | on:") == 0);
    CHECK(sum.find(" freeMarking") != std::string::npos);
    CHECK(sum.find(" autoRestore") != std::string::npos);
    CHECK(sum.find("vniMode") == std::string::npos);
    CHECK(sum.find("debugLogging") == std::string::npos);
    CHECK(sum.find("per-app 3 (off 1, direct 2)") != std::string::npos);
    CHECK(sum.find("shortcuts 1") != std::string::npos);
    CHECK(sum.find("secret-app") == std::string::npos);
    CHECK(sum.find("Việt") == std::string::npos);
    CHECK(sum.find("vn") == std::string::npos);
    s.vniMode = true;
    CHECK(formatSettingsSummary(s).compare(0, 3, "VNI") == 0);
    s.vniMode = false;
    s.simpleTelex = true;
    CHECK(formatSettingsSummary(s).compare(0, 14, "Telex (simple)") == 0);

    const std::vector<std::string> h = formatDebugHeader({{"app", "1.3.17.0"}, {"TIP DLL", ""}});
    CHECK_EQ(h.size(), size_t(3));
    CHECK(h[0].compare(0, 22, "# VietTelex debug log:") == 0);
    CHECK_EQ(h[1], std::string("# app: 1.3.17.0"));
    CHECK_EQ(h[2], std::string("# TIP DLL: ?"));
}

TEST(app_language_switch_focus_sequence) {
    // Chrome -> E, Notepad stays V, back to Chrome: E; a new app defaults to V.
    AppLanguageStore s;
    CHECK(s.vietnamese("chrome.exe"));
    s.set("chrome.exe", false);
    CHECK(s.vietnamese("notepad.exe"));
    CHECK(!s.vietnamese("chrome.exe"));
    CHECK(!s.vietnamese("Chrome.EXE"));
    s.set("chrome.exe", true);
    CHECK(s.vietnamese("chrome.exe"));
}

TEST(app_language_persistence_round_trip) {
    AppLanguageStore a;
    a.set("chrome.exe", false);
    a.set("searchhost.exe", false);
    a.set("notepad.exe", true);
    AppLanguageStore b;
    b.parse(a.serialize());
    CHECK(!b.vietnamese("chrome.exe"));
    CHECK(!b.vietnamese("searchhost.exe"));
    CHECK(b.vietnamese("notepad.exe"));
    CHECK(b.known("notepad.exe"));
    b.parse("bad line\nx.exe\t2\n\tn\nok.exe\t0\r\n");
    CHECK(!b.vietnamese("ok.exe"));
    CHECK(!b.known("x.exe"));
    CHECK_EQ(b.entries().size(), static_cast<size_t>(1));
}

TEST(app_language_webview2_and_console_keys) {
    AppLanguageStore s;
    s.set(appIdentity("msedgewebview2.exe", "ms-teams.exe"), false);  // TIP inside WebView2
    CHECK(!s.vietnamese("ms-teams.exe"));                             // app side: fg exe
    CHECK(s.vietnamese("msedgewebview2.exe"));
    s.set("conhost.exe", false);                                      // TIP in conhost
    CHECK(!s.vietnamese(hostIdentity("ConsoleWindowClass", "cmd.exe")));  // hook / tray
}

TEST(windows_per_app_input_option) {
    CHECK(perAppInputFromSpi(true, 1) == PerAppInput::On);
    CHECK(perAppInputFromSpi(true, 0) == PerAppInput::Off);
    CHECK(perAppInputFromSpi(false, 1) == PerAppInput::Unknown);
    CHECK(hotkeyNote(SwitchHotkey::CtrlShift, PerAppInput::Off) == HotkeyNote::TipRemembers);
    CHECK(hotkeyNote(SwitchHotkey::AltZ, PerAppInput::Unknown) == HotkeyNote::TipRemembers);
    CHECK(hotkeyNote(SwitchHotkey::WinSpace, PerAppInput::On) == HotkeyNote::WindowsPerApp);
    CHECK(hotkeyNote(SwitchHotkey::WinSpace, PerAppInput::Off) == HotkeyNote::WindowsGlobal);
    CHECK(hotkeyNote(SwitchHotkey::Off, PerAppInput::Unknown) == HotkeyNote::WindowsUnknown);
    CHECK(perAppAction(PerAppInput::Off) == PerAppAction::Enable);
    CHECK(perAppAction(PerAppInput::On) == PerAppAction::Disable);
    CHECK(perAppAction(PerAppInput::Unknown) == PerAppAction::OpenSettings);
    CHECK(perAppNeedsSettingsPage(true, PerAppInput::Off));
    CHECK(perAppNeedsSettingsPage(true, PerAppInput::Unknown) && perAppNeedsSettingsPage(false, PerAppInput::Unknown));
    CHECK(!perAppNeedsSettingsPage(true, PerAppInput::On));
    CHECK(perAppNeedsSettingsPage(false, PerAppInput::On) && !perAppNeedsSettingsPage(false, PerAppInput::Off));
    CHECK(parseSwitchHotkey("win-space") == SwitchHotkey::WinSpace);
}

// 2026-10 field report: Ctrl+Shift (a habit from other input methods) did nothing in a newly opened app until
// Win+Space brought VietTelex back — the chord lives in the TIP, inactive on ENG.
TEST(ctrl_shift_from_another_keyboard_activates_viettelex) {
    // Chord bookkeeping from low-level events (L/R variants, as WH_KEYBOARD_LL reports them).
    uint8_t held = chordHeldAfter(0, 0xA2, true);  // LCtrl down
    CHECK(held == kModCtrl);
    held = chordHeldAfter(held, 0xA1, true);       // RShift down
    CHECK(held == (kModCtrl | kModShift));
    ModifierChord chord;
    CHECK(!chord.note(kModCtrl));
    CHECK(!chord.note(held));                      // armed
    CHECK(chord.note(chordHeldAfter(held, 0xA1, false)));  // release -> fires once
    CHECK(isChordModifierVk(0x5B) && !isChordModifierVk('A'));

    // Decision at fire time.
    const unsigned enUS = 0x0409;
    CHECK(foreignChordAction(SwitchHotkey::CtrlShift, 0, enUS, false) == ForeignChord::ActivateVietTelex);
    CHECK(foreignChordAction(SwitchHotkey::CtrlShift, 0, 0, false) == ForeignChord::ActivateVietTelex);  // unknown layout
    CHECK(foreignChordAction(SwitchHotkey::CtrlShift, 1, enUS, false) == ForeignChord::RelayToTip);  // TIP active (V)
    CHECK(foreignChordAction(SwitchHotkey::CtrlShift, 2, enUS, false) == ForeignChord::RelayToTip);  // TIP active (E)
    CHECK(foreignChordAction(SwitchHotkey::CtrlShift, 0, 0x042A, false) == ForeignChord::Ignore);  // vi-VN already
    CHECK(foreignChordAction(SwitchHotkey::CtrlShift, 0, enUS, true) == ForeignChord::Ignore);   // game / fullscreen
    CHECK(foreignChordAction(SwitchHotkey::CtrlShift, 1, 0x042A, true) == ForeignChord::Ignore);  // …the TIP too
    CHECK(foreignChordAction(SwitchHotkey::AltZ, 1, 0x042A, false) == ForeignChord::Ignore);
    CHECK(foreignChordAction(SwitchHotkey::WinSpace, 0, enUS, false) == ForeignChord::Ignore);
    CHECK(foreignChordAction(SwitchHotkey::AltZ, 0, enUS, false) == ForeignChord::Ignore);
    CHECK(foreignChordAction(SwitchHotkey::Off, 0, enUS, false) == ForeignChord::Ignore);
    CHECK(chordWatcherWanted(SwitchHotkey::CtrlShift));
    CHECK(!chordWatcherWanted(SwitchHotkey::AltZ) && !chordWatcherWanted(SwitchHotkey::WinSpace));
    CHECK(chordToggleAllowed(true, false, false, false));
    CHECK(!chordToggleAllowed(true, true, false, false));   // fires on release only
    CHECK(!chordToggleAllowed(true, false, true, false));   // game / fullscreen
    CHECK(!chordToggleAllowed(true, false, false, true));   // Ctrl+Shift+click / drag
    CHECK(!chordToggleAllowed(false, false, false, false));

    // Which input locale to request.
    const uintptr_t list[] = {0x04090409, 0x042A042A, 0xF0C1042A};
    CHECK(pickVietnameseHkl(list, 3) == 0x042A042A);
    const uintptr_t noVi[] = {0x04090409, 0x04110411};
    CHECK(pickVietnameseHkl(noVi, 2) == 0);
    CHECK(pickVietnameseHkl(nullptr, 0) == 0);

    // Root cause: another keyboard is Windows' default input method.
    CHECK(defaultInputAdvice(SwitchHotkey::CtrlShift, enUS) == DefaultInputAdvice::MakeVietTelexDefault);
    CHECK(defaultInputAdvice(SwitchHotkey::AltZ, enUS) == DefaultInputAdvice::MakeVietTelexDefault);
    CHECK(defaultInputAdvice(SwitchHotkey::CtrlShift, 0x042A) == DefaultInputAdvice::None);
    CHECK(defaultInputAdvice(SwitchHotkey::CtrlShift, 0) == DefaultInputAdvice::None);  // unreadable
    CHECK(defaultInputAdvice(SwitchHotkey::WinSpace, enUS) == DefaultInputAdvice::None);
    CHECK_EQ(defaultLayoutOrTipSpec(0x042A, "{A}", "{B}"), std::string("0x042A:{A}{B}"));
    // The welcome window pre-ticks the same fix.
    CHECK(welcomeOffersDefaultInput(SwitchHotkey::CtrlShift, enUS));
    CHECK(!welcomeOffersDefaultInput(SwitchHotkey::CtrlShift, 0x042A));
    CHECK(!welcomeOffersDefaultInput(SwitchHotkey::WinSpace, enUS));
}

// 2026-10 field report (user of another input method): "không chuyển được Việt/Anh dù đã đặt Ctrl+Shift".
// Windows' own input hotkeys (HKCU\Keyboard Layout\Toggle) on Ctrl+Shift switch the
// keyboard on the same press as VietTelex's toggle.
TEST(windows_ctrl_shift_hotkey_clash) {
    // Parsing: missing / garbage -> the default; "1".."4" as documented.
    CHECK(parseWinToggle(false, "2", WinToggle::AltShift) == WinToggle::AltShift);
    CHECK(parseWinToggle(true, "2", WinToggle::AltShift) == WinToggle::CtrlShift);
    CHECK(parseWinToggle(true, "3", WinToggle::AltShift) == WinToggle::None);
    CHECK(parseWinToggle(true, "4", WinToggle::AltShift) == WinToggle::Grave);
    CHECK(parseWinToggle(true, "", WinToggle::CtrlShift) == WinToggle::CtrlShift);
    CHECK(parseWinToggle(true, "9", WinToggle::CtrlShift) == WinToggle::CtrlShift);
    CHECK(parseWinToggle(true, "12", WinToggle::CtrlShift) == WinToggle::CtrlShift);
    for (int i = 1; i <= 4; ++i) {
        const WinToggle t = static_cast<WinToggle>(i);
        CHECK(parseWinToggle(true, winToggleValue(t), WinToggle::None) == t);
    }
    // Nothing stored: Windows' defaults (languages Left Alt+Shift, layouts Ctrl+Shift).
    WinToggles w = readWinToggles(false, "", false, "", false, "");
    CHECK(w.language == WinToggle::AltShift && w.layout == WinToggle::CtrlShift);
    // "Language Hotkey" wins over the legacy "Hotkey"; the legacy one is used alone.
    w = readWinToggles(true, "1", true, "2", true, "3");
    CHECK(w.language == WinToggle::AltShift && w.layout == WinToggle::None);
    w = readWinToggles(false, "", true, "2", true, "3");
    CHECK(w.language == WinToggle::CtrlShift);

    // Clash: Ctrl+Shift between languages (the field report).
    WinToggles lang;
    lang.language = WinToggle::CtrlShift;
    lang.layout = WinToggle::None;
    CHECK(winHotkeyClash(SwitchHotkey::CtrlShift, lang, false) == WinHotkeyClash::LanguageSwitch);
    CHECK(winHotkeyClash(SwitchHotkey::AltZ, lang, false) == WinHotkeyClash::None);       // not our key
    CHECK(winHotkeyClash(SwitchHotkey::WinSpace, lang, false) == WinHotkeyClash::None);
    // Default layout hotkey (Ctrl+Shift): harmless with VietTelex alone in vi-VN...
    const WinToggles dflt;
    CHECK(winHotkeyClash(SwitchHotkey::CtrlShift, dflt, false) == WinHotkeyClash::None);
    // ...but jumps to Microsoft's Vietnamese keyboard when it is in the list too.
    CHECK(winHotkeyClash(SwitchHotkey::CtrlShift, dflt, true) == WinHotkeyClash::LayoutSwitch);

    // Fix: languages back to Left Alt+Shift, no Ctrl+Shift left anywhere.
    WinToggleFix f = winToggleFix(lang);
    CHECK(f.changeLanguage && f.language == WinToggle::AltShift);
    CHECK(!f.changeLayout);
    f = winToggleFix(dflt);
    CHECK(!f.changeLanguage);
    CHECK(f.changeLayout && f.layout == WinToggle::None);
    WinToggles grave;  // languages on `, layouts on Ctrl+Shift
    grave.language = WinToggle::Grave;
    f = winToggleFix(grave);
    CHECK(!f.changeLanguage && f.language == WinToggle::Grave);
    CHECK(f.changeLayout && f.layout == WinToggle::None);
    WinToggles swapped;  // languages Ctrl+Shift, layouts Alt+Shift: layouts must not collide
    swapped.language = WinToggle::CtrlShift;
    swapped.layout = WinToggle::AltShift;
    f = winToggleFix(swapped);
    CHECK(f.changeLanguage && f.language == WinToggle::AltShift);
    CHECK(f.changeLayout && f.layout == WinToggle::None);
    // After any fix there is no clash left.
    for (const WinToggles& before : {lang, dflt, grave, swapped}) {
        const WinToggleFix x = winToggleFix(before);
        WinToggles after;
        after.language = x.language;
        after.layout = x.layout;
        CHECK(winHotkeyClash(SwitchHotkey::CtrlShift, after, true) == WinHotkeyClash::None);
    }
}

// 2026-10 perf audit H1/H2: the default Ctrl+Shift watcher kept WH_MOUSE_LL (and raw
// input) installed for good — every mouse move woke the high-priority hook thread.
TEST(hook_needs_mouse_only_while_typing_or_chord_armed) {
    // Default install: watcher only. Keyboard hook yes, mouse hook no...
    HookNeeds n = hookNeeds(false, true, false, false);
    CHECK(n.keyboard && !n.mouse);
    // ...until Ctrl+Shift are held together (a click must cancel the toggle).
    n = hookNeeds(false, true, true, false);
    CHECK(n.keyboard && n.mouse);
    // Typing (hook / Direct): both, a click resets the word.
    n = hookNeeds(true, false, false, false);
    CHECK(n.keyboard && n.mouse);
    // Nothing wanted: nothing installed (armed state of a dead watcher is irrelevant).
    n = hookNeeds(false, false, true, false);
    CHECK(!n.keyboard && !n.mouse);
    // Game / fullscreen / Chế độ game: unhooked, not just flagged.
    n = hookNeeds(true, true, true, true);
    CHECK(!n.keyboard && !n.mouse);
}

// ---- Công cụ văn bản (text_action_logic.h) ----------------------------------------------

namespace {
std::vector<uint8_t> readAll(const char* path) {
    std::vector<uint8_t> b;
    if (FILE* f = std::fopen(path, "rb")) {
        uint8_t buf[65536];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) b.insert(b.end(), buf, buf + n);
        std::fclose(f);
    }
    return b;
}
}  // namespace

TEST(text_action_hotkey_choices) {
    unsigned mods = 0, vk = 0;
    CHECK(!addTonesHotkeyKeys("off", mods, vk));  // default: nothing registered
    CHECK(!addTonesHotkeyKeys("bogus", mods, vk));
    CHECK_EQ(addTonesHotkeyIndex("bogus"), size_t{0});
    CHECK(addTonesHotkeyKeys("ctrl-alt-t", mods, vk));
    CHECK_EQ(mods, 3u);  // MOD_CONTROL | MOD_ALT
    CHECK_EQ(vk, static_cast<unsigned>('T'));
    CHECK(addTonesHotkeyKeys("win-alt-t", mods, vk) && mods == 9u);
    CHECK_EQ(addTonesHotkeyIndex("ctrl-shift-t"), size_t{2});
    CHECK(kTextToolMenuOrder[0] == text::Tool::AddTones);
}

TEST(text_action_transform) {
    std::u16string out;
    CHECK(transformText(text::Tool::Upper, u"tiếng việt", nullptr, out) && out == u"TIẾNG VIỆT");
    CHECK(transformText(text::Tool::StripDiacritics, u"Đường đi", nullptr, out) && out == u"Duong di");
    CHECK(!transformText(text::Tool::Upper, u"ABC 123", nullptr, out));        // unchanged -> nothing
    CHECK(!transformText(text::Tool::Lower, u"", nullptr, out));               // empty
    CHECK(!transformText(text::Tool::AddTones, u"toi di hoc", nullptr, out));  // no data
    std::u16string big(kTextToolMaxLength + 1, u'a');
    CHECK(!transformText(text::Tool::Upper, big, nullptr, out));  // over the cap
    // NFD input (some apps store decomposed text) comes back NFC
    CHECK(transformText(text::Tool::Lower, u"TIẾNG", nullptr, out) && out == u"tiếng");

    const std::vector<uint8_t> vl = readAll(VTX_KB_RESOURCES "/vnlexicon.bin");
    const std::vector<uint8_t> el = readAll(VTX_KB_RESOURCES "/enlexicon.bin");
    const std::vector<uint8_t> lm = readAll(VTX_KB_RESOURCES "/vnlm.bin");
    addtones::LanguageData d;
    CHECK(d.load(vl.data(), vl.size(), el.data(), el.size(), lm.data(), lm.size()));
    CHECK(d.lm.ok());
    CHECK(transformText(text::Tool::AddTones, u"toi di hoc hom nay", &d, out) && out == u"tôi đi học hôm nay");
    CHECK(!transformText(text::Tool::AddTones, u"hello world", &d, out));  // English: unchanged
}

TEST(text_action_clipboard_policy) {
    CHECK(clipboardFallbackAllowed("notepad.exe", false, "Notepad"));
    CHECK(clipboardFallbackAllowed("chrome.exe", false, "Chrome_WidgetWin_1"));
    CHECK(!clipboardFallbackAllowed("conhost.exe", true, "ConsoleWindowClass"));  // Ctrl+C = interrupt
    CHECK(!clipboardFallbackAllowed("windowsterminal.exe", false, "CASCADIA_HOSTING_WINDOW_CLASS"));
    CHECK(!clipboardFallbackAllowed("mintty.exe", false, "mintty"));
    CHECK(!clipboardFallbackAllowed("mstsc.exe", false, "TscShellContainerClass"));  // keys go remote
    CHECK(clipboardFormatKind(13) == ClipFormatKind::Global);      // CF_UNICODETEXT
    CHECK(clipboardFormatKind(8) == ClipFormatKind::Global);       // CF_DIB
    CHECK(clipboardFormatKind(0xC0A1) == ClipFormatKind::Global);  // registered (HTML Format…)
    CHECK(clipboardFormatKind(2) == ClipFormatKind::Skip);         // CF_BITMAP: re-synthesised
    CHECK(clipboardFormatKind(14) == ClipFormatKind::EnhMetafile);
    CHECK(clipboardFormatKind(0x250) == ClipFormatKind::Skip);     // CF_PRIVATEFIRST range
    CHECK(isShellSurfaceClass("Shell_TrayWnd") && isShellSurfaceClass("NotifyIconOverflowWindow"));
    // Log 1.3.23: opening the Win+Space keyboard list made the tray icon show explorer's
    // state (V) instead of the app's (E).
    CHECK(isShellSurfaceClass("Shell_InputSwitchTopLevelWindow"));
    CHECK(!isShellSurfaceClass("Notepad") && !isShellSurfaceClass("Chrome_WidgetWin_1"));
}

// Regression (text tools, not yet released): Công cụ văn bản's WM_APP + 0x61/0x62 were the updater's "check finished"
// / "download finished" too, and text_actions sees every main-window message first — the
// in-app update never got its result. One list, no duplicates.
TEST(main_window_messages_are_distinct) {
    using namespace vtx::app;
    const size_t n = sizeof kMainWindowMessages / sizeof kMainWindowMessages[0];
    for (size_t i = 0; i < n; ++i) {
        CHECK(kMainWindowMessages[i] >= kWmApp && kMainWindowMessages[i] < 0xC000u);
        for (size_t j = i + 1; j < n; ++j) CHECK(kMainWindowMessages[i] != kMainWindowMessages[j]);
    }
}

// ---- UI strings (app/src/strings.cpp is portable) ---------------------------------------
#include <cwchar>
#include <string>

#include <viettelex/vtx_engine.h>

#include "strings.h"

// 2026-10 UX audit: Windows keyboards have no ⌫ glyph ("Backspace"), the auto-restore
// example read "retore → retore" (looked like nothing happens), and the tray item that
// only hides the icon was enumerated as "Quit".
TEST(ui_strings_windows_wording) {
    using namespace vtx::app;
    for (int en = 0; en < 2; ++en) {
        setEnglish(en != 0);
        for (int i = 0; i < static_cast<int>(S::Count); ++i) {
            const wchar_t* s = tr(static_cast<S>(i));
            CHECK(s != nullptr);
            if (s) CHECK(std::wcschr(s, L'⌫') == nullptr);  // ⌫
        }
        const wchar_t* restore = tr(S::AutoRestoreDesc);
        CHECK(std::wcsstr(restore, L"retore → retore") == nullptr);
        CHECK(std::wcsstr(restore, L"“tet” → “text”") != nullptr);  // engine output, checked below
    }
    // The example is what the engine does with the default settings: "text" shows "tet"
    // while typing and is restored to "text" at the word end.
    vtx_engine* e = vtx_create();
    vtx_set_flags(e, vtx::Settings().engineFlags());
    vtx_action a;
    for (char c : std::string("text")) vtx_feed(e, static_cast<uint32_t>(c), &a);
    uint16_t buf[VTX_MAX_TEXT + 1];
    int32_t n = vtx_composed(e, buf, VTX_MAX_TEXT + 1);
    CHECK(std::u16string(reinterpret_cast<const char16_t*>(buf), static_cast<size_t>(n)) == u"tet");
    n = vtx_commit_text(e, 1, buf, VTX_MAX_TEXT + 1);
    CHECK(std::u16string(reinterpret_cast<const char16_t*>(buf), static_cast<size_t>(n)) == u"text");
    vtx_destroy(e);
    setEnglish(false);
    CHECK(std::wcscmp(tr(S::MenuHideTray), L"Ẩn biểu tượng khay") == 0);
    CHECK(std::wcscmp(tr(S::SecHints), L"Gợi ý cạnh con trỏ") == 0);
}

// Word prediction follows a Windows setting users could not find from VietTelex: the
// Chính tả page shows its state ("Gợi ý chữ khi gõ") with a button to ms-settings:typing.
TEST(ui_strings_text_prediction_card) {
    using namespace vtx::app;
    CHECK(textPredictionState(true) == S::TextPredictionOn);
    CHECK(textPredictionState(false) == S::TextPredictionOff);
    setEnglish(false);
    CHECK(std::wcscmp(tr(S::TextPrediction), L"Gợi ý chữ khi gõ") == 0);
    CHECK(std::wcscmp(tr(S::TextPredictionButton), L"Mở cài đặt Gõ phím của Windows…") == 0);
    const std::wstring on = textPredictionDesc(true), off = textPredictionDesc(false);
    CHECK(on.rfind(L"Đang bật", 0) == 0);
    CHECK(off.rfind(L"Đang tắt — bật trong Cài đặt Windows", 0) == 0);
    CHECK(on.find(tr(S::TextPredictionCaption)) != std::wstring::npos);  // caption follows the state
    CHECK(off.find(tr(S::TextPredictionCaption)) != std::wstring::npos);
    setEnglish(true);
    CHECK(textPredictionDesc(true).rfind(L"On.", 0) == 0);
    CHECK(textPredictionDesc(false).rfind(L"Off", 0) == 0);
    CHECK(std::wcsstr(tr(S::TextPredictionCaption), L"physical keyboard") != nullptr);
    setEnglish(false);
    CHECK(std::wstring(vtx::kTypingSettingsUri) == L"ms-settings:typing");  // what the button opens
}


// "Override for default input method" (field report 1.3.14: set by hand after install).
TEST(default_input_method_override) {
    const std::string clsid = "{12345678-1234-1234-1234-123456789ABC}";
    const std::string prof = "{87654321-4321-4321-4321-CBA987654321}";
    const std::string spec = inputMethodOverrideSpec(0x042A, clsid, prof);
    CHECK_EQ(spec, std::string("042A:{12345678-1234-1234-1234-123456789ABC}{87654321-4321-4321-4321-CBA987654321}"));
    CHECK(overrideState(true, spec, 0x042A, clsid, prof) == OverrideState::VietTelex);
    CHECK(overrideState(true, "0x042a:{12345678-1234-1234-1234-123456789abc}{87654321-4321-4321-4321-cba987654321};",
                        0x042A, clsid, prof) == OverrideState::VietTelex);
    CHECK(overrideState(false, "", 0x042A, clsid, prof) == OverrideState::None);
    CHECK(overrideState(true, "", 0x042A, clsid, prof) == OverrideState::None);
    CHECK(overrideState(true, "0409:00000409", 0x042A, clsid, prof) == OverrideState::Other);
    // Windows' own Vietnamese keyboard forced as default: same language, not VietTelex.
    CHECK(overrideState(true, "042A:0000042A", 0x042A, clsid, prof) == OverrideState::Other);
    const unsigned enUS = 0x0409;
    CHECK(defaultInputAdvice(SwitchHotkey::CtrlShift, 0x042A, OverrideState::Other) ==
          DefaultInputAdvice::MakeVietTelexDefault);  // vi-VN default, but not VietTelex
    CHECK(defaultInputAdvice(SwitchHotkey::CtrlShift, enUS, OverrideState::VietTelex) == DefaultInputAdvice::None);
    CHECK(defaultInputAdvice(SwitchHotkey::CtrlShift, enUS, OverrideState::None) ==
          DefaultInputAdvice::MakeVietTelexDefault);
    CHECK(defaultInputAdvice(SwitchHotkey::CtrlShift, 0x042A, OverrideState::None) == DefaultInputAdvice::None);
    CHECK(defaultInputAdvice(SwitchHotkey::WinSpace, enUS, OverrideState::Other) == DefaultInputAdvice::None);
}

// (2.0.8) Portable: the hook types in our own windows; "notepad.exe" in Settings -> Ứng dụng
// came out "notepad.ễ". A field marked "keys as typed" is left alone like a password box.
TEST(portable_hook_leaves_as_typed_fields_alone) {
    CHECK(portableComposesHere(false, true, false, false));   // an ordinary field: composed
    CHECK(!portableComposesHere(false, true, false, true));   // marked: keys as typed
    CHECK(!portableComposesHere(false, true, true, false));   // password box, as before
    CHECK(!portableComposesHere(false, false, false, false)); // the app is in English
    CHECK(!portableComposesHere(true, true, false, false));   // a Vietnamese keyboard is active there
}
