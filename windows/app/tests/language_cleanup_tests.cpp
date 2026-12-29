// Uninstall leaves the user's language list as it was before VietTelex added its keyboard
// (core/language_cleanup.h). Field report, installed 2.0.7: after install + uninstall on a
// machine with an English keyboard only, the list still had `vi` with VietTelex's own
// (now unregistered) keyboard, the switcher showed "VIE Vietnamese", and the next install
// offered to remove "Windows' built-in Vietnamese keyboard" and failed.
#include <string>
#include <utility>
#include <vector>

#include "language_cleanup.h"
#include "test.h"

using namespace vtx;

namespace {
const std::string kOurs = "042A:{A93425B6-980D-4BB2-83C4-2DA555A30D85}{A4D93021-292F-4C97-97A1-45F50D970649}";
const std::string kOursLower = "042a:{a93425b6-980d-4bb2-83c4-2da555a30d85}{a4d93021-292f-4c97-97a1-45f50d970649}";
const std::string kOtherTip = "042A:{11111111-2222-3333-4444-555555555555}{66666666-7777-8888-9999-AAAAAAAAAAAA}";
const UserLanguage kEnUs{"en-US", {"0409:00000409"}};

std::vector<UserLanguage> list(std::initializer_list<UserLanguage> l) { return l; }
}  // namespace

TEST(langclean_vietnamese_tags_and_specs) {
    CHECK(isVietnameseTag("vi"));
    CHECK(isVietnameseTag("vi-VN"));
    CHECK(isVietnameseTag("VI-vn"));
    CHECK(!isVietnameseTag("vie"));     // not a tag of ours to judge
    CHECK(!isVietnameseTag("en-US"));
    CHECK(!isVietnameseTag("v"));
    CHECK(!isVietnameseTag(""));
    CHECK(sameSpec(kOurs, kOursLower));
    CHECK(!sameSpec(kOurs, kOtherTip));
    CHECK(isVietnameseKlid("0000042a"));
    CHECK(isVietnameseKlid("D001042A"));
    CHECK(!isVietnameseKlid("00000409"));
    CHECK(!isVietnameseKlid("042a"));
    CHECK(!isVietnameseKlid("0000042g"));
}

// ---- the record made when the keyboard is added

TEST(langclean_record_language_that_came_with_viettelex) {
    // English only before: Windows adds `vi` for our keyboard -> it is ours.
    CHECK_EQ(languageAddedByUs(list({kEnUs}), list({kEnUs, {"vi", {kOurs}}}), kOurs), std::string("vi"));
    // ...under whatever tag Windows chose for it.
    CHECK_EQ(languageAddedByUs(list({kEnUs}), list({kEnUs, {"vi-VN", {kOursLower}}}), kOurs), std::string("vi-VN"));
}

// VM round on the first build of this fix: after an upgrade from 2.0.7 the record said `vi`
// was ours. Every install runs the add (an upgrade too), and a language that held nothing
// but our own keyboard counted as ours. Nobody knows who added a language that is already
// there: a user who had Vietnamese, took Windows' keyboard out with the welcome's "Gỡ" and
// upgraded would have lost the language at uninstall.
TEST(langclean_record_never_claims_a_language_that_was_already_there) {
    // Upgrade from 2.0.7: `vi` with our keyboard only, the add changes nothing.
    const std::vector<UserLanguage> upgraded = list({kEnUs, {"vi", {kOurs}}});
    CHECK_EQ(languageAddedByUs(upgraded, upgraded, kOurs), std::string());
    // What an uninstall of 2.0.7 left (our keyboard, no longer registered), then a reinstall.
    CHECK_EQ(languageAddedByUs(list({kEnUs, {"vi", {kOursLower}}}), list({kEnUs, {"vi", {kOurs}}}), kOurs),
             std::string());
    // An empty language.
    CHECK_EQ(languageAddedByUs(list({kEnUs, {"vi", {}}}), list({kEnUs, {"vi", {kOurs}}}), kOurs), std::string());
    // So the uninstall after such an upgrade keeps the language, with Windows' keyboard.
    const LangCleanupPlan plan = planLanguageCleanup(upgraded, kOurs, languageAddedByUs(upgraded, upgraded, kOurs));
    CHECK(plan.action == LangCleanup::RestoreWindowsKeyboard);
}

TEST(langclean_record_users_own_language_is_never_ours) {
    // The user already had Vietnamese with Windows' keyboard.
    CHECK_EQ(languageAddedByUs(list({kEnUs, {"vi", {kWindowsVietnameseSpec}}}),
                               list({kEnUs, {"vi", {kWindowsVietnameseSpec, kOurs}}}), kOurs),
             std::string());
    // ...or with another text service, under another spelling of the tag.
    CHECK_EQ(languageAddedByUs(list({{"vi-VN", {kOtherTip}}, kEnUs}), list({{"vi-VN", {kOtherTip, kOurs}}, kEnUs}), kOurs),
             std::string());
    // The add did not reach the list: nothing to record.
    CHECK_EQ(languageAddedByUs(list({kEnUs}), list({kEnUs}), kOurs), std::string());
    CHECK_EQ(languageAddedByUs(list({kEnUs}), list({kEnUs, {"vi", {kWindowsVietnameseSpec}}}), kOurs), std::string());
}

// ---- the plan at uninstall

TEST(langclean_plan_removes_only_what_viettelex_added) {
    // We added `vi`, nothing else under it: the language goes.
    LangCleanupPlan p = planLanguageCleanup(list({kEnUs, {"vi", {kOurs}}}), kOurs, "vi");
    CHECK(p.action == LangCleanup::RemoveLanguage);
    CHECK_EQ(p.tag, std::string("vi"));
    // The record is compared without case.
    CHECK(planLanguageCleanup(list({kEnUs, {"vi", {kOursLower}}}), kOurs, "VI").action == LangCleanup::RemoveLanguage);
    // We added it, but the user put another keyboard under it since: only ours goes.
    CHECK(planLanguageCleanup(list({kEnUs, {"vi", {kOurs, kWindowsVietnameseSpec}}}), kOurs, "vi").action ==
          LangCleanup::RemoveKeyboard);
    CHECK(planLanguageCleanup(list({kEnUs, {"vi", {kOtherTip, kOurs}}}), kOurs, "vi").action ==
          LangCleanup::RemoveKeyboard);
    // Our keyboard is not in the list: nothing.
    CHECK(planLanguageCleanup(list({kEnUs}), kOurs, "vi").action == LangCleanup::Nothing);
    CHECK(planLanguageCleanup(list({kEnUs, {"vi", {kWindowsVietnameseSpec}}}), kOurs, "vi").action ==
          LangCleanup::Nothing);
    CHECK(planLanguageCleanup({}, kOurs, "vi").action == LangCleanup::Nothing);
}

TEST(langclean_plan_never_removes_the_users_own_language) {
    // No record (the keyboard was added by 2.0.7 or older): the language is the user's.
    LangCleanupPlan p = planLanguageCleanup(list({kEnUs, {"vi", {kOurs}}}), kOurs, "");
    CHECK(p.action == LangCleanup::RestoreWindowsKeyboard);
    CHECK_EQ(p.tag, std::string("vi"));
    // The record names another tag than the one our keyboard is under now.
    CHECK(planLanguageCleanup(list({kEnUs, {"vi-VN", {kOurs}}}), kOurs, "vi").action ==
          LangCleanup::RestoreWindowsKeyboard);
    // The user made Vietnamese the first (display) language: it stays, whatever the record.
    CHECK(planLanguageCleanup(list({{"vi", {kOurs}}, kEnUs}), kOurs, "vi").action ==
          LangCleanup::RestoreWindowsKeyboard);
    // The only language of the list.
    CHECK(planLanguageCleanup(list({{"vi", {kOurs}}}), kOurs, "vi").action == LangCleanup::RestoreWindowsKeyboard);
    // A second Vietnamese language of the user's own in the list: ours is not removed as a
    // language (layouts and CTF entries are keyed by the language id both share).
    CHECK(planLanguageCleanup(list({kEnUs, {"vi", {kOurs}}, {"vi-VN", {kWindowsVietnameseSpec}}}), kOurs, "vi").action ==
          LangCleanup::RestoreWindowsKeyboard);
}

// ---- after Windows' own call: what is still wrong

TEST(langclean_leftover_installed_207_keyboard_still_listed) {
    // 2.0.7: InstallLayoutOrTip left everything as it was (vi with our keyboard).
    const LangCleanupPlan plan{LangCleanup::RemoveLanguage, "vi"};
    LangLeftover l = languageLeftover(list({kEnUs, {"vi", {kOurs}}}), plan, kOurs);
    CHECK(l.dropLanguage);
    CHECK(!l.dropOurInput);  // the whole key goes
    CHECK(!l.writeWindowsKeyboard);
    CHECK_EQ(l.tag, std::string("vi"));
    // Windows removed ours and kept the language, empty or with its own keyboard.
    CHECK(languageLeftover(list({kEnUs, {"vi", {}}}), plan, kOurs).dropLanguage);
    CHECK(languageLeftover(list({kEnUs, {"vi", {kWindowsVietnameseSpec}}}), plan, kOurs).dropLanguage);
    // Windows removed the language itself: nothing left to do.
    l = languageLeftover(list({kEnUs}), plan, kOurs);
    CHECK(!l.dropLanguage && !l.dropOurInput && !l.writeWindowsKeyboard);
    // A keyboard that is neither ours nor Windows' own appeared: the language stays.
    l = languageLeftover(list({kEnUs, {"vi", {kOtherTip, kOurs}}}), plan, kOurs);
    CHECK(!l.dropLanguage);
    CHECK(l.dropOurInput);
    CHECK(!l.writeWindowsKeyboard);
    // Never the only language.
    l = languageLeftover(list({{"vi", {kOurs}}}), plan, kOurs);
    CHECK(!l.dropLanguage);
    CHECK(l.dropOurInput && l.writeWindowsKeyboard);
}

TEST(langclean_leftover_users_language_keeps_a_keyboard) {
    const LangCleanupPlan restore{LangCleanup::RestoreWindowsKeyboard, "vi"};
    // Windows' keyboard went in, ours came out: nothing left.
    LangLeftover l = languageLeftover(list({kEnUs, {"vi", {kWindowsVietnameseSpec}}}), restore, kOurs);
    CHECK(!l.dropLanguage && !l.dropOurInput && !l.writeWindowsKeyboard);
    // Ours is still there: it goes; the language is never dropped.
    l = languageLeftover(list({kEnUs, {"vi", {kWindowsVietnameseSpec, kOursLower}}}), restore, kOurs);
    CHECK(l.dropOurInput && !l.writeWindowsKeyboard && !l.dropLanguage);
    // Neither call took: ours goes and Windows' keyboard is written in its place.
    l = languageLeftover(list({kEnUs, {"vi", {kOurs}}}), restore, kOurs);
    CHECK(l.dropOurInput && l.writeWindowsKeyboard && !l.dropLanguage);
    // Other keyboards under the language: only ours, if it is still there.
    const LangCleanupPlan keyboard{LangCleanup::RemoveKeyboard, "vi"};
    l = languageLeftover(list({kEnUs, {"vi", {kOtherTip, kOurs}}}), keyboard, kOurs);
    CHECK(l.dropOurInput && !l.writeWindowsKeyboard && !l.dropLanguage);
    l = languageLeftover(list({kEnUs, {"vi", {kOtherTip}}}), keyboard, kOurs);
    CHECK(!l.dropOurInput && !l.writeWindowsKeyboard && !l.dropLanguage);
    // Nothing planned: nothing done.
    l = languageLeftover(list({kEnUs, {"vi", {kOurs}}}), LangCleanupPlan{}, kOurs);
    CHECK(!l.dropOurInput && !l.writeWindowsKeyboard && !l.dropLanguage);
}

// The whole round on the machine of the report: English only -> install -> uninstall.
TEST(langclean_install_then_uninstall_leaves_the_list_as_it_was) {
    const std::vector<UserLanguage> before = list({kEnUs});
    const std::vector<UserLanguage> installed = list({kEnUs, {"vi", {kOurs}}});
    const std::string record = languageAddedByUs(before, installed, kOurs);
    const LangCleanupPlan plan = planLanguageCleanup(installed, kOurs, record);
    CHECK(plan.action == LangCleanup::RemoveLanguage);
    const LangLeftover left = languageLeftover(installed, plan, kOurs);  // Windows' call did nothing
    CHECK(left.dropLanguage);
    const std::vector<std::string> tags = languagesWithout({"en-US", "vi"}, left.tag);
    CHECK_EQ(tags.size(), size_t(1));
    CHECK_EQ(tags[0], std::string("en-US"));
    // The user who had Vietnamese before keeps it, with Windows' keyboard as before.
    const std::vector<UserLanguage> had = list({kEnUs, {"vi", {kWindowsVietnameseSpec}}});
    const std::vector<UserLanguage> hadInstalled = list({kEnUs, {"vi", {kWindowsVietnameseSpec, kOurs}}});
    const std::string record2 = languageAddedByUs(had, hadInstalled, kOurs);
    CHECK(record2.empty());
    CHECK(planLanguageCleanup(hadInstalled, kOurs, record2).action == LangCleanup::RemoveKeyboard);
    // ...even after the welcome's "Gỡ" took Windows' keyboard out of it.
    const LangCleanupPlan p3 = planLanguageCleanup(list({kEnUs, {"vi", {kOurs}}}), kOurs, record2);
    CHECK(p3.action == LangCleanup::RestoreWindowsKeyboard);
    CHECK(!languageLeftover(list({kEnUs, {"vi", {kOurs}}}), p3, kOurs).dropLanguage);
}

TEST(langclean_languages_without) {
    CHECK(languagesWithout({"en-US", "vi", "fr-FR"}, "VI") == (std::vector<std::string>{"en-US", "fr-FR"}));
    CHECK(languagesWithout({"en-US"}, "vi") == (std::vector<std::string>{"en-US"}));
    CHECK(languagesWithout({"vi"}, "vi").empty());  // the caller never writes an empty list
}

TEST(langclean_preload_without_vietnamese) {
    using P = std::vector<std::pair<std::string, std::string>>;
    // Read in any order; renumbered from 1.
    PreloadRewrite r = preloadWithoutVietnamese(P{{"2", "0000042a"}, {"1", "00000409"}, {"3", "0000040c"}}, {});
    CHECK(r.changed);
    CHECK(r.preload == (std::vector<std::string>{"00000409", "0000040c"}));
    // Substitutes of the removed layouts go with them, the others stay.
    r = preloadWithoutVietnamese(P{{"1", "00000409"}, {"2", "d001042a"}}, {"D001042A", "d0010409"});
    CHECK(r.changed);
    CHECK(r.preload == (std::vector<std::string>{"00000409"}));
    CHECK(r.dropSubstitutes == (std::vector<std::string>{"D001042A"}));
    // Nothing Vietnamese: untouched.
    r = preloadWithoutVietnamese(P{{"1", "00000409"}}, {"d0010409"});
    CHECK(!r.changed);
    CHECK(r.dropSubstitutes.empty());
    // Never emptied.
    r = preloadWithoutVietnamese(P{{"1", "0000042a"}}, {});
    CHECK(!r.changed);
    CHECK(r.preload == (std::vector<std::string>{"0000042a"}));
    // "10" sorts after "2".
    r = preloadWithoutVietnamese(P{{"10", "0000040c"}, {"2", "0000042a"}, {"1", "00000409"}}, {});
    CHECK(r.preload == (std::vector<std::string>{"00000409", "0000040c"}));
}

TEST(langclean_ctf_sort_order_never_gets_a_hole) {
    using P = std::vector<std::pair<std::string, std::string>>;
    const std::string ours = "{A93425B6-980D-4BB2-83C4-2DA555A30D85}";
    const std::string other = "{11111111-2222-3333-4444-555555555555}";
    // The report: one entry, ours.
    CHECK(sortOrderKeysToDelete(P{{"00000000", "{a93425b6-980d-4bb2-83c4-2da555a30d85}"}}, ours) ==
          (std::vector<std::string>{"00000000"}));
    // Ours at the end: it goes. Two of ours at the end: both.
    CHECK(sortOrderKeysToDelete(P{{"00000000", other}, {"00000001", ours}}, ours) ==
          (std::vector<std::string>{"00000001"}));
    CHECK(sortOrderKeysToDelete(P{{"00000001", ours}, {"00000002", ours}, {"00000000", other}}, ours) ==
          (std::vector<std::string>{"00000002", "00000001"}));
    // Ours before another entry: left (no hole in the numbering).
    CHECK(sortOrderKeysToDelete(P{{"00000000", ours}, {"00000001", other}}, ours).empty());
    CHECK(sortOrderKeysToDelete(P{{"00000000", other}}, ours).empty());
    CHECK(sortOrderKeysToDelete({}, ours).empty());
}

TEST(langclean_cleanup_bits_are_distinct) {
    const unsigned all[] = {kCleanupKeyboardWasListed, kCleanupApiRemoved,          kCleanupRegistryFixed,
                            kCleanupLanguageRemoved,   kCleanupWindowsKeyboardKept, kCleanupStillListed,
                            kCleanupOverrideCleared,   kCleanupPreloadRestored,     kCleanupSessionRepaired};
    unsigned seen = 0;
    for (unsigned b : all) {
        CHECK(b != 0 && (b & (b - 1)) == 0);
        CHECK(!(seen & b));
        seen |= b;
    }
}

// VM round: a user's own Vietnamese language that kept its own keyboard (Windows' Telex)
// gave code 67 — bit 16 was only set when Windows' keyboard was put in our place.
TEST(langclean_bit_16_says_the_language_kept_another_keyboard) {
    const std::string telex = "042A:{C2CB2CF0-AF47-413E-9780-8BC3A3C16068}{5FB02EC5-0A77-4684-B4FA-DEF8A2195628}";
    // The user's own keyboard stayed.
    CHECK(languageKeepsAnotherKeyboard(list({kEnUs, {"vi", {telex}}}), "vi", kOurs));
    // Windows' keyboard was put in our place.
    CHECK(languageKeepsAnotherKeyboard(list({kEnUs, {"VI", {kWindowsVietnameseSpec}}}), "vi", kOurs));
    // The language is gone, or still holds only ours (nothing worked), or no language at all.
    CHECK(!languageKeepsAnotherKeyboard(list({kEnUs}), "vi", kOurs));
    CHECK(!languageKeepsAnotherKeyboard(list({kEnUs, {"vi", {kOursLower}}}), "vi", kOurs));
    CHECK(!languageKeepsAnotherKeyboard(list({kEnUs, {"vi", {telex}}}), "", kOurs));
}

// ---- the sign-in order (Keyboard Layout\Preload)

// VM round, user with `vi` + Windows' Vietnamese Telex before the install: Preload was
// 1=00000409 2=0000042a, after install + uninstall 1=0000042a 2=00000409.
TEST(langclean_preload_order_is_put_back) {
    using V = std::vector<std::string>;
    CHECK(preloadOrderRestored({"0000042a", "00000409"}, {"00000409", "0000042a"}) == (V{"00000409", "0000042a"}));
    // Already as it was / nothing recorded: untouched.
    CHECK(preloadOrderRestored({"00000409", "0000042a"}, {"00000409", "0000042a"}) == (V{"00000409", "0000042a"}));
    CHECK(preloadOrderRestored({"0000042a", "00000409"}, {}) == (V{"0000042a", "00000409"}));
    // A layout the user added since keeps its place — also in front (their new default).
    CHECK(preloadOrderRestored({"0000040c", "0000042a", "00000409"}, {"00000409", "0000042a"}) ==
          (V{"0000040c", "00000409", "0000042a"}));
    CHECK(preloadOrderRestored({"0000042a", "0000040c", "00000409"}, {"00000409", "0000042a"}) ==
          (V{"00000409", "0000040c", "0000042a"}));
    // A recorded layout that is gone is not brought back; the spelling now in the registry stays.
    CHECK(preloadOrderRestored({"0000042A", "00000409"}, {"00000409", "0000040c", "0000042a"}) ==
          (V{"00000409", "0000042A"}));
    // A value listed twice: the list is left as it is rather than lose one.
    CHECK(preloadOrderRestored({"00000409", "00000409", "0000042a"}, {"0000042a", "00000409"}) ==
          (V{"00000409", "00000409", "0000042a"}));
    CHECK(preloadOrderRestored({}, {"00000409"}).empty());
}

// An upgrade from 2.0.7 has no recorded order, and its language stays at uninstall (with
// Windows' keyboard: nobody knows who added it). VietTelex's default had put the Vietnamese
// entry first; left there, the next sign-in would start on Windows' Vietnamese keyboard.
TEST(langclean_preload_without_a_record_follows_the_language_list) {
    using V = std::vector<std::string>;
    CHECK(preloadVietnameseBehind({"0000042a", "00000409"}) == (V{"00000409", "0000042a"}));
    CHECK(preloadVietnameseBehind({"0000042A", "00000409", "0000040c"}) == (V{"00000409", "0000040c", "0000042A"}));
    CHECK(preloadVietnameseBehind({"00000409", "d001042a", "0000040c", "0000042a"}) ==
          (V{"00000409", "0000040c", "d001042a", "0000042a"}));
    // Already behind, only Vietnamese, or empty: as it is.
    CHECK(preloadVietnameseBehind({"00000409", "0000042a"}) == (V{"00000409", "0000042a"}));
    CHECK(preloadVietnameseBehind({"0000042a"}) == (V{"0000042a"}));
    CHECK(preloadVietnameseBehind({}).empty());
}

TEST(langclean_preload_record_round_trip) {
    using V = std::vector<std::string>;
    CHECK_EQ(preloadRecord({"00000409", "0000042a"}), std::string("00000409,0000042a"));
    CHECK(parsePreloadRecord("00000409,0000042a") == (V{"00000409", "0000042a"}));
    CHECK(parsePreloadRecord("").empty());
    CHECK(parsePreloadRecord(",00000409,,") == (V{"00000409"}));
    // As the registry gives them: any order, a name that is no number is not a layout slot.
    const std::vector<std::pair<std::string, std::string>> read = {
        {"2", "0000042a"}, {"10", "0000040c"}, {"1", "00000409"}, {"note", "x"}};
    const auto ordered = preloadInOrder(read);
    CHECK_EQ(ordered.size(), size_t(3));
    CHECK_EQ(ordered[0].second, std::string("00000409"));
    CHECK_EQ(ordered[1].second, std::string("0000042a"));
    CHECK_EQ(ordered[2].first, std::string("10"));
}

// ---- the session after the list is right

namespace {
const uintptr_t kEng = 0x04090409, kVieWindows = 0x042A042A, kVieOurs = 0x0409042A;
const unsigned kOurWord = 0x0409;
}  // namespace

// VM round (cases A, B, E: English-only machine): after the uninstall the list was right but
// Win+Space still showed "VIE Vietnamese" (HKL 042A042A) and it was the active layout. The
// uninstall's consent prompt had loaded it while VietTelex was the session's keyboard.
TEST(langclean_session_uninstall_unloads_the_layout_windows_loaded) {
    // Before VietTelex's keyboard is taken out (it is still in the list): the stray goes,
    // and the windows on it go to a layout that stays — never VietTelex's own.
    const std::vector<UserLanguage> installed = list({kEnUs, {"vi", {kOurs}}});
    const SessionRepair pre = planSessionRepair({kVieOurs, kEng, kVieWindows}, installed, kOurs, kOurWord, {kVieOurs}, true);
    CHECK(pre.unload == (std::vector<uintptr_t>{kVieWindows}));
    CHECK_EQ(pre.activate, kEng);
    // ...only VietTelex and the stray are loaded: nowhere to go, nothing is done.
    CHECK(planSessionRepair({kVieOurs, kVieWindows}, installed, kOurs, kOurWord, {kVieOurs}, true).unload.empty());
    // Which threads are asked: on the stray, or on a Vietnamese layout that is gone.
    CHECK(threadNeedsAnotherLayout(kVieWindows, pre, {kVieOurs, kEng, kVieWindows}));
    CHECK(!threadNeedsAnotherLayout(kVieOurs, pre, {kVieOurs, kEng, kVieWindows}));  // still loaded: Windows moves it
    CHECK(threadNeedsAnotherLayout(kVieOurs, pre, {kEng, kVieWindows}));             // gone
    CHECK(!threadNeedsAnotherLayout(kEng, pre, {kEng, kVieWindows}));
    CHECK(!threadNeedsAnotherLayout(0, pre, {kEng}));
    CHECK(!threadNeedsAnotherLayout(kVieWindows, SessionRepair{}, {kEng, kVieWindows}));  // no plan: nobody is asked
    // After the keyboard and the language are out of the list:
    const SessionRepair r = planSessionRepair({kVieWindows, kEng}, list({kEnUs}), kOurs, kOurWord, {kEng});
    CHECK(r.unload == (std::vector<uintptr_t>{kVieWindows}));
    CHECK_EQ(r.activate, kEng);
    // VietTelex's own layout handle may linger too: no Vietnamese language is left, all go.
    const SessionRepair both = planSessionRepair({kEng, kVieOurs, kVieWindows}, list({kEnUs}), kOurs, kOurWord, {});
    CHECK(both.unload == (std::vector<uintptr_t>{kVieOurs, kVieWindows}));
    CHECK_EQ(both.activate, kEng);
    // The keyboard used before VietTelex is preferred when it is still loaded and no stray.
    const uintptr_t fr = 0x040C040C;
    CHECK_EQ(planSessionRepair({kEng, fr, kVieWindows}, list({kEnUs}), kOurs, kOurWord, {fr}).activate, fr);
    CHECK_EQ(planSessionRepair({kEng, fr, kVieWindows}, list({kEnUs}), kOurs, kOurWord, {kVieWindows, 0, 0x04110411}).activate,
             kEng);
    // Nothing else to go to: nothing is unloaded.
    const SessionRepair only = planSessionRepair({kVieWindows}, list({kEnUs}), kOurs, kOurWord, {});
    CHECK(only.unload.empty() && only.activate == 0);
    // A clean session: nothing to do.
    CHECK(planSessionRepair({kEng}, list({kEnUs}), kOurs, kOurWord, {kEng}).unload.empty());
}

// VM round: after an upgrade from 2.0.7 the same layout was loaded (the upgrade's consent
// prompt) and the open window typed with it; the new version unloads it at the end of the
// install / at its start and asks that window back onto VietTelex.
TEST(langclean_session_after_upgrade_keeps_viettelex_drops_the_stray) {
    const SessionRepair r =
        planSessionRepair({kEng, kVieOurs, kVieWindows}, list({kEnUs, {"vi", {kOurs}}}), kOurs, kOurWord, {kVieOurs});
    CHECK(r.unload == (std::vector<uintptr_t>{kVieWindows}));
    CHECK_EQ(r.activate, kVieOurs);
    // Sign-extended handles (a 64-bit process) are the same layouts.
    const uintptr_t wide = static_cast<uintptr_t>(static_cast<intptr_t>(static_cast<int32_t>(0xF0C1042Au)));
    CHECK(sameLayout(wide, 0xF0C1042Au));
    const std::vector<uintptr_t> s = strayVietnameseLayouts({wide, 0xF0C1042Au, kVieOurs}, list({kEnUs, {"vi", {kOurs}}}), kOurs, kOurWord);
    CHECK_EQ(s.size(), size_t(1));
}

// A Vietnamese keyboard of the user's own in the list: the loaded layout may be its, so
// nothing is judged — the user's Windows keyboard is never unloaded.
TEST(langclean_session_never_unloads_what_the_list_may_stand_behind) {
    const std::string telex = "042A:{C2CB2CF0-AF47-413E-9780-8BC3A3C16068}{5FB02EC5-0A77-4684-B4FA-DEF8A2195628}";
    CHECK(strayVietnameseLayouts({kEng, kVieWindows}, list({kEnUs, {"vi", {kWindowsVietnameseSpec}}}), kOurs, kOurWord).empty());
    CHECK(strayVietnameseLayouts({kEng, kVieWindows, kVieOurs}, list({kEnUs, {"vi", {telex, kOurs}}}), kOurs, kOurWord).empty());
    CHECK(strayVietnameseLayouts({kEng, kVieWindows}, list({kEnUs, {"vi-VN", {telex}}}), kOurs, kOurWord).empty());
    // A second Vietnamese tag with another keyboard: same.
    CHECK(strayVietnameseLayouts({kEng, kVieWindows}, list({kEnUs, {"vi", {kOurs}}, {"vi-VN", {telex}}}), kOurs, kOurWord).empty());
    // A Vietnamese language with nothing under it (Windows types it with its own layout).
    CHECK(strayVietnameseLayouts({kEng, kVieWindows}, list({kEnUs, {"vi", {}}}), kOurs, kOurWord).empty());
    // Other languages' layouts are never touched.
    CHECK(strayVietnameseLayouts({kEng, 0x040C040C}, list({kEnUs}), kOurs, kOurWord).empty());
}

// Field test of 2.0.80: en-US + Windows' own Vietnamese Telex keyboard (a text service that
// types through the US layout) + VietTelex. A consent prompt left Windows' plain layout
// loaded and the window in front on it ("tieengs 12" -> "tieengs ăâ"); the list names no
// "042A:0000042A", yet "another Vietnamese keyboard is listed" meant hands off.
TEST(langclean_session_windows_layout_goes_when_only_text_services_are_listed) {
    const std::string telex = "042A:{C2CB2CF0-AF47-413E-9780-8BC3A3C16068}{5FB02EC5-0A77-4684-B4FA-DEF8A2195628}";
    const std::vector<TextServiceLayout> services = {{telex, 0x04090409}};
    const std::vector<UserLanguage> both = list({kEnUs, {"vi", {telex, kOurs}}});
    CHECK(strayVietnameseLayouts({kEng, kVieOurs, kVieWindows}, both, kOurs, kOurWord, services) ==
          (std::vector<uintptr_t>{kVieWindows}));
    // The specs of the list compare without case.
    const std::vector<TextServiceLayout> lower = {
        {"042a:{c2cb2cf0-af47-413e-9780-8bc3a3c16068}{5fb02ec5-0a77-4684-b4fa-def8a2195628}", 0x04090409}};
    CHECK_EQ(strayVietnameseLayouts({kEng, kVieOurs, kVieWindows}, both, kOurs, kOurWord, lower).size(), size_t(1));
    // The repair: the layout goes, VietTelex's handle (shared with that keyboard) stays.
    const SessionRepair r = planSessionRepair({kEng, kVieOurs, kVieWindows}, both, kOurs, kOurWord, {kVieOurs}, false, services);
    CHECK(r.unload == (std::vector<uintptr_t>{kVieWindows}));
    CHECK_EQ(r.activate, kVieOurs);
    // The uninstall on that machine (exit code without bit 256 before): before our keyboard
    // leaves, and after it — the other keyboard's layout handle is never touched.
    const SessionRepair pre = planSessionRepair({kEng, kVieOurs, kVieWindows}, both, kOurs, kOurWord, {kEng}, true, services);
    CHECK(pre.unload == (std::vector<uintptr_t>{kVieWindows}));
    CHECK_EQ(pre.activate, kEng);
    const SessionRepair post =
        planSessionRepair({kEng, kVieOurs, kVieWindows}, list({kEnUs, {"vi", {telex}}}), kOurs, kOurWord, {kEng}, false, services);
    CHECK(post.unload == (std::vector<uintptr_t>{kVieWindows}));
    // A plain US layout listed under Vietnamese stands on 0409042A, not on Windows' layout.
    CHECK_EQ(strayVietnameseLayouts({kEng, kVieOurs, kVieWindows}, list({kEnUs, {"vi", {"042A:00000409", kOurs}}}), kOurs,
                                    kOurWord, services).size(),
             size_t(1));
}

TEST(langclean_session_windows_layout_stays_when_the_list_names_it) {
    const std::string telex = "042A:{C2CB2CF0-AF47-413E-9780-8BC3A3C16068}{5FB02EC5-0A77-4684-B4FA-DEF8A2195628}";
    const std::string bare = "042A:{11111111-2222-3333-4444-555555555555}{66666666-7777-8888-9999-AAAAAAAAAAAA}";
    const std::vector<TextServiceLayout> services = {{telex, 0x04090409}, {bare, 0}};
    const std::vector<uintptr_t> loaded = {kEng, kVieOurs, kVieWindows};
    // "042A:0000042A" in the list: the user's own Windows keyboard — untouched.
    CHECK(strayVietnameseLayouts(loaded, list({kEnUs, {"vi", {kWindowsVietnameseSpec, kOurs}}}), kOurs, kOurWord, services).empty());
    CHECK(strayVietnameseLayouts(loaded, list({kEnUs, {"vi", {telex, "042a:0000042a", kOurs}}}), kOurs, kOurWord, services).empty());
    CHECK(strayVietnameseLayouts(loaded, list({kEnUs, {"vi", {kOurs}}, {"vi-VN", {kWindowsVietnameseSpec}}}), kOurs, kOurWord,
                                 services).empty());
    // A text service with no substitute layout reported does not say what it stands on: with
    // no other witness (sign-in layouts, the session) nothing is judged.
    CHECK(strayVietnameseLayouts(loaded, list({kEnUs, {"vi", {bare, kOurs}}}), kOurs, kOurWord, services).empty());
    // A keyboard whose layout is not known (a service the machine does not report, a layout
    // variant): nothing is judged, as before.
    CHECK(strayVietnameseLayouts(loaded, list({kEnUs, {"vi", {telex, kOurs}}}), kOurs, kOurWord, {}).empty());
    CHECK(strayVietnameseLayouts(loaded, list({kEnUs, {"vi", {"042A:0001042A", kOurs}}}), kOurs, kOurWord, services).empty());
    CHECK(strayVietnameseLayouts(loaded, list({kEnUs, {"vi", {"something else", kOurs}}}), kOurs, kOurWord, services).empty());
    // With other keyboards listed, only Windows' own layout is ever judged.
    const uintptr_t variant = 0xF0C1042A;
    CHECK(strayVietnameseLayouts({kEng, kVieOurs, variant}, list({kEnUs, {"vi", {telex, kOurs}}}), kOurs, kOurWord, services).empty());
}

TEST(langclean_layout_of_a_listed_keyboard) {
    const std::string telex = "042A:{C2CB2CF0-AF47-413E-9780-8BC3A3C16068}{5FB02EC5-0A77-4684-B4FA-DEF8A2195628}";
    const std::vector<TextServiceLayout> services = {{telex, 0x04090409}};
    uintptr_t hkl = 0;
    CHECK(layoutOfListedKeyboard(kWindowsVietnameseSpec, services, hkl) && hkl == kWindowsVietnameseHkl);
    CHECK(layoutOfListedKeyboard("042A:00000409", services, hkl) && hkl == 0x0409042A);
    CHECK(layoutOfListedKeyboard(telex, services, hkl) && hkl == kVieOurs);
    CHECK(!layoutOfListedKeyboard(telex, {}, hkl));
    CHECK(!layoutOfListedKeyboard(telex, {{telex, 0}}, hkl));  // no substitute reported: it does not say
    CHECK(layoutOfListedKeyboard(telex, {{telex, 0x042A042A}}, hkl) && hkl == kWindowsVietnameseHkl);
    CHECK(!layoutOfListedKeyboard("042A:0001042A", services, hkl));
    CHECK(!layoutOfListedKeyboard("042A:", services, hkl));
    CHECK(!layoutOfListedKeyboard("0409:00000409", services, hkl));
    CHECK(!layoutOfListedKeyboard("042A:0000042G", services, hkl));
    CHECK(otherVietnameseKeyboardListed(list({kEnUs, {"vi", {telex, kOurs}}}), kOurs));
    CHECK(!otherVietnameseKeyboardListed(list({kEnUs, {"vi", {kOursLower}}}), kOurs));
    CHECK(!otherVietnameseKeyboardListed(list({kEnUs}), kOurs));
}

// (2.0.8, second field test) en-US + Windows' Vietnamese Telex keyboard + VietTelex. That text
// service reports no substitute layout, and the first rule read "none" as "stands on the
// language's own layout": 042A042A was left alone after every consent prompt, although the
// session with that keyboard alone was 04090409 0409042a. Now "none" says nothing, and what a
// sign-in loads (Preload through Substitutes) is heard.
TEST(langclean_session_windows_layout_goes_when_the_sign_in_does_without_it) {
    const std::string telex = "042A:{C2CB2CF0-AF47-413E-9780-8BC3A3C16068}{5FB02EC5-0A77-4684-B4FA-DEF8A2195628}";
    const std::vector<UserLanguage> both = list({kEnUs, {"vi", {telex, kOurs}}});
    const std::vector<uintptr_t> loaded = {kEng, kVieOurs, kVieWindows};
    LayoutEvidence ev;
    ev.services = {{telex, 0, true, true}};  // listed, enabled, no substitute reported
    // The old rule's whole evidence: nothing is unloaded (this is what the field test showed).
    CHECK(strayVietnameseLayouts(loaded, both, kOurs, kOurWord, ev).empty());
    CHECK(judgeWindowsLayout(both, kOurs, ev) == WindowsLayoutVerdict::NoEvidence);
    // The sign-in: Vietnamese on the US layout.
    ev.signIn = vietnameseSignInLayouts({{"1", "00000409"}, {"2", "0000042a"}}, {{"0000042a", "00000409"}});
    CHECK(ev.signIn == SignInLayouts::WithoutWindowsLayout);
    CHECK(judgeWindowsLayout(both, kOurs, ev) == WindowsLayoutVerdict::StraySignIn);
    CHECK(strayVietnameseLayouts(loaded, both, kOurs, kOurWord, ev) == (std::vector<uintptr_t>{kVieWindows}));
    const SessionRepair r = planSessionRepair(loaded, both, kOurs, kOurWord, {kVieOurs}, false, ev);
    CHECK(r.unload == (std::vector<uintptr_t>{kVieWindows}));
    CHECK_EQ(r.activate, kVieOurs);
    // The uninstall there (211 without bit 256 in the field test): before and after our
    // keyboard leaves the list.
    CHECK(planSessionRepair(loaded, both, kOurs, kOurWord, {kEng}, true, ev).unload == (std::vector<uintptr_t>{kVieWindows}));
    CHECK(planSessionRepair(loaded, list({kEnUs, {"vi", {telex}}}), kOurs, kOurWord, {kEng}, false, ev).unload ==
          (std::vector<uintptr_t>{kVieWindows}));
    // A service registered on the machine but not in the user's list is never asked.
    const std::string elsewhere = "042A:{11111111-2222-3333-4444-555555555555}{66666666-7777-8888-9999-AAAAAAAAAAAA}";
    ev.services.push_back({elsewhere, 0x042A042A, false, true});
    CHECK(judgeWindowsLayout(both, kOurs, ev) == WindowsLayoutVerdict::StraySignIn);
    // Only Windows' own layout is ever judged in this case.
    CHECK(strayVietnameseLayouts({kEng, kVieOurs, uintptr_t(0xF0C1042A)}, both, kOurs, kOurWord, ev).empty());
}

// Each list shape, with every witness against the layout's removal heard first.
TEST(langclean_session_windows_layout_stays_when_anything_stands_on_it) {
    const std::string telex = "042A:{C2CB2CF0-AF47-413E-9780-8BC3A3C16068}{5FB02EC5-0A77-4684-B4FA-DEF8A2195628}";
    const std::vector<uintptr_t> loaded = {kEng, kVieOurs, kVieWindows};
    LayoutEvidence without;
    without.services = {{telex, 0, true, true}};
    without.signIn = SignInLayouts::WithoutWindowsLayout;
    without.seenWithout = {telex, kWindowsVietnameseSpec};
    // The list names Windows' own keyboard: untouched whatever else is known.
    const std::vector<UserLanguage> named = list({kEnUs, {"vi", {telex, kWindowsVietnameseSpec, kOurs}}});
    CHECK(judgeWindowsLayout(named, kOurs, without) == WindowsLayoutVerdict::ListNamesIt);
    CHECK(strayVietnameseLayouts(loaded, named, kOurs, kOurWord, without).empty());
    // A listed text service reports it as its substitute layout.
    LayoutEvidence onIt = without;
    onIt.services = {{telex, 0x042A042A, true, true}};
    const std::vector<UserLanguage> both = list({kEnUs, {"vi", {telex, kOurs}}});
    CHECK(judgeWindowsLayout(both, kOurs, onIt) == WindowsLayoutVerdict::ServiceStandsOnIt);
    CHECK(strayVietnameseLayouts(loaded, both, kOurs, kOurWord, onIt).empty());
    // A sign-in loads it: that outweighs what the session showed and what the services say.
    LayoutEvidence signIn;
    signIn.services = {{telex, 0x04090409, true, true}};
    signIn.seenWithout = {telex};
    signIn.signIn = SignInLayouts::WithWindowsLayout;
    CHECK(judgeWindowsLayout(both, kOurs, signIn) == WindowsLayoutVerdict::SignInLoadsIt);
    CHECK(strayVietnameseLayouts(loaded, both, kOurs, kOurWord, signIn).empty());
    // A Vietnamese language with no keyboard: Windows stands its own layout behind it.
    CHECK(judgeWindowsLayout(list({kEnUs, {"vi", {telex, kOurs}}, {"vi-VN", {}}}), kOurs, without) ==
          WindowsLayoutVerdict::LanguageEmpty);
    CHECK(strayVietnameseLayouts(loaded, list({kEnUs, {"vi", {telex, kOurs}}, {"vi-VN", {}}}), kOurs, kOurWord, without).empty());
    // No other Vietnamese keyboard: not this rule's case (VietTelex alone keeps its own rule).
    CHECK(judgeWindowsLayout(list({kEnUs, {"vi", {kOurs}}}), kOurs, without) == WindowsLayoutVerdict::NotJudged);
    CHECK(strayVietnameseLayouts(loaded, list({kEnUs, {"vi", {kOurs}}}), kOurs, kOurWord, without) ==
          (std::vector<uintptr_t>{kVieWindows}));
    CHECK(verdictIsStray(WindowsLayoutVerdict::StraySignIn) && verdictIsStray(WindowsLayoutVerdict::StraySeen) &&
          verdictIsStray(WindowsLayoutVerdict::StrayServices));
    CHECK(!verdictIsStray(WindowsLayoutVerdict::NoEvidence) && !verdictIsStray(WindowsLayoutVerdict::SignInLoadsIt) &&
          !verdictIsStray(WindowsLayoutVerdict::ListNamesIt) && !verdictIsStray(WindowsLayoutVerdict::NotJudged));
}

TEST(langclean_sign_in_layouts_read_through_substitutes) {
    using P = std::vector<std::pair<std::string, std::string>>;
    // Vietnamese on the US layout (a text service with a US substitute, or one Windows stands on it).
    CHECK(vietnameseSignInLayouts(P{{"1", "00000409"}, {"2", "0000042a"}}, P{{"0000042a", "00000409"}}) ==
          SignInLayouts::WithoutWindowsLayout);
    CHECK(vietnameseSignInLayouts(P{{"1", "0000042A"}, {"2", "00000409"}}, P{{"0000042a", "00000409"}}) ==
          SignInLayouts::WithoutWindowsLayout);  // names compare without case
    // Not substituted: Windows' own layout is loaded at sign-in.
    CHECK(vietnameseSignInLayouts(P{{"1", "00000409"}, {"2", "0000042a"}}, P{}) == SignInLayouts::WithWindowsLayout);
    CHECK(vietnameseSignInLayouts(P{{"1", "00000409"}, {"2", "0000042a"}}, P{{"00000409", "00020409"}}) ==
          SignInLayouts::WithWindowsLayout);
    // Two Vietnamese entries: the plain one, and a made-up id on the US layout.
    CHECK(vietnameseSignInLayouts(P{{"1", "00000409"}, {"2", "0000042a"}, {"3", "d001042a"}}, P{{"d001042a", "00000409"}}) ==
          SignInLayouts::WithWindowsLayout);
    CHECK(vietnameseSignInLayouts(P{{"1", "00000409"}, {"2", "0000042a"}, {"3", "d001042a"}},
                                  P{{"0000042a", "00000409"}, {"d001042a", "0000042a"}}) == SignInLayouts::WithWindowsLayout);
    CHECK(vietnameseSignInLayouts(P{{"1", "d001042a"}}, P{{"d001042a", "00000409"}}) == SignInLayouts::WithoutWindowsLayout);
    // Not understood: no Vietnamese entry, a made-up id without its substitute, a broken value.
    CHECK(vietnameseSignInLayouts(P{{"1", "00000409"}}, P{}) == SignInLayouts::Unknown);
    CHECK(vietnameseSignInLayouts(P{}, P{}) == SignInLayouts::Unknown);
    CHECK(vietnameseSignInLayouts(P{{"1", "d001042a"}}, P{}) == SignInLayouts::Unknown);
    CHECK(vietnameseSignInLayouts(P{{"1", "0000042a"}}, P{{"0000042a", "us"}}) == SignInLayouts::Unknown);
    CHECK(vietnameseSignInLayouts(P{{"1", "42a"}}, P{}) == SignInLayouts::Unknown);
}

// The session itself as a witness: a keyboard that was in the list while Vietnamese layouts
// were loaded and Windows' own was not does without it.
TEST(langclean_session_windows_layout_goes_when_the_keyboards_were_seen_without_it) {
    const std::string telex = "042A:{C2CB2CF0-AF47-413E-9780-8BC3A3C16068}{5FB02EC5-0A77-4684-B4FA-DEF8A2195628}";
    const std::string other = "042A:{11111111-2222-3333-4444-555555555555}{66666666-7777-8888-9999-AAAAAAAAAAAA}";
    const std::vector<UserLanguage> both = list({kEnUs, {"vi", {telex, kOurs}}});
    std::vector<std::string> seen;
    noteSeenWithoutWindowsLayout(seen, {kEng, kVieOurs, kVieWindows}, both, kOurs);  // already there: says nothing
    CHECK(seen.empty());
    noteSeenWithoutWindowsLayout(seen, {kEng}, both, kOurs);  // no Vietnamese layout at all: says nothing
    CHECK(seen.empty());
    noteSeenWithoutWindowsLayout(seen, {kEng, kVieOurs}, both, kOurs);
    noteSeenWithoutWindowsLayout(seen, {kEng, kVieOurs}, both, kOurs);  // once each, never ours
    CHECK(seen == (std::vector<std::string>{telex}));
    LayoutEvidence ev;
    ev.seenWithout = seen;
    CHECK(judgeWindowsLayout(both, kOurs, ev) == WindowsLayoutVerdict::StraySeen);
    CHECK(strayVietnameseLayouts({kEng, kVieOurs, kVieWindows}, both, kOurs, kOurWord, ev) ==
          (std::vector<uintptr_t>{kVieWindows}));
    // A keyboard added since was not seen: nothing is judged.
    const std::vector<UserLanguage> three = list({kEnUs, {"vi", {telex, other, kOurs}}});
    CHECK(judgeWindowsLayout(three, kOurs, ev) == WindowsLayoutVerdict::NoEvidence);
    CHECK(strayVietnameseLayouts({kEng, kVieOurs, kVieWindows}, three, kOurs, kOurWord, ev).empty());
}

// The debug log: one line per keyboard considered, ids and GUIDs only.
TEST(langclean_listed_keyboards_described_for_the_log) {
    const std::string telex = "042A:{C2CB2CF0-AF47-413E-9780-8BC3A3C16068}{5FB02EC5-0A77-4684-B4FA-DEF8A2195628}";
    LayoutEvidence ev;
    ev.services = {{telex, 0, true, true}};
    const std::vector<std::string> lines =
        describeListedKeyboards(list({kEnUs, {"vi", {telex, kWindowsVietnameseSpec, kOurs}}}), kOurs, ev);
    CHECK_EQ(lines.size(), size_t(2));  // never ours, never another language's
    CHECK(lines[0] == "in the list: " + telex + ", text service, enabled, no substitute reported, not seen without "
                                                "Windows' layout -> does not say what it stands on");
    CHECK(lines[1] == std::string("in the list: 042A:0000042A, layout, not seen without Windows' layout -> stands on "
                                  "042a042a (Windows' own layout)"));
    ev.services = {{telex, 0x04090409, false, true}};
    ev.seenWithout = {telex};
    CHECK(describeListedKeyboards(list({kEnUs, {"vi", {telex, kOurs}}}), kOurs, ev)[0] ==
          "in the list: " + telex + ", text service, NOT enabled, substitute 04090409, seen without Windows' layout -> "
                                    "stands on 0409042a");
    CHECK(describeListedKeyboards(list({kEnUs, {"vi", {telex, kOurs}}}), kOurs, LayoutEvidence())[0] ==
          "in the list: " + telex + ", text service, not reported by Windows, not seen without Windows' layout -> does "
                                    "not say what it stands on");
    CHECK(std::string(verdictForLog(WindowsLayoutVerdict::StraySignIn)).find("stray") == 0);
    CHECK(std::string(verdictForLog(WindowsLayoutVerdict::NoEvidence)).find("left alone") == 0);
}

// Where the windows found on the stray layout go. With VietTelex the only Vietnamese keyboard
// they go back to it, as before; with another one in the list they do so only when VietTelex
// was the keyboard in front before the desktop switched — else the layout is only unloaded.
TEST(langclean_stray_windows_go_back_to_viettelex_only_when_it_was_in_front) {
    CHECK(strayWindowsAreSent(false, false, false));  // VietTelex alone: back to it
    CHECK(!strayWindowsAreSent(false, true, false));  // another keyboard, not known: Windows picks
    CHECK(strayWindowsAreSent(false, true, true));    // ...VietTelex was in front: back to it
    CHECK(strayWindowsAreSent(true, true, false));    // uninstall: to the keyboard used before
    FrontBeforeSwitch f;
    CHECK(!f.vietTelexWasInFront());  // nothing sampled (app start, end of an install)
    f.sample(false, true);            // the desktop switches away: VietTelex in front
    f.sample(true, false);            // ...and comes back: the window is on Windows' layout
    CHECK(f.vietTelexWasInFront());
    f.used();
    CHECK(!f.vietTelexWasInFront());
    f.sample(false, false);  // the other Vietnamese keyboard, or English, was in front
    f.sample(true, false);
    CHECK(!f.vietTelexWasInFront());
    f.sample(false, true);  // a later switch replaces it
    CHECK(f.vietTelexWasInFront());
}

// The welcome's "Gỡ": a Vietnamese keyboard layout that is only loaded in the session.
TEST(langclean_remove_row_unloads_only_vietnamese_layouts) {
    const std::vector<uintptr_t> found = {0x042A042A, 0x04090409, 0, 0x042A042A, 0xF0C1042A};
    CHECK(vietnameseLayoutsToUnload(found) == (std::vector<uintptr_t>{0x042A042A, 0xF0C1042A}));
    CHECK(vietnameseLayoutsToUnload({0x04090409}).empty());
    CHECK(vietnameseLayoutsToUnload({}).empty());
}
