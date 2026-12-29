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
//   - No record (keyboard added by 2.0.7 or older) = the user's language: it stays. So does a
//     language that was already in the list when the record was made (an upgrade from 2.0.7,
//     a reinstall over what an older uninstall left): who added it is not known.
//   - The session and the sign-in order follow the list: Windows' own Vietnamese layout,
//     loaded into the session by the uninstall's consent prompt, is unloaded
//     (planSessionRepair), and the order of Keyboard Layout\Preload the user had before
//     VietTelex is put back (preloadOrderRestored).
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
//   - the tag was not in the list before   -> ours
//   - it was, whatever is under it         -> the user's ("")
// "" also when our keyboard is not under a Vietnamese language afterwards (the add failed).
//   A language that was there with nothing but our own keyboard under it used to count as
// ours ("what an older uninstall left"). On a real machine that claimed too much: every
// install — an upgrade too — runs the add, so the first run of 2.0.8 over 2.0.7 recorded `vi`
// as ours although nobody knows who added it; a user who had Vietnamese before, took
// Windows' keyboard out with the welcome's "Gỡ" and upgraded would have lost the language
// at uninstall. Unknown = the user's.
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
    kCleanupWindowsKeyboardKept = 16,  // the language stays, with a keyboard other than ours
                                       // (the user's own, or Windows' put in our place)
    kCleanupStillListed = 32,        // our keyboard is STILL in the list (nothing worked)
    kCleanupOverrideCleared = 64,    // "Override for default input method" named VietTelex
    kCleanupPreloadRestored = 128,   // the sign-in order of the layouts was put back
    kCleanupSessionRepaired = 256    // Vietnamese layout(s) outside the list were unloaded
};
// Bit 16: the Vietnamese language our keyboard was under (`tag`) is still in the list and has
// a keyboard that is not ours. Up to the first VM round it was set only when Windows'
// keyboard was put in our place; a language that kept the user's own keyboard said nothing.
bool languageKeepsAnotherKeyboard(const std::vector<UserLanguage>& end, const std::string& tag,
                                  const std::string& ourSpec);

// ---- the sign-in order: HKCU\Keyboard Layout\Preload --------------------------------------
// Making VietTelex the default (SetDefaultLayoutOrTip) moves the Vietnamese entry to the
// front of Preload. VM report, user with `vi` + Windows' Vietnamese Telex before the
// install: Preload was 1=00000409 2=0000042a, after install + uninstall 1=0000042a
// 2=00000409 — the user's default language had changed for good.
//   `current` = the values now, in numbering order; `recorded` = the order before VietTelex
// first added its keyboard (preloadRecord). The recorded entries that are still there take
// the places those entries hold now, in the recorded order; an entry that came later keeps
// its place. Nothing is added or dropped. Returns `current` when nothing moves.
std::vector<std::string> preloadOrderRestored(const std::vector<std::string>& current,
                                              const std::vector<std::string>& recorded);
// No recorded order (the keyboard was added by 2.0.7 or older, which kept no record): with
// VietTelex's default gone the order follows the language list again, as Windows keeps it
// when nothing overrides it — the Vietnamese entries go behind the others, in their order.
// The caller leaves the list alone when Vietnamese is the user's first language. Without
// this an upgrader's language (kept, with Windows' keyboard: nobody knows who added it)
// stayed FIRST: the next sign-in would start on Windows' Vietnamese keyboard.
std::vector<std::string> preloadVietnameseBehind(const std::vector<std::string>& current);
// The record: the values joined with ',' ("00000409,0000042a"); "" for an empty list.
std::string preloadRecord(const std::vector<std::string>& values);
std::vector<std::string> parsePreloadRecord(const std::string& record);
// (name, value) pairs as read from the registry -> the numbered ones ("1", "2", …) in order.
std::vector<std::pair<std::string, std::string>> preloadInOrder(
    const std::vector<std::pair<std::string, std::string>>& preload);

// ---- the session follows the list ----------------------------------------------------------
// Windows' own Vietnamese layout (HKL 042A042A) shows up in the SESSION although the list
// never names it: Win+Space offers "VIE Vietnamese" next to VietTelex, and windows end up
// typing with it (digits become letters with marks).
//   Where it comes from — measured on the test machine (Windows 11 25H2, 2.0.6 and 2.0.7,
// so not new): a consent prompt (UAC) shown while the session's keyboard is VietTelex. The
// prompt runs on the secure desktop as another account; Vietnamese is the session's input
// language, that account has no VietTelex under it, so Windows loads the language's default
// layout — for the whole session, until sign-out. GetKeyboardLayoutList before the prompt:
// 04090409 0409042a; after it: + 042a042a. Removing the keyboard through Windows' call does
// NOT load it (measured with a window on VietTelex in front). The prompt loads it also when
// the English keyboard is in front at that moment (measured on 2.0.80), and Windows does the
// same to its own Vietnamese Telex keyboard on a machine without VietTelex.
//   Every install, upgrade and uninstall starts with such a prompt, which is how the reports
// came in: after the uninstall the list was right but "VIE" stayed and was the active
// layout (the windows on VietTelex fell onto the one Vietnamese layout left); after an
// upgrade from 2.0.7 the window that was open typed with it.
//   UnloadKeyboardLayout from any process of the session removes it.
//
//   Stray = a loaded layout of the Vietnamese language that no keyboard of the list stands
// behind. Judged only when the list leaves no doubt:
//   - no Vietnamese language in the list            -> every Vietnamese layout is stray
//   - Vietnamese holds only VietTelex's keyboard    -> every Vietnamese layout but
//                                                      VietTelex's own (`ourLayoutWord`,
//                                                      HIWORD of its HKL) is stray
//   - Vietnamese holds other keyboards too          -> only Windows' own layout (042A042A) is
//                                                      judged (judgeWindowsLayout): stray
//                                                      when nothing says a listed keyboard
//                                                      stands on it AND something says they
//                                                      all do without it
//   - a Vietnamese language with no keyboard        -> nothing is stray
//   The third case (2.0.8, field tests): a machine that lists Windows' own Vietnamese Telex
// keyboard — a text service — next to VietTelex. The prompt loads 042A042A there too, the
// window in front is left on it ("tieengs 12" -> "tieengs ăâ") and Windows does the same
// without VietTelex installed; the list names no "042A:0000042A". Before, any other
// Vietnamese keyboard in the list meant "hands off".
//   Only the keyboards of the user's LIST are judged (what the user enabled). What each
// stands on is not always said by the keyboard itself: on the test machine that text service
// was listed alone with the session's layouts 04090409 0409042a — it does not stand on
// 042A042A — yet the first rule built on the substitute layout Windows reports for a text
// service (EnumProfiles; none reported = "the language's own layout") left the layout alone.
// So "none reported" now says nothing, and two other witnesses are heard:
//   - what a sign-in of this user loads: HKCU\Keyboard Layout\Preload read through
//     \Substitutes (Windows keeps both in step with the list) — vietnameseSignInLayouts;
//   - what the session itself showed: a keyboard that was in the list while Vietnamese
//     layouts were loaded and 042A042A was not (noteSeenWithoutWindowsLayout).
constexpr unsigned kVietnameseLangId = 0x042A;
constexpr uintptr_t kWindowsVietnameseHkl = 0x042A042A;  // the layout of "042A:0000042A"
// A Vietnamese text service of this machine as Windows reports it
// (ITfInputProcessorProfileMgr::EnumProfiles — every one registered, listed by the user or not).
struct TextServiceLayout {
    std::string spec;          // "042A:{CLSID}{PROFILE}", as the list names it
    uintptr_t substitute = 0;  // hklSubstitute, e.g. 04090409; 0 = none reported
    bool enabled = false;      // TF_IPP_FLAG_ENABLED (debug log only)
    bool keyboard = true;      // a keyboard text service, not handwriting / speech (debug log only)
};
// The layout (HKL, 32 bits) a keyboard of a Vietnamese language says it stands on. False =
// it does not say.
//   "042A:0000042A"      -> 042A042A      "042A:00000409" -> 0409042A
//   "042A:{…}{…}"        -> the service's substitute layout under Vietnamese (04090409 ->
//                           0409042A); no substitute reported, or not in `services` = not said
//   anything else (a layout variant, "042A:0001042A": its handle is made up at load time)
//                        -> not said
bool layoutOfListedKeyboard(const std::string& spec, const std::vector<TextServiceLayout>& services,
                            uintptr_t& hkl);
// A keyboard other than ours under a Vietnamese language of the list.
bool otherVietnameseKeyboardListed(const std::vector<UserLanguage>& list, const std::string& ourSpec);

// What a sign-in of this user loads for Vietnamese: the Preload values ("1" = "00000409",
// "2" = "0000042a") whose language is Vietnamese, each read through Substitutes
// ("0000042a" = "00000409": the Vietnamese entry uses the US layout — handle 0409042A).
//   WithWindowsLayout    an entry resolves to Windows' own layout (0000042a, not substituted)
//   WithoutWindowsLayout there are Vietnamese entries and none does
//   Unknown              no Vietnamese entry, or a value that is not understood (a made-up id
//                        such as d001042a without its substitute)
enum class SignInLayouts : uint8_t { Unknown, WithoutWindowsLayout, WithWindowsLayout };
SignInLayouts vietnameseSignInLayouts(const std::vector<std::pair<std::string, std::string>>& preload,
                                      const std::vector<std::pair<std::string, std::string>>& substitutes);

// Everything known about what the listed keyboards stand on.
struct LayoutEvidence {
    std::vector<TextServiceLayout> services;
    SignInLayouts signIn = SignInLayouts::Unknown;
    std::vector<std::string> seenWithout;  // specs noted by noteSeenWithoutWindowsLayout
    LayoutEvidence() = default;
    LayoutEvidence(std::vector<TextServiceLayout> s) : services(std::move(s)) {}  // NOLINT: the 2.0.8 call shape
};
// The session shows Vietnamese layouts and not Windows' own: every other Vietnamese keyboard
// of the list is noted in `seen` (once each) — it does without that layout. Nothing is noted
// when no Vietnamese layout is loaded at all (then the list says nothing about the session).
void noteSeenWithoutWindowsLayout(std::vector<std::string>& seen, const std::vector<uintptr_t>& loaded,
                                  const std::vector<UserLanguage>& list, const std::string& ourSpec);

// Windows' own layout next to other Vietnamese keyboards of the list. In this order:
//   NotJudged          no other Vietnamese keyboard in the list (the other cases of the rule)
//   LanguageEmpty      a Vietnamese language with no keyboard: Windows stands its own behind it
//   ListNamesIt        "042A:0000042A" is in the list
//   ServiceStandsOnIt  a listed text service reports it as its substitute layout
//   SignInLoadsIt      Preload (through Substitutes) has it
//   StraySignIn        Preload has Vietnamese entries and none is it
//   StraySeen          every other listed keyboard was seen in a session without it
//   StrayServices      every other listed keyboard says what it stands on, none says it
//   NoEvidence         none of the above: left alone
enum class WindowsLayoutVerdict : uint8_t {
    NotJudged, LanguageEmpty, ListNamesIt, ServiceStandsOnIt, SignInLoadsIt,
    StraySignIn, StraySeen, StrayServices, NoEvidence
};
WindowsLayoutVerdict judgeWindowsLayout(const std::vector<UserLanguage>& list, const std::string& ourSpec,
                                        const LayoutEvidence& evidence);
constexpr bool verdictIsStray(WindowsLayoutVerdict v) {
    return v == WindowsLayoutVerdict::StraySignIn || v == WindowsLayoutVerdict::StraySeen ||
           v == WindowsLayoutVerdict::StrayServices;
}
const char* verdictForLog(WindowsLayoutVerdict v);
// One debug-log line per Vietnamese keyboard of the list other than ours (GUIDs and layout
// ids only): text service or layout, enabled, substitute, seen without, what it says.
std::vector<std::string> describeListedKeyboards(const std::vector<UserLanguage>& list, const std::string& ourSpec,
                                                 const LayoutEvidence& evidence);

std::vector<uintptr_t> strayVietnameseLayouts(const std::vector<uintptr_t>& loaded,
                                              const std::vector<UserLanguage>& list, const std::string& ourSpec,
                                              unsigned ourLayoutWord, const LayoutEvidence& evidence = {});
// What to do about them: `unload` the stray layouts; before that the session and every
// window whose thread is on one go to `activate` — the first of `preferred` that is loaded
// and not stray, else the first loaded layout that is not stray. `leaving` (the uninstall,
// before VietTelex's keyboard is taken out): never a Vietnamese layout — VietTelex's own is
// about to go too. Nothing is unloaded when no other layout is left to go to
// (activate == 0 -> unload empty).
struct SessionRepair {
    std::vector<uintptr_t> unload;
    uintptr_t activate = 0;
};
SessionRepair planSessionRepair(const std::vector<uintptr_t>& loaded, const std::vector<UserLanguage>& list,
                                const std::string& ourSpec, unsigned ourLayoutWord,
                                const std::vector<uintptr_t>& preferred, bool leaving = false,
                                const LayoutEvidence& evidence = {});
// Are the windows found on a stray layout sent to the plan's layout — or is the layout only
// unloaded, and Windows picks what they fall onto?
//   the uninstall (`leaving`)                    -> sent (to the keyboard used before VietTelex)
//   VietTelex the only Vietnamese keyboard       -> sent (to VietTelex: the one Vietnamese
//                                                   keyboard they can have been on)
//   other Vietnamese keyboards in the list too   -> sent only when VietTelex was the keyboard
//                                                   in front before the desktop switched
//                                                   (FrontBeforeSwitch); else Windows picks —
//                                                   the user may have been on the other one
bool strayWindowsAreSent(bool leaving, bool otherVietnameseListed, bool vietTelexInFrontBefore);
// What was in front when the desktop switched away (to a consent prompt, the lock screen).
// Sampled at every desktop-switch event. A sample taken while the window in front is already
// on Windows' own Vietnamese layout is the way back: it never replaces the one before it.
// Used up by the repair that acted on it.
class FrontBeforeSwitch {
public:
    void sample(bool onWindowsVietnameseLayout, bool vietTelex) {
        if (onWindowsVietnameseLayout) return;
        known_ = true;
        vietTelex_ = vietTelex;
    }
    bool vietTelexWasInFront() const { return known_ && vietTelex_; }
    void used() { known_ = false; }

private:
    bool known_ = false;
    bool vietTelex_ = false;
};
// A window's thread is asked onto `activate` when its layout is one being unloaded, or a
// Vietnamese layout that is no longer loaded at all (VietTelex's own after the uninstall).
bool threadNeedsAnotherLayout(uintptr_t threadHkl, const SessionRepair& plan, const std::vector<uintptr_t>& loaded);
// HKLs compare on their 32 bits (a 64-bit process sees them sign-extended).
bool sameLayout(uintptr_t a, uintptr_t b);

// ---- the welcome's "Gỡ" for a Vietnamese keyboard that is only loaded --------------------
// After such an uninstall Windows' Vietnamese layout stayed loaded in the session without
// being in the user's list: InstallLayoutOrTip has nothing to remove and the row failed
// ("Không gỡ được tự động"). Layouts (HKL) to unload: every Vietnamese keyboard LAYOUT
// still found after the removal — never a text service, never another language.
std::vector<uintptr_t> vietnameseLayoutsToUnload(const std::vector<uintptr_t>& stillFoundLayoutHkls);

}  // namespace vtx
