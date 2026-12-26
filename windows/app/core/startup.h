// startup.h — "Khởi động cùng Windows" (Cài đặt → Chung → Khởi động): what the switch shows
// and what it writes. Pure and unit-tested; the registry side is app/src/tip_control.cpp.
//
// Two places decide whether Windows starts VietTelex at sign-in:
//   HKCU\…\CurrentVersion\Run "VietTelex"                    the command (this copy's path)
//   HKCU\…\Explorer\StartupApproved\Run "VietTelex" (binary) what the user chose in Windows'
//       own list (Settings → Apps → Startup, Task Manager → Startup apps): an odd first byte
//       = turned off there; no value = never touched there = on.
// The switch shows the RESULT of both, read each time the page is built and when the window
// comes back to the front — it never keeps a copy of its own, so it cannot disagree with
// Windows. Only the user's click writes: on = the command + the "turned off" mark removed;
// off = the command removed (the entry leaves Windows' list). Installing a new version over an
// old one never turns it back on (onboarding.h planUserSetup), and never removes the mark.
//
// "Chạy với quyền Administrator" (raise.h) and this switch are independent in what they do:
// the elevated start is asked by EVERY plain start of VietTelex.exe — at sign-in or from the
// Start menu — so it still applies with autostart off. Hence:
//   * turning autostart off leaves the administrator switch and its scheduled task as they are
//     (the task has no logon trigger: it starts nothing by itself);
//   * the administrator row is hidden only while there is nothing to tell: autostart off AND
//     administrator off (showsAdminSwitch). On, it stays visible whatever autostart says.
#pragma once
#include <string>
#include <vector>

namespace vtx::app {

enum class StartupState {
    Off,             // no command, or it starts another copy of VietTelex
    On,              // Windows starts this copy at sign-in
    OffInWindows,    // the command is there, but the user turned it off in Windows' own list
};

// StartupApproved\Run value: empty = no value.
inline bool startupApproved(const std::vector<unsigned char>& mark) { return mark.empty() || (mark[0] & 1) == 0; }

// `pointsHere` = the Run value starts this copy (portable.h autostartPointsHere).
inline StartupState startupState(bool pointsHere, const std::vector<unsigned char>& mark) {
    if (!pointsHere) return StartupState::Off;
    return startupApproved(mark) ? StartupState::On : StartupState::OffInWindows;
}
inline bool startsWithWindows(StartupState s) { return s == StartupState::On; }

}  // namespace vtx::app
