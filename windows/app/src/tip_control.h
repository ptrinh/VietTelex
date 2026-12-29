// tip_control.h — per-user setup the per-machine MSI cannot do: add the VietTelex
// keyboard to the current user's language list, autostart, and clean removal.
#pragma once
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

#include "input_switch.h"
#include "language_cleanup.h"
#include "startup.h"

namespace vtx::app {

// InstallLayoutOrTip("042A:{CLSID}{PROFILE}"). The first time it also records whether the
// Vietnamese language the keyboard sits under came with it (core/language_cleanup.h;
// HKCU\Software\VietTelex viLanguageAddedByUs: the tag, or "-" = the user's own language).
bool addKeyboardForUser();
bool removeKeyboardForUser();  // same with ILOT_UNINSTALL (the keyboard only)
// Uninstall (--cleanup-user): the keyboard leaves the user's list, the language too when
// VietTelex added it and nothing else is under it, per-user references to VietTelex go
// (CTF, "Override for default input method"). Returns language_cleanup.h CleanupBits.
// Call BEFORE eraseUserData (it reads the record) and while the text service is registered.
unsigned removeKeyboardAtUninstall();
// The session follows the list (core/language_cleanup.h planSessionRepair): Windows' own
// Vietnamese layout (HKL 042A042A), loaded into the session by a consent prompt that came up
// while VietTelex was the keyboard in use — every install, upgrade and uninstall starts with
// one — although no keyboard of the user's list stands behind it, is unloaded; before that
// the windows on it are asked onto the first usable layout of `preferred` (the session too
// when the window in front is on it). `leaving`: the uninstall, before VietTelex's keyboard
// is taken out — the windows go to a layout that is not Vietnamese. Nothing happens when
// the list may stand behind the layout.
//   Other Vietnamese keyboards in the list (Windows' own Vietnamese Telex next to VietTelex):
// Windows' layout is stray when none of them stands on it (vietnameseTextServices), and the
// windows on it are sent back to VietTelex only when `vietTelexInFrontBefore` — VietTelex was
// the keyboard in front before the desktop switched; else the layout is only unloaded
// (language_cleanup.h strayWindowsAreSent).
struct SessionRepairDone {
    int found = 0;     // stray layouts
    int unloaded = 0;  // UnloadKeyboardLayout said yes
    int asked = 0;     // window threads asked onto the other layout
    int left = 0;      // stray layouts still loaded afterwards
    bool sessionSwitched = false;
    bool windowsSent = true;  // false: only unloaded, Windows picked where the windows went
    bool otherVietnamese = false;  // another Vietnamese keyboard is in the list
    // Other Vietnamese keyboard listed, windows sent back to VietTelex: was the text service
    // active in the window in front afterwards (1), not (0: profile activated once more), or
    // not looked at (-1).
    int vietTelexActiveAfter = -1;
};
SessionRepairDone repairSessionLayouts(const std::vector<uintptr_t>& preferred, bool leaving = false,
                                       bool vietTelexInFrontBefore = false);
// Every Vietnamese text service registered on this machine, as Windows reports it (enabled
// for the user or not; substitute layout or none).
std::vector<TextServiceLayout> vietnameseTextServices();
// HKCU\Control Panel\International\User Profile as a list (tags in order, input specs).
std::vector<UserLanguage> readUserLanguages();
// Make VietTelex Windows' default input method for this user (SetDefaultLayoutOrTip, then
// the "Override for default input method" registry value if it does not already name
// VietTelex): new app windows then start in VietTelex (input_switch.h,
// 2026-10 Ctrl+Shift report; 1.3.14 field report). True = the override names VietTelex
// (or, where it cannot be read, SetDefaultLayoutOrTip succeeded). Starts no other process.
bool setDefaultKeyboardForUser();
// HKCU\Control Panel\International\User Profile\InputMethodOverride vs VietTelex.
OverrideState inputMethodOverride();
// LOWORD of SPI_GETDEFAULTINPUTLANG (the default input language), 0 = unreadable.
unsigned defaultInputLangId();
// Remove another layout/TIP from this user's list ("042A:{CLSID}{PROFILE}" / "042A:0000042A").
bool removeLayoutOrTipForUser(const std::wstring& spec);
// This process runs as LocalSystem (an MSI custom action of a Store / Intune / msiexec /qn
// install): its HKCU belongs to no person.
bool runningAsSystem();
void setAutostart(bool on);    // HKCU\...\Run "VietTelex" = "<exe>" --background
// The user's own switch (core/startup.h): what Windows will really do at the next sign-in, and
// the user's click — on also clears "turned off" in Windows' own startup list. False = the
// registry did not take it.
StartupState startupNow();
bool setStartupByUser(bool on);
std::wstring autostartValue();  // the Run value ("" = none)
std::wstring selfExePath();

// ---- app feel (core/app_feel.h; not yet run on real Windows, see tip_control.cpp) -------
// VietTelex enabled in this user's list; `registered` = the TIP's profile exists at all.
bool vietTelexInUserList(bool& registered);
// Language ids of the enabled text services (TIPs) other than VietTelex in the languages
// of the user's list, one entry per profile (debug-log header: counts, no names).
std::vector<unsigned> otherEnabledTextServiceLangs();
// ITfInputProcessorProfileMgr::ActivateProfile(sessionSelectFlags, input_switch.h): VietTelex /
// a layout becomes the session's input method — or, while another input LANGUAGE is current,
// is only marked to become it when its language is switched to (true either way: follow with
// requestInputLanguage where a window is known).
bool selectVietTelexForSession();
bool activateLayoutForSession(uintptr_t hkl);
uintptr_t defaultInputHkl();               // SPI_GETDEFAULTINPUTLANG (0 = unknown)
std::vector<uintptr_t> keyboardLayouts();  // GetKeyboardLayoutList
// WM_INPUTLANGCHANGEREQUEST to the window's focused control (what the taskbar language
// button does); per thread, so it also works with "different input method per app window".
bool requestInputLanguage(HWND window, uintptr_t hkl);

}  // namespace vtx::app
