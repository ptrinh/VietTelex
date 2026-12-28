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
    // What an uninstall of 2.0.7 left (vi with only our stale keyboard): still ours.
    CHECK_EQ(languageAddedByUs(list({kEnUs, {"vi", {kOursLower}}}), list({kEnUs, {"vi", {kOurs}}}), kOurs),
             std::string("vi"));
    // An empty leftover language: ours too.
    CHECK_EQ(languageAddedByUs(list({kEnUs, {"vi", {}}}), list({kEnUs, {"vi", {kOurs}}}), kOurs), std::string("vi"));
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
                            kCleanupOverrideCleared};
    unsigned seen = 0;
    for (unsigned b : all) {
        CHECK(b != 0 && (b & (b - 1)) == 0);
        CHECK(!(seen & b));
        seen |= b;
    }
    CHECK(seen < 256);  // a process exit code that fits everywhere
}

// The welcome's "Gỡ": a Vietnamese keyboard layout that is only loaded in the session.
TEST(langclean_remove_row_unloads_only_vietnamese_layouts) {
    const std::vector<uintptr_t> found = {0x042A042A, 0x04090409, 0, 0x042A042A, 0xF0C1042A};
    CHECK(vietnameseLayoutsToUnload(found) == (std::vector<uintptr_t>{0x042A042A, 0xF0C1042A}));
    CHECK(vietnameseLayoutsToUnload({0x04090409}).empty());
    CHECK(vietnameseLayoutsToUnload({}).empty());
}
