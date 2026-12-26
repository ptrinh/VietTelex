// raise_win.h — Win32 side of core/raise.h (#225): this process's token, the "highest
// privileges" scheduled task. Nothing here runs unless the switch is on or Settings asks.
#pragma once
#include <windows.h>

#include <string>

#include "raise.h"

namespace vtx::app {

bool processElevated();
RaiseState raiseStateNow(bool on, bool raisedArg, bool appRunning, bool oneShot);

AdminBlock adminBlockNow();

// The current user's task. Run / exists work unelevated; install needs an elevated process;
// remove may (the task was registered by an elevated one).
bool adminTaskRun(DWORD& err);
bool adminTaskExists();
bool adminTaskInstall();         // create or renew (elevated callers only)
bool adminTaskRemove();          // this user's
void adminTaskRemoveAllUsers();  // uninstall, elevated / SYSTEM
// This exe again with the "runas" verb (one UAC consent), waited for. False = declined or failed.
bool runSelfElevated(HWND owner, const wchar_t* params);

// "The elevated instance is up, in THIS session": a per-session event the starting instance
// creates and waits on, and the instance started with --raised sets first thing. A task can
// report success and start nothing here (program moved; the same user signed in twice — a
// remote session next to the console — and the task ran in the other session).
HANDLE raisedSignalCreate();
bool raisedSignalWait(HANDLE signal, DWORD ms);  // closes the handle
void raisedSignalSet();
constexpr DWORD kRaisedSignalWaitMs = 6000;

// The same user's VietTelex runs in another sign-in session (core/raise.h raiseGap). One
// process list read (WTSEnumerateProcesses); called only where the switch is on and this
// process is not elevated, or when Settings turns the switch off — never at a normal start.
bool appInOtherSession();
// "Started from the Settings switch": a per-session marker the instance that runs the task
// from Settings holds until it exits; the instance started with --raised looks for it first
// thing and re-opens Settings on the section (raiseReopensSettings).
void raisedFromSettingsMark();
bool raisedFromSettingsMarked();

std::wstring systemErrorText(DWORD err);
// "open" for a URL / settings URI / folder. From an elevated process the target is handed to
// the shell (explorer.exe) so the browser does not inherit this process's level.
void shellOpenForUser(HWND owner, const wchar_t* target);

}  // namespace vtx::app
