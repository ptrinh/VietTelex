// language_cleanup.h — what uninstall leaves in the user's language list (2.0.8). Pure,
// unit-tested (tests/language_cleanup_tests.cpp); the registry and input.dll calls are
// app/src/language_cleanup_win.cpp.
//
// Field report, installed 2.0.7 (machine with an English keyboard only): after install +
// uninstall the user's list still had the language `vi` with VietTelex's own keyboard in
// it ("042A:{CLSID}{PROFILE}" — a text service that no longer exists), the switcher showed
// "VIE Vietnamese" with Windows' own keyboard, and HKCU\Software\Microsoft\CTF\SortOrder
// still named VietTelex. The next install then offered to remove "Windows' built-in
// Vietnamese keyboard" and could not.
//
// The rule: uninstall leaves the language list as it was before VietTelex added its
// keyboard.
//   - VietTelex's keyboard always leaves the list.
//   - The language `vi` leaves with it ONLY when VietTelex itself added it (the record made
//     when the keyboard was added: languageAddedByUs) and nothing else is under it. A
//     Vietnamese language the user had before, or added themselves, or made the first
//     (display) language, always stays — with Windows' own Vietnamese keyboard when
//     VietTelex was its only one.
//   - No record (keyboard added by 2.0.7 or older) = the user's language: it stays.
//
// The user's language list is HKCU\Control Panel\International\User Profile: `Languages`
// (the tags, in order) and one key per tag whose value NAMES are the input methods
// ("042A:{CLSID}{PROFILE}" for a text service, "042A:0000042A" for a keyboard layout).
#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace vtx {

struct UserLanguage {
    std::string tag;                  // "en-US", "vi", "vi-VN"
    std::vector<std::string> inputs;  // "042A:{…}{…}", "042A:0000042A"
};

// Windows' own Vietnamese keyboard, as an input-method spec.
constexpr const char* kWindowsVietnameseSpec = "042A:0000042A";

// "vi", "vi-VN", "VI-vn": the primary subtag is Vietnamese.
bool isVietnameseTag(const std::string& tag);
// Specs compare without case ("042a:{a934…}" == "042A:{A934…}").
bool sameSpec(const std::string& a, const std::string& b);

// ---- the record, made when the keyboard is added -----------------------------------------
// `before` / `after` = the list around InstallLayoutOrTip(our spec). The tag of the
// Vietnamese language VietTelex added, "" = the language is the user's own:
//   - the tag was not in the list before                          -> ours
//   - it was, with nothing under it or only our own keyboard
//     (what an uninstall of 2.0.7 or older left behind)           -> ours
//   - it was, with any other keyboard under it                    -> the user's ("")
// "" also when our keyboard is not under a Vietnamese language afterwards (the add failed).
std::string languageAddedByUs(const std::vector<UserLanguage>& before, const std::vector<UserLanguage>& after,
                              const std::string& ourSpec);

// ---- uninstall ------------------------------------------------------------------------------
enum class LangCleanup {
    Nothing,                 // our keyboard is not in the list
    RemoveKeyboard,          // other keyboards under the language: only ours goes
    RestoreWindowsKeyboard,  // the user's language, ours was its only keyboard: Windows' own
                             // Vietnamese keyboard takes its place
    RemoveLanguage           // we added the language and nothing else is under it
};
struct LangCleanupPlan {
    LangCleanup action = LangCleanup::Nothing;
    std::string tag;  // the language our keyboard is under
};
// `now` = the list at uninstall, `recordedTag` = languageAddedByUs as stored ("" = none).
// The first language of the list is the display language: never removed. Nor is a language
// removed while the list holds another Vietnamese one (they share the language id).
LangCleanupPlan planLanguageCleanup(const std::vector<UserLanguage>& now, const std::string& ourSpec,
                                    const std::string& recordedTag);

// After InstallLayoutOrTip(ILOT_UNINSTALL) was asked to carry the plan out: what is still
// wrong in the list and is put right in the registry. Windows may leave our keyboard
// listed (2.0.7: the registration was already gone when it was asked), and it keeps a
// language whose last keyboard was removed — with nothing, or with its own keyboard.
struct LangLeftover {
    bool dropOurInput = false;          // delete our value under `tag`
    bool writeWindowsKeyboard = false;  // ...and put Windows' Vietnamese keyboard there
    bool dropLanguage = false;          // delete the key `tag` and the tag from Languages
    std::string tag;
};
// RemoveLanguage drops the language only if what is under it now is nothing, our keyboard
// or Windows' own Vietnamese keyboard (which Windows puts there itself) — a keyboard
// that appeared meanwhile keeps the language. Never the only language of the list.
LangLeftover languageLeftover(const std::vector<UserLanguage>& afterApi, const LangCleanupPlan& plan,
                              const std::string& ourSpec);

// `Languages` without `tag` (order kept).
std::vector<std::string> languagesWithout(const std::vector<std::string>& tags, const std::string& tag);

// HKCU\Keyboard Layout\Preload ("1" = "00000409", "2" = "0000042a", …: the layouts loaded
// at sign-in) without the Vietnamese ones, renumbered from 1; and the Substitutes names that
// go with them. Used only when the language is dropped. `changed` = something was removed.
struct PreloadRewrite {
    bool changed = false;
    std::vector<std::string> preload;            // the new values, "1".."n" in order
    std::vector<std::string> dropSubstitutes;    // value names to delete
};
// `preload` = (name, value) pairs as read; a name that is not a number keeps its relative
// place at the end. Never empties the list (Windows needs one layout).
PreloadRewrite preloadWithoutVietnamese(const std::vector<std::pair<std::string, std::string>>& preload,
                                        const std::vector<std::string>& substituteNames);
// "0000042a", "d001042A": a KLID whose language is Vietnamese.
bool isVietnameseKlid(const std::string& klid);

// HKCU\Software\Microsoft\CTF\SortOrder\AssemblyItem\0x0000042a\{category}: numbered keys
// ("00000000", …), each naming a text service (CLSID). The keys to delete so that none names
// VietTelex: ours from the END of the numbering only (a hole in the numbering is never
// made; a stale entry in the middle is left — Windows skips a text service that is gone).
std::vector<std::string> sortOrderKeysToDelete(const std::vector<std::pair<std::string, std::string>>& numbered,
                                               const std::string& ourClsid);

// The exit code of `VietTelex.exe --cleanup-user` (shown in an `msiexec /l*v` log; the MSI
// ignores it): what was done, as bits. The debug log is erased by the cleanup itself.
enum CleanupBits : unsigned {
    kCleanupKeyboardWasListed = 1,   // our keyboard was in the user's list
    kCleanupApiRemoved = 2,          // InstallLayoutOrTip took it out
    kCleanupRegistryFixed = 4,       // the list had to be put right in the registry
    kCleanupLanguageRemoved = 8,     // the language VietTelex added is gone
    kCleanupWindowsKeyboardKept = 16,  // the user's language stays with Windows' keyboard
    kCleanupStillListed = 32,        // our keyboard is STILL in the list (nothing worked)
    kCleanupOverrideCleared = 64     // "Override for default input method" named VietTelex
};

// ---- the welcome's "Gỡ" for a Vietnamese keyboard that is only loaded --------------------
// After such an uninstall Windows' Vietnamese layout stayed loaded in the session without
// being in the user's list: InstallLayoutOrTip has nothing to remove and the row failed
// ("Không gỡ được tự động"). Layouts (HKL) to unload: every Vietnamese keyboard LAYOUT
// still found after the removal — never a text service, never another language.
std::vector<uintptr_t> vietnameseLayoutsToUnload(const std::vector<uintptr_t>& stillFoundLayoutHkls);

}  // namespace vtx
