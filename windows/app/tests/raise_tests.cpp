// #225: typing into apps that run as administrator — the opt-in switch (core/raise.h).
#include <string>

#include "raise.h"
#include "settings.h"
#include "strings.h"
#include "test.h"

using namespace vtx;
using namespace vtx::app;

namespace {
RaiseState on() {
    RaiseState s;
    s.on = true;
    return s;
}
}  // namespace

TEST(raise_off_by_default_and_costs_nothing_at_start) {
    CHECK(!Settings().adminAtStartup);
    // Off: this process stays whatever it is, however it was started.
    RaiseState s;
    CHECK(!raiseRunsTask(s));
    CHECK(!raiseNotElevated(s));
    s.raisedArg = true;  // a stale task ran it after the switch went off: nothing to report
    CHECK(!raiseRunsTask(s) && !raiseNotElevated(s));
}

TEST(raise_start_plan) {
    CHECK(raiseRunsTask(on()));
    // The elevated instance itself (or a failed attempt's product) never runs the task again: no loop.
    RaiseState s = on();
    s.raisedArg = true;
    CHECK(!raiseRunsTask(s));
    s = on();
    s.appRunning = true;  // hand the request to the running instance instead
    CHECK(!raiseRunsTask(s));
    s = on();
    s.oneShot = true;  // --setup-user, --cleanup-user, the elevated helpers
    CHECK(!raiseRunsTask(s));
    s = on();
    s.elevated = true;  // started "as administrator" by hand: nothing to add
    CHECK(!raiseRunsTask(s));
}

TEST(raise_outcome_is_reported_when_the_task_did_not_elevate) {
    RaiseState s = on();
    s.raisedArg = true;
    CHECK(raiseNotElevated(s));
    s.elevated = true;
    CHECK(!raiseNotElevated(s));
    // Not started by the task: nothing to report (the attempt reports its own failure).
    CHECK(!raiseNotElevated(on()));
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

// ---- 2.0.1 follow-ups: honest state with two sign-in sessions, notices that fit ----------

TEST(raise_gap_when_on_but_not_elevated) {
    CHECK(raiseGap(false, false, false) == RaiseGap::None);   // off: nothing to say
    CHECK(raiseGap(false, false, true) == RaiseGap::None);
    CHECK(raiseGap(true, true, false) == RaiseGap::None);     // on and elevated: as it says
    CHECK(raiseGap(true, true, true) == RaiseGap::None);
    CHECK(raiseGap(true, false, true) == RaiseGap::OtherSession);
    CHECK(raiseGap(true, false, false) == RaiseGap::Unknown);
}

TEST(raise_other_session_instance) {
    std::vector<SessionProc> procs = {{L"explorer.exe", 1, true}, {L"VietTelex.exe", 2, true}};
    CHECK(runsInOtherSession(procs, L"VietTelex.exe", 1));   // console + Remote Desktop, one user
    CHECK(runsInOtherSession(procs, L"viettelex.EXE", 1));   // image names compare without case
    CHECK(!runsInOtherSession(procs, L"VietTelex.exe", 2));  // that one is this session's own
    CHECK(!runsInOtherSession(procs, L"VietTelex", 1));
    // Another user's VietTelex (fast user switching) has its own task: not a reason.
    procs = {{L"VietTelex.exe", 3, false}};
    CHECK(!runsInOtherSession(procs, L"VietTelex.exe", 1));
    CHECK(!runsInOtherSession({}, L"VietTelex.exe", 1));
}

// Seen live: the other session's instance was the ELEVATED one, a normal process got no owner
// for it, and the reason shown was "unknown". The session's account decides then.
TEST(raise_other_session_instance_owner_unreadable) {
    CHECK(procOfSameUser(true, true, false));    // owner readable: it decides alone
    CHECK(!procOfSameUser(true, false, true));   // another user's process in a session listed as mine
    CHECK(procOfSameUser(false, false, true));   // elevated instance, same account's session
    CHECK(!procOfSameUser(false, false, false)); // elevated instance of another account
    CHECK(procNamed(L"VietTelex.exe", L"viettelex.EXE"));
    CHECK(!procNamed(L"VietTelex.exe", L"VietTelex"));
    const std::vector<SessionProc> procs = {{L"VietTelex.exe", 1, procOfSameUser(false, false, true)}};
    CHECK(runsInOtherSession(procs, L"VietTelex.exe", 2));
    CHECK(raiseGap(true, false, runsInOtherSession(procs, L"VietTelex.exe", 2)) == RaiseGap::OtherSession);
}

TEST(raise_off_confirmation_fits_the_instance) {
    CHECK(raiseOffNote(true, false) == RaiseOffNote::NextStart);
    CHECK(raiseOffNote(true, true) == RaiseOffNote::NextStart);  // this one is elevated: it keeps its rights
    CHECK(raiseOffNote(false, false) == RaiseOffNote::Plain);
    CHECK(raiseOffNote(false, true) == RaiseOffNote::PlainOtherSession);
}

TEST(raise_settings_reopens_after_the_switch_started_the_elevated_instance) {
    CHECK(raiseReopensSettings(true, true));
    CHECK(!raiseReopensSettings(true, false));   // started at sign-in: stays in the background
    CHECK(!raiseReopensSettings(false, true));
}

TEST(balloon_notices_fit_the_windows_banner) {
    // The API's own limits (NOTIFYICONDATAW szInfoTitle[64], szInfo[256]) and, well inside
    // them, what the Windows 11 banner shows without cutting (raise.h kBalloon*Budget).
    CHECK(kBalloonTitleBudget <= kBalloonTitleApiMax);
    CHECK(kBalloonTextBudget <= kBalloonTextApiMax);
    CHECK(balloonText(L"abc", L"") == L"abc");
    CHECK(balloonText(L"abc", L"app.exe") == L"abc (app.exe)");
    const std::wstring longExe(60, L'x');
    const std::wstring cut = balloonText(L"abc", longExe);
    CHECK_EQ(cut.size(), 3 + 3 + kBalloonExeChars);
    CHECK(cut.find(L'\u2026') != std::wstring::npos);
    const S titles[] = {S::ElevatedHookTitle, S::ElevatedComposeTitle, S::RaiseFailedTitle};
    const S withExe[] = {S::ElevatedNoticeTurnOn, S::ElevatedNoticeNotRaised};
    const S plain[] = {S::RaiseAdminFailed, S::RaiseOtherSession};
    for (bool en : {false, true}) {
        setEnglish(en);
        for (S t : titles) {
            CHECK(std::wstring(tr(t)).size() <= kBalloonTitleBudget);
            CHECK(!std::wstring(tr(t)).empty());
        }
        for (S t : withExe) CHECK(balloonText(tr(t), longExe).size() <= kBalloonTextBudget);
        for (S t : plain) CHECK(std::wstring(tr(t)).size() <= kBalloonTextBudget);
        // What to do comes first: the notice opens with the switch, not with the reason.
        const std::wstring turnOn = tr(S::ElevatedNoticeTurnOn);
        const std::wstring name = tr(S::AdminAtStartup);
        CHECK(turnOn.find(name) != std::wstring::npos);
        CHECK(turnOn.find(name) < 12);
    }
    setEnglish(false);
}
