// #225: typing into apps that run as administrator — the two opt-in switches (core/raise.h).
#include <string>

#include "raise.h"
#include "settings.h"
#include "test.h"

using namespace vtx;
using namespace vtx::app;

namespace {
RaiseState st(RaiseMode m) {
    RaiseState s;
    s.mode = m;
    return s;
}
}  // namespace

TEST(raise_switches_off_by_default_and_exclusive) {
    Settings s;
    CHECK(!s.uiAccessMode && !s.adminAtStartup);
    CHECK(raiseMode(s) == RaiseMode::Off);
    setRaiseSwitch(s, &Settings::uiAccessMode, true);
    CHECK(raiseMode(s) == RaiseMode::UiAccess);
    setRaiseSwitch(s, &Settings::adminAtStartup, true);  // turning one on turns the other off
    CHECK(s.adminAtStartup && !s.uiAccessMode);
    CHECK(raiseMode(s) == RaiseMode::Admin);
    setRaiseSwitch(s, &Settings::uiAccessMode, true);
    CHECK(s.uiAccessMode && !s.adminAtStartup);
    setRaiseSwitch(s, &Settings::uiAccessMode, false);  // off touches nothing else
    CHECK(raiseMode(s) == RaiseMode::Off);
    // Both on (hand-edited registry): the elevated start wins.
    s.uiAccessMode = s.adminAtStartup = true;
    CHECK(raiseMode(s) == RaiseMode::Admin);
    // Any other switch is not one of these.
    CHECK(isRaiseSwitch(&Settings::uiAccessMode) && isRaiseSwitch(&Settings::adminAtStartup));
    CHECK(!isRaiseSwitch(&Settings::gameMode));
    Settings t;
    setRaiseSwitch(t, &Settings::gameMode, true);
    CHECK(!t.gameMode);
}

TEST(raise_off_costs_nothing_at_start) {
    // Off: this process stays whatever it is, however it was started.
    RaiseState s = st(RaiseMode::Off);
    CHECK(planRaiseStart(s) == RaiseStart::Stay);
    s.portable = true;
    CHECK(planRaiseStart(s) == RaiseStart::Stay);
    CHECK(raiseOutcome(s) == RaiseFailure::None);
}

TEST(raise_start_plan) {
    CHECK(planRaiseStart(st(RaiseMode::UiAccess)) == RaiseStart::RelaunchUiAccess);
    CHECK(planRaiseStart(st(RaiseMode::Admin)) == RaiseStart::RunAdminTask);
    // The raised instance itself (or a failed attempt's product) never raises again: no loop.
    for (RaiseMode m : {RaiseMode::UiAccess, RaiseMode::Admin}) {
        RaiseState s = st(m);
        s.raisedArg = true;
        CHECK(planRaiseStart(s) == RaiseStart::Stay);
        s = st(m);
        s.appRunning = true;  // hand the request to the running instance instead
        CHECK(planRaiseStart(s) == RaiseStart::Stay);
        s = st(m);
        s.oneShot = true;  // --setup-user, --cleanup-user, the elevated helpers
        CHECK(planRaiseStart(s) == RaiseStart::Stay);
        s = st(m);
        s.elevated = true;  // started "as administrator" by hand: nothing to add
        CHECK(planRaiseStart(s) == RaiseStart::Stay);
    }
    RaiseState s = st(RaiseMode::UiAccess);
    s.hasUiAccess = true;
    CHECK(planRaiseStart(s) == RaiseStart::Stay);
    s = st(RaiseMode::UiAccess);
    s.portable = true;  // no signed variant in a secure location: never tried
    CHECK(planRaiseStart(s) == RaiseStart::Stay);
    s = st(RaiseMode::Admin);
    s.portable = true;  // the task works for a portable copy too
    CHECK(planRaiseStart(s) == RaiseStart::RunAdminTask);
}

TEST(raise_outcome_is_reported_when_the_right_was_not_granted) {
    RaiseState s = st(RaiseMode::UiAccess);
    s.raisedArg = true;
    CHECK(raiseOutcome(s) == RaiseFailure::UiAccessNotGranted);
    s.hasUiAccess = true;
    CHECK(raiseOutcome(s) == RaiseFailure::None);
    s = st(RaiseMode::Admin);
    s.raisedArg = true;
    CHECK(raiseOutcome(s) == RaiseFailure::NotElevated);
    s.elevated = true;
    CHECK(raiseOutcome(s) == RaiseFailure::None);
    // Not started by a raise attempt: nothing to report (the attempt reports its own error).
    CHECK(raiseOutcome(st(RaiseMode::UiAccess)) == RaiseFailure::None);
    CHECK(raiseOutcome(st(RaiseMode::Admin)) == RaiseFailure::None);
}

TEST(raise_uiaccess_availability) {
    CHECK(uiAccessAvailability(true, true, true, true) == UiAccessBlock::Portable);
    CHECK(uiAccessAvailability(false, false, true, true) == UiAccessBlock::NoVariant);
    CHECK(uiAccessAvailability(false, true, false, true) == UiAccessBlock::NotSecureLocation);
    CHECK(uiAccessAvailability(false, true, true, false) == UiAccessBlock::NotSigned);
    CHECK(uiAccessAvailability(false, true, true, true) == UiAccessBlock::None);
}

TEST(raise_secure_location) {
    const std::wstring pf = L"C:\\Program Files", pf86 = L"C:\\Program Files (x86)", win = L"C:\\Windows";
    CHECK(inSecureLocation(L"C:\\Program Files\\VietTelex", pf, pf86, win));
    CHECK(inSecureLocation(L"c:\\program files\\viettelex\\", pf, pf86, win));  // case, trailing slash
    CHECK(inSecureLocation(L"C:/Program Files (x86)/VietTelex", pf, pf86, win));
    CHECK(inSecureLocation(L"C:\\Windows\\System32", pf, pf86, win));
    CHECK(inSecureLocation(L"C:\\Program Files", pf, pf86, win));
    // A sibling whose name merely starts the same is not inside.
    CHECK(!inSecureLocation(L"C:\\Program Files Extra\\VietTelex", pf, pf86, win));
    CHECK(!inSecureLocation(L"C:\\Users\\a\\Downloads\\VietTelex", pf, pf86, win));
    CHECK(!inSecureLocation(L"D:\\Program Files\\VietTelex", pf, pf86, win));
    CHECK(!inSecureLocation(L"C:\\Users\\a", L"", L"", L""));  // unknown roots never match
    CHECK(!inSecureLocation(L"", pf, pf86, win));
}

TEST(raise_outside_pointers_name_the_plain_program) {
    CHECK(plainExePath(L"C:\\Program Files\\VietTelex\\VietTelexUia.exe") == L"C:\\Program Files\\VietTelex\\VietTelex.exe");
    CHECK(plainExePath(L"C:/PF/VietTelex/viettelexuia.EXE") == L"C:/PF/VietTelex/VietTelex.exe");
    CHECK(plainExePath(L"VietTelexUia.exe") == L"VietTelex.exe");
    CHECK(plainExePath(L"C:\\PF\\VietTelex\\VietTelex.exe") == L"C:\\PF\\VietTelex\\VietTelex.exe");
    CHECK(plainExePath(L"C:\\VietTelexUia.exe\\Other.exe") == L"C:\\VietTelexUia.exe\\Other.exe");
    CHECK(plainExePath(L"C:\\PF\\MyVietTelexUia.exe") == L"C:\\PF\\MyVietTelexUia.exe");
    CHECK(plainExePath(L"").empty());
}

TEST(raise_admin_availability) {
    CHECK(adminAvailability(3, false) == AdminBlock::None);              // administrator, unelevated
    CHECK(adminAvailability(2, true) == AdminBlock::None);               // elevated now
    CHECK(adminAvailability(1, true) == AdminBlock::None);               // UAC off / built-in Administrator
    CHECK(adminAvailability(1, false) == AdminBlock::NotAdministrator);  // standard user
    CHECK(adminAvailability(0, false) == AdminBlock::NotAdministrator);  // unreadable token
}

TEST(raise_admin_task_name_and_xml) {
    const std::wstring sid = L"S-1-5-21-1111-2222-3333-1001";
    const std::wstring name = adminTaskName(sid);
    CHECK(name == L"VietTelex elevated start (S-1-5-21-1111-2222-3333-1001)");
    CHECK(isAdminTaskName(name));
    CHECK(!isAdminTaskName(L"VietTelex elevated start ()"));
    CHECK(!isAdminTaskName(L"VietTelex elevated start (S-1-5\" /f & calc)"));
    CHECK(!isAdminTaskName(L"Other task (S-1-5-21-1)"));
    CHECK(!isAdminTaskName(L""));
    const std::wstring xml = adminTaskXml(L"C:\\Program Files\\A&B <x>\\VietTelex.exe", sid, L"2027-03-25T00:00:00");
    auto has = [&](const wchar_t* s) { return xml.find(s) != std::wstring::npos; };
    CHECK(has(L"<RunLevel>HighestAvailable</RunLevel>"));
    CHECK(has(L"<LogonType>InteractiveToken</LogonType>"));
    CHECK(has(L"<UserId>S-1-5-21-1111-2222-3333-1001</UserId>"));
    CHECK(has(L"<Command>C:\\Program Files\\A&amp;B &lt;x&gt;\\VietTelex.exe</Command>"));  // escaped
    CHECK(has(L"<Arguments>--background --raised</Arguments>"));
    // Never starts by itself, never killed after 3 days, runs on battery, one instance.
    CHECK(!has(L"LogonTrigger") && !has(L"BootTrigger"));
    CHECK(has(L"<ExecutionTimeLimit>PT0S</ExecutionTimeLimit>"));
    CHECK(has(L"<DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>"));
    CHECK(has(L"<MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>"));
    // Self-removing: an expiry on its only trigger + DeleteExpiredTaskAfter.
    CHECK(has(L"<EndBoundary>2027-03-25T00:00:00</EndBoundary>"));
    CHECK(has(L"<DeleteExpiredTaskAfter>PT0S</DeleteExpiredTaskAfter>"));
    CHECK(kAdminTaskLifeDays >= 30);
}

TEST(raise_admin_tasks_found_in_schtasks_csv) {
    const std::wstring csv =
        L"\"\\Microsoft\\Windows\\Defrag\\ScheduledDefrag\",\"N/A\",\"Ready\"\r\n"
        L"\"\\VietTelex elevated start (S-1-5-21-1-2-3-1001)\",\"N/A\",\"Ready\"\r\n"
        L"\"\\VietTelex elevated start (S-1-5-21-1-2-3-1002)\",\"Không áp dụng\",\"Sẵn sàng\"\r\n"
        L"\"\\VietTelex elevated start (S-1-5-21-1-2-3-1001)\",\"N/A\",\"Ready\"\r\n"  // listed twice
        L"\"\\VietTelex elevated start (x & del)\",\"N/A\",\"Ready\"\r\n"
        L"\r\n";
    const std::vector<std::wstring> names = adminTasksInCsv(csv);
    CHECK_EQ(names.size(), size_t(2));
    if (names.size() == 2) {
        CHECK(names[0] == L"VietTelex elevated start (S-1-5-21-1-2-3-1001)");
        CHECK(names[1] == L"VietTelex elevated start (S-1-5-21-1-2-3-1002)");
    }
    CHECK(adminTasksInCsv(L"").empty());
    CHECK(adminTasksInCsv(L"INFO: There are no scheduled tasks presently available.\r\n").empty());
}
