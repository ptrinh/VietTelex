// #225: typing into apps that run as administrator — the opt-in switch (core/raise.h).
#include <string>

#include "raise.h"
#include "settings.h"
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
