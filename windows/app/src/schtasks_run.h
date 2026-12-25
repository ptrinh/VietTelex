// schtasks_run.h — schtasks.exe without a window (#225, core/raise.h). Its own small file:
// VietTelex.exe and the MSI helper (uninstall: every user's task goes) both use it.
#pragma once
#include <string>

namespace vtx::app {

// Runs %SystemRoot%\System32\schtasks.exe <args>. Returns its exit code (-1 = could not
// start); `out` (optional) receives its output, bytes widened (task names are ASCII).
int runSchtasks(const std::wstring& args, std::wstring* out = nullptr);
std::wstring quotedTask(const std::wstring& name);  // /tn "name"
// Uninstall (elevated / SYSTEM): the "elevated start" task of every user of this PC.
void adminTaskRemoveAllUsers();

}  // namespace vtx::app
