// raise_win.h — Win32 side of core/raise.h (#225): this process's token, the uiAccess
// variant, the "highest privileges" scheduled task. Nothing here runs unless one of the two
// switches is on or Settings asks.
#pragma once
#include <windows.h>

#include <string>

#include "raise.h"

namespace vtx::app {

bool processElevated();
bool processHasUiAccess();
inline bool processRaised() { return processElevated() || processHasUiAccess(); }
RaiseState raiseStateNow(const Settings& s, bool raisedArg, bool appRunning, bool oneShot);

UiAccessBlock uiAccessBlockNow();  // file + location + signature of VietTelexUia.exe
AdminBlock adminBlockNow();

// Starts VietTelexUia.exe (ShellExecuteEx: a uiAccess program cannot be started with
// CreateProcess by a process without the right). `err` = GetLastError on failure.
bool startUiAccessVariant(const std::wstring& args, DWORD& err);

// The current user's task. Run / exists work unelevated; install needs an elevated process;
// remove may (the task was registered by an elevated one).
bool adminTaskRun(DWORD& err);
bool adminTaskExists();
bool adminTaskInstall();         // create or renew (elevated callers only)
bool adminTaskRemove();          // this user's
void adminTaskRemoveAllUsers();  // uninstall, elevated / SYSTEM
// This exe again with the "runas" verb (one UAC consent), waited for. False = declined or failed.
bool runSelfElevated(HWND owner, const wchar_t* params);

// "The raised instance is up, in THIS session": a per-session event the starting instance
// creates and waits on, and the instance started with --raised sets first thing. A task can
// report success and start nothing here (program moved; the same user signed in twice — a
// remote session next to the console — and the task ran in the other session).
HANDLE raisedSignalCreate();
bool raisedSignalWait(HANDLE signal, DWORD ms);  // closes the handle
void raisedSignalSet();
constexpr DWORD kRaisedSignalWaitMs = 6000;

std::wstring systemErrorText(DWORD err);
// "open" for a URL / settings URI / folder. From a raised process the target is handed to
// the shell (explorer.exe) so the browser does not inherit this process's level.
void shellOpenForUser(HWND owner, const wchar_t* target);

}  // namespace vtx::app
