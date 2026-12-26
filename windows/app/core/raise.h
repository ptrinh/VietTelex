// raise.h — typing into apps that run as administrator (#225). Pure decisions, unit-tested;
// the Win32 side is app/src/raise_win.cpp.
//
// The hook (Direct / hook fallback) cannot type into a window of a HIGHER integrity level
// than VietTelex.exe (UIPI). One opt-in way around it, OFF by default:
//
//   adminAtStartup VietTelex starts through a scheduled task registered "run with highest
//                  privileges": one UAC consent when the switch is turned on, none at logon.
//                  Works for the installed and the portable build, for a user who is in the
//                  Administrators group. A keyboard tool running with the highest privileges
//                  is a real exposure — hence opt-in, with a note next to the switch.
//
// Zero cost when off: one settings read at start decides, nothing runs per key, no extra
// process exists. When on, the plain VietTelex.exe that autostart / the Start menu runs
// lives for a moment: it runs the task and exits once the elevated instance is up. If that
// start fails it stays, runs normally and says why — typing never depends on it.
#pragma once
#include <string>
#include <vector>

namespace vtx::app {

// What this process is (read from its own token) and how it was started.
struct RaiseState {
    bool on = false;          // Settings::adminAtStartup
    bool elevated = false;    // TokenElevation
    bool raisedArg = false;   // "--raised": started BY the task — never runs it again
    bool appRunning = false;  // an instance already runs: hand over to it, start nothing
    bool oneShot = false;     // installer / uninstaller / helper invocations
};
// This (plain) process should run the task and leave.
bool raiseRunsTask(const RaiseState& s);
// Started by the task, yet not elevated (the task did not run with the rights): say so once.
bool raiseNotElevated(const RaiseState& s);

// ---- the switch is on, this process is not elevated (2.0.1 follow-up) -----------------
// One scheduled task per user, MultipleInstancesPolicy IgnoreNew: while the same user's
// elevated VietTelex runs in ANOTHER sign-in session (console + Remote Desktop), a start
// asked from this session starts nothing here — this session's VietTelex runs normally.
// Settings then says so next to the switch, and the notices name the reason.
// The words never claim that the other session's VietTelex IS elevated: when the switch is
// turned on from the second session, Windows starts the task in the first one, where the
// started instance finds the normal one already running and leaves — nothing is elevated
// anywhere (seen live). What is always true: the account is signed in twice, the elevated
// start works in one session only, signing the other session out fixes it.
enum class RaiseGap { None, Unknown, OtherSession };
// `on` = the switch, `elevated` = this process, `otherSession` = runsInOtherSession().
RaiseGap raiseGap(bool on, bool elevated, bool otherSession);
// A process as WTSEnumerateProcesses lists it.
struct SessionProc {
    std::wstring exe;           // image name, no path
    unsigned long session = 0;  // sign-in session id
    bool sameUser = false;      // its user SID is this process's
};
// Image names compare without case.
bool procNamed(const std::wstring& a, const std::wstring& b);
// Whose process it is. A normal process cannot read the owner of an ELEVATED one (no SID
// in the list): then the account signed in to that process's session decides.
bool procOfSameUser(bool sidKnown, bool sidEqual, bool sessionAccountIsMine);
// Another instance of `exe` (case-insensitive) of the SAME user in a session other than `mine`.
bool runsInOtherSession(const std::vector<SessionProc>& procs, const std::wstring& exe, unsigned long mine);
// The confirmation after the switch is turned OFF: an elevated instance keeps its rights
// until it quits (NextStart); a normal one has nothing to give up (Plain), but the other
// session's instance keeps its own (PlainOtherSession).
enum class RaiseOffNote { NextStart, Plain, PlainOtherSession };
RaiseOffNote raiseOffNote(bool elevated, bool otherSession);
// The instance the task started from the Settings switch re-opens Settings on that section
// (the window it was turned on in closed with the instance that left).
bool raiseReopensSettings(bool raisedArg, bool markedBySettings);

// ---- notification balloons (Shell_NotifyIcon NIF_INFO) --------------------------------
// The API copies at most 63 title / 255 text characters (NOTIFYICONDATAW szInfoTitle[64],
// szInfo[256]). Windows 10/11 show the balloon as a toast banner: a title and at most FOUR
// text lines — measured on Windows 11 26200 at 100 %: the 2.0.1 notice was cut after 163
// characters, mid-way through the name of the switch. A line holds some 36 characters and a
// longer title takes a second one (seen: "Chưa gõ được vào ứng dụng quyền quản | trị"). The
// budgets below keep the title on one line and the text, the name of the app included,
// within the four; a unit test holds every notice string to them.
constexpr size_t kBalloonTitleApiMax = 63, kBalloonTextApiMax = 255;
constexpr size_t kBalloonTitleBudget = 34, kBalloonTextBudget = 120;
constexpr size_t kBalloonExeChars = 24;
// `text` + " (app.exe)"; a longer name is cut to kBalloonExeChars ending in "…". Empty exe: text.
std::wstring balloonText(const std::wstring& text, const std::wstring& exe);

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
