// Settings window page plan (core/settings_pages.h, docs/SETTINGS-CLEANUP-SPEC.md) and the
// UI strings it relies on: where every switch lives, dependents hidden under their parent, the
// profile picker still reaching its switches, the §3 labels, and no other input method
// named in any string.
#include <cstdio>
#include <cwchar>
#include <cwctype>
#include <string>
#include <vector>

#include "onboarding.h"
#include "settings.h"
#include "settings_a11y.h"
#include "settings_look.h"
#include "settings_pages.h"
#include "settings_scroll.h"
#include "settings_search.h"
#include "settings_text.h"
#include "startup.h"
#include "strings.h"
#include "test.h"

using namespace vtx;
using namespace vtx::app;

namespace {
using Field = bool Settings::*;

// Every switch the window shows (settings_text.cpp kToggles).
const Field kAllToggles[] = {
    &Settings::simpleTelex,      &Settings::freeMarking,        &Settings::quickTelex,
    &Settings::modernOrthography, &Settings::bracketVowels,     &Settings::autoRestore,
    &Settings::liveSpellCheck,   &Settings::contextualEnglish,  &Settings::collisionPrefersVietnamese,
    &Settings::teencode,         &Settings::reEditWord,         &Settings::autoUpdateCheck,
    &Settings::debugLogging,     &Settings::showTrayIcon,       &Settings::textToolsInMenu,
    &Settings::mathResults,      &Settings::numberChips,        &Settings::typoHints,
    &Settings::toneHints,        &Settings::dateHints,          &Settings::underlineMisspelled,
    &Settings::autoOffFullscreen, &Settings::gameMode,          &Settings::filterSensitive,
    &Settings::learnWords,       &Settings::retroactiveEnglish, &Settings::englishByFrequency,
    &Settings::startEnglish,     &Settings::startHidden,        &Settings::switchSound,
    &Settings::autoCircumflex,   &Settings::consonantShorthand, &Settings::adminAtStartup,
};

PageContext allOpen() {
    PageContext c;
    for (bool& e : c.expanded) e = true;
    return c;
}

std::vector<PageRow> allRows(const Settings& s, const PageContext& c) {
    std::vector<PageRow> out;
    for (int p = 0; p < static_cast<int>(SettingsPage::Count); ++p)
        for (const PageRow& r : settingsPageRows(static_cast<SettingsPage>(p), s, c)) out.push_back(r);
    return out;
}

// Every parent on (and Telex): no dependent row is left out.
Settings allParentsOn() {
    Settings s;
    s.vniMode = false;
    s.autoRestore = s.contextualEnglish = s.showTrayIcon = true;
    return s;
}

bool hasControl(const std::vector<PageRow>& rows, PageControl c) {
    for (const PageRow& r : rows)
        if (r.kind == RowKind::Control && r.id == static_cast<int>(c)) return true;
    return false;
}

const PageRow* rowOf(const std::vector<PageRow>& rows, Field f) {
    for (const PageRow& r : rows)
        if (r.kind == RowKind::Toggle && r.field == f) return &r;
    return nullptr;
}

bool placed(Field f, SettingsPage page, int expander) {
    SettingsPage p = SettingsPage::Count;
    int e = -2;
    return findToggle(f, p, e) && p == page && e == expander;
}
int ex(Expander e) { return static_cast<int>(e); }
}  // namespace

TEST(settings_pages_every_switch_once) {
    const std::vector<PageRow> rows = allRows(allParentsOn(), allOpen());
    for (Field f : kAllToggles) {
        int n = 0;
        for (const PageRow& r : rows)
            if (r.kind == RowKind::Toggle && r.field == f) ++n;
        CHECK_EQ(n, 1);
    }
    int toggles = 0;
    for (const PageRow& r : rows)
        if (r.kind == RowKind::Toggle) ++toggles;
    CHECK_EQ(toggles, static_cast<int>(sizeof(kAllToggles) / sizeof(kAllToggles[0])));
}

// §4 desktop structure: Gõ phím · Gợi ý & công cụ · Gõ tắt · Ứng dụng · Chung.
TEST(settings_pages_structure) {
    // Kiểu gõ → Tuỳ chọn thêm, teencode included (it was on the Chính tả page).
    for (Field f : {&Settings::simpleTelex, &Settings::freeMarking, &Settings::quickTelex, &Settings::consonantShorthand,
                    &Settings::modernOrthography, &Settings::teencode, &Settings::bracketVowels, &Settings::autoCircumflex, &Settings::reEditWord})
        CHECK(placed(f, SettingsPage::Typing, ex(Expander::TypingAdvanced)));
    // Bạn thường gõ thế nào? → Tuỳ chỉnh chi tiết: English detection.
    for (Field f : {&Settings::autoRestore, &Settings::collisionPrefersVietnamese, &Settings::contextualEnglish,
                    &Settings::retroactiveEnglish, &Settings::englishByFrequency})
        CHECK(placed(f, SettingsPage::Typing, ex(Expander::MixedAdvanced)));
    CHECK(placed(&Settings::startEnglish, SettingsPage::Typing, ex(Expander::SwitchAdvanced)));
    CHECK(placed(&Settings::switchSound, SettingsPage::Typing, ex(Expander::SwitchAdvanced)));
    CHECK(placed(&Settings::liveSpellCheck, SettingsPage::Typing, -1));
    CHECK(placed(&Settings::underlineMisspelled, SettingsPage::Typing, ex(Expander::TypingAdvanced)));
    CHECK(placed(&Settings::numberChips, SettingsPage::Suggestions, -1));
    CHECK(placed(&Settings::learnWords, SettingsPage::Suggestions, -1));
    CHECK(placed(&Settings::textToolsInMenu, SettingsPage::Suggestions, ex(Expander::TextTools)));
    CHECK(placed(&Settings::gameMode, SettingsPage::Apps, ex(Expander::Games)));
    CHECK(placed(&Settings::autoOffFullscreen, SettingsPage::Apps, ex(Expander::Games)));
    // #225: "Chạy với quyền Administrator", off by default, at the top level of Chung.
    CHECK(placed(&Settings::adminAtStartup, SettingsPage::General, -1));
    CHECK(!Settings().adminAtStartup);
    CHECK(placed(&Settings::showTrayIcon, SettingsPage::General, -1));
    CHECK(placed(&Settings::startHidden, SettingsPage::General, -1));
    CHECK(placed(&Settings::autoUpdateCheck, SettingsPage::General, -1));
    CHECK(placed(&Settings::debugLogging, SettingsPage::General, -1));

    // Collapsed (the default): the Typing page's top level is short — sections, the method,
    // the profile rows, the switch key, three expanders and the spelling switch.
    const PageContext closed;
    const std::vector<PageRow> top = settingsPageRows(SettingsPage::Typing, Settings(), closed);
    int expanders = 0, toggles = 0;
    for (const PageRow& r : top) {
        if (r.kind == RowKind::Expander) ++expanders;
        if (r.kind == RowKind::Toggle) ++toggles;
        CHECK_EQ(r.indent, 0);
    }
    CHECK_EQ(expanders, 3);
    CHECK_EQ(toggles, 1);
    CHECK(top.size() <= 12);
    // First card: the method, the switch key, the spelling check, the expander — no header.
    CHECK(top[0].kind == RowKind::Control && top[0].id == static_cast<int>(PageControl::InputMethod));
    CHECK(top[1].kind == RowKind::Control && top[1].id == static_cast<int>(PageControl::SwitchHotkey));
    CHECK(top[2].kind == RowKind::Toggle && top[2].field == &Settings::liveSpellCheck);
    CHECK(top[3].kind == RowKind::Expander && top[3].id == ex(Expander::TypingAdvanced));
    CHECK(hasControl(top, PageControl::PerAppWin));
    // The Windows word-prediction setting is a link row, not a switch.
    bool link = false;
    for (const PageRow& r : settingsPageRows(SettingsPage::Suggestions, Settings(), closed))
        if (r.kind == RowKind::Control && r.id == static_cast<int>(PageControl::TextPredictionLink)) link = true;
    CHECK(link);
    // Expanders never nest: every expander row is at page level.
    for (const PageRow& r : allRows(Settings(), allOpen()))
        if (r.kind == RowKind::Expander) CHECK_EQ(r.indent, 0);
}

// The "Bạn thường gõ thế nào?" group: hidden as a whole under VNI (SETTINGS-CLEANUP-SPEC §1).
static const Field kMixedToggles[] = {&Settings::autoRestore, &Settings::collisionPrefersVietnamese,
                               &Settings::contextualEnglish, &Settings::retroactiveEnglish,
                               &Settings::englishByFrequency};
static bool isMixedToggle(Field f) {
    for (Field m : kMixedToggles)
        if (m == f) return true;
    return false;
}

// Telex-only switches under VNI are hidden (they sit in Kiểu gõ → Tuỳ chọn thêm, right under
// the Telex/VNI choice); teencode and bracket vowels work in VNI too and always show.
TEST(settings_pages_vni_hides_telex_only) {
    Settings telex = allParentsOn(), vni = allParentsOn();
    vni.vniMode = true;
    const std::vector<PageRow> a = allRows(telex, allOpen()), b = allRows(vni, allOpen());
    int hidden = 0;
    for (Field f : kAllToggles) {
        if (isMixedToggle(f)) continue;  // the whole group is hidden under VNI (next test)
        CHECK(rowOf(a, f) != nullptr);
        const bool gone = rowOf(b, f) == nullptr;
        if (gone) ++hidden;
        CHECK(gone == isTelexOnly(f));
    }
    CHECK_EQ(hidden, 3);
    CHECK(isTelexOnly(&Settings::simpleTelex) && isTelexOnly(&Settings::freeMarking) &&
          isTelexOnly(&Settings::quickTelex));
    CHECK(!isTelexOnly(&Settings::teencode) && !isTelexOnly(&Settings::bracketVowels));
    CHECK(!isTelexOnly(&Settings::modernOrthography));  // tone placement applies to VNI too
    // Gõ tắt phụ âm works in VNI too (f/j/w at word start, g/h/k after a vowel).
    CHECK(!isTelexOnly(&Settings::consonantShorthand));
    for (Field f : {&Settings::teencode, &Settings::bracketVowels, &Settings::modernOrthography,
                    &Settings::consonantShorthand})
        CHECK(!hiddenByParent(vni, f));
    // Display only: the stored values stay.
    vni.simpleTelex = vni.quickTelex = true;
    (void)allRows(vni, allOpen());
    CHECK(vni.simpleTelex && vni.quickTelex && vni.vniMode);
}

// VNI hides the whole "Bạn thường gõ thế nào?" group (profile rows + its expander) and shows one
// line in its place; "Chuyển Việt/Anh" stays. Switching back to Telex brings it back as it
// was, and the page plan never writes a setting.
TEST(settings_pages_vni_hides_mixed_group) {
    Settings telex, vni;
    vni.vniMode = true;
    vni.autoRestore = true;  // whatever the stored values, nothing of the group shows
    vni.contextualEnglish = true;
    CHECK(!hidesMixedGroup(telex));
    CHECK(hidesMixedGroup(vni));
    for (const PageContext& c : {PageContext(), allOpen()}) {
        const std::vector<PageRow> v = settingsPageRows(SettingsPage::Typing, vni, c);
        const std::vector<PageRow> t = settingsPageRows(SettingsPage::Typing, telex, c);
        auto has = [](const std::vector<PageRow>& rows, RowKind k, int id) {
            for (const PageRow& r : rows)
                if (r.kind == k && r.id == id) return true;
            return false;
        };
        const int note = static_cast<int>(PageControl::MixedVniNote);
        const int profiles = static_cast<int>(PageControl::ProfileRows);
        const int mixedAdv = static_cast<int>(Expander::MixedAdvanced);
        CHECK(has(v, RowKind::Control, note));
        CHECK(!has(v, RowKind::Control, profiles));
        CHECK(!has(v, RowKind::Expander, mixedAdv));
        CHECK(!has(t, RowKind::Control, note));
        CHECK(has(t, RowKind::Control, profiles));
        CHECK(has(t, RowKind::Expander, mixedAdv));
        for (Field f : kMixedToggles) {
            CHECK(rowOf(v, f) == nullptr);
            if (c.isExpanded(Expander::MixedAdvanced)) CHECK(rowOf(t, f) != nullptr);
        }
        // The note sits right under the "Bạn thường gõ thế nào?" header, at page level, and the
        // next row is the "Chuyển Việt/Anh" header with its first row.
        size_t at = v.size();
        for (size_t i = 0; i < v.size(); ++i)
            if (v[i].kind == RowKind::Control && v[i].id == note) at = i;
        CHECK(at > 0 && at + 2 < v.size());
        if (at > 0 && at + 2 < v.size()) {
            CHECK(v[at - 1].kind == RowKind::Section && v[at - 1].id == static_cast<int>(PageSection::Mixed));
            CHECK_EQ(v[at].indent, 0);
            CHECK(v[at + 1].kind == RowKind::Section && v[at + 1].id == static_cast<int>(PageSection::Switch));
            CHECK(v[at + 2].kind == RowKind::Control && v[at + 2].id == static_cast<int>(PageControl::PerAppWin));
        }
        CHECK(rowOf(v, &Settings::startEnglish) != nullptr || !c.isExpanded(Expander::SwitchAdvanced));
    }
    // Stored values untouched by building the page.
    CHECK(vni.autoRestore && vni.contextualEnglish && vni.vniMode);
    // The line itself (both languages, one short caption, no other input method named:
    // covered by the generic string tests below).
    setEnglish(false);
    CHECK(std::wcscmp(tr(S::MixedVniNote), L"Gõ VNI không làm đổi từ tiếng Anh nên không cần chỉnh phần này.") == 0);
    setEnglish(true);
    CHECK(std::wcscmp(tr(S::MixedVniNote), L"VNI leaves English words as typed, so there is nothing to set here.") == 0);
    setEnglish(false);
}

// "Tự sửa từ phía trước" / "Đoán từ trùng theo tần suất": right under "Quyết định theo ngữ
// cảnh", hidden while it is off; "Khi từ vừa Anh vừa Việt" and the frequency guess hidden
// while "Tự khôi phục từ tiếng Anh" is off (§6).
TEST(settings_pages_mixed_dependents_hidden) {
    Settings s = allParentsOn();
    std::vector<PageRow> rows = settingsPageRows(SettingsPage::Typing, s, allOpen());
    size_t parent = rows.size();
    for (size_t i = 0; i < rows.size(); ++i)
        if (rows[i].kind == RowKind::Toggle && rows[i].field == &Settings::contextualEnglish) parent = i;
    CHECK(parent + 2 < rows.size());
    if (parent + 2 < rows.size()) {
        CHECK(rows[parent + 1].field == &Settings::retroactiveEnglish);
        CHECK(rows[parent + 2].field == &Settings::englishByFrequency);
        CHECK(rows[parent + 1].indent > rows[parent].indent);
    }
    // Collision choice sits right under auto-restore.
    for (size_t i = 0; i + 1 < rows.size(); ++i)
        if (rows[i].kind == RowKind::Toggle && rows[i].field == &Settings::autoRestore)
            CHECK(rows[i + 1].field == &Settings::collisionPrefersVietnamese);

    s.contextualEnglish = false;
    rows = settingsPageRows(SettingsPage::Typing, s, allOpen());
    CHECK(rowOf(rows, &Settings::contextualEnglish) != nullptr);
    CHECK(rowOf(rows, &Settings::retroactiveEnglish) == nullptr);
    CHECK(rowOf(rows, &Settings::englishByFrequency) == nullptr);
    CHECK(rowOf(rows, &Settings::collisionPrefersVietnamese) != nullptr);

    s = allParentsOn();
    s.autoRestore = false;
    rows = settingsPageRows(SettingsPage::Typing, s, allOpen());
    CHECK(rowOf(rows, &Settings::autoRestore) != nullptr);
    CHECK(rowOf(rows, &Settings::collisionPrefersVietnamese) == nullptr);
    CHECK(rowOf(rows, &Settings::englishByFrequency) == nullptr);
    CHECK(rowOf(rows, &Settings::contextualEnglish) != nullptr);
    CHECK(rowOf(rows, &Settings::retroactiveEnglish) != nullptr);
    CHECK(!s.autoRestore && s.collisionPrefersVietnamese == Settings().collisionPrefersVietnamese);

    // These parents rebuild the page as soon as they change; plain switches do not.
    CHECK(affectsLayout(&Settings::autoRestore) && affectsLayout(&Settings::contextualEnglish) &&
          affectsLayout(&Settings::showTrayIcon));
    CHECK(!affectsLayout(&Settings::teencode) && !affectsLayout(&Settings::learnWords));
}

// Tray icon off: "Kiểu biểu tượng khay" and the tray menu's "Hiện công cụ văn bản trong menu"
// are hidden (main.cpp builds no tray, so no menu).
TEST(settings_pages_tray_dependents_hidden) {
    Settings on = allParentsOn(), off = allParentsOn();
    off.showTrayIcon = false;
    const std::vector<PageRow> gOn = settingsPageRows(SettingsPage::General, on, allOpen());
    const std::vector<PageRow> gOff = settingsPageRows(SettingsPage::General, off, allOpen());
    CHECK(hasControl(gOn, PageControl::TrayStyle));
    CHECK(!hasControl(gOff, PageControl::TrayStyle));
    CHECK(rowOf(gOff, &Settings::showTrayIcon) != nullptr);
    // Installed: first row of "Kiểu biểu tượng", right under the tray switch. Portable (no
    // keyboard icon): under the switch itself, no expander for a single row.
    PageContext pc = allOpen();
    pc.portable = true;
    const std::vector<PageRow> gPort = settingsPageRows(SettingsPage::General, on, pc);
    for (size_t i = 0; i + 2 < gOn.size(); ++i)
        if (gOn[i].kind == RowKind::Toggle && gOn[i].field == &Settings::showTrayIcon) {
            CHECK(gOn[i + 1].kind == RowKind::Expander && gOn[i + 1].id == ex(Expander::Icons));
            CHECK(gOn[i + 2].kind == RowKind::Control && gOn[i + 2].id == static_cast<int>(PageControl::TrayStyle));
        }
    for (size_t i = 0; i + 1 < gPort.size(); ++i)
        if (gPort[i].kind == RowKind::Toggle && gPort[i].field == &Settings::showTrayIcon)
            CHECK(gPort[i + 1].kind == RowKind::Control && gPort[i + 1].id == static_cast<int>(PageControl::TrayStyle) &&
                  gPort[i + 1].indent == 1);
    CHECK(!hasControl(gPort, PageControl::IconPicker));
    CHECK(rowOf(settingsPageRows(SettingsPage::Suggestions, on, allOpen()), &Settings::textToolsInMenu) != nullptr);
    const std::vector<PageRow> sOff = settingsPageRows(SettingsPage::Suggestions, off, allOpen());
    CHECK(rowOf(sOff, &Settings::textToolsInMenu) == nullptr);
    CHECK(hasControl(sOff, PageControl::AddTonesHotkey));  // the hotkey works without the tray
    // Default (tray off since 1.0.5): hidden.
    CHECK(hiddenByParent(Settings(), &Settings::textToolsInMenu));
}

// The one-time upgrade card: hidden under VNI (its "Xem" points at the hidden group), back
// after switching to Telex — the page plan never clears the flag.
TEST(settings_pages_mixed_card_follows_vni) {
    Settings telex, vni;
    vni.vniMode = true;
    PageContext c;
    c.mixedCardPending = true;
    CHECK(showsMixedCard(telex, c));
    CHECK(!showsMixedCard(vni, c));
    CHECK(hasControl(settingsPageRows(SettingsPage::Typing, telex, c), PageControl::MixedCard));
    CHECK(!hasControl(settingsPageRows(SettingsPage::Typing, vni, c), PageControl::MixedCard));
    CHECK(c.mixedCardPending);
    c.mixedCardPending = false;
    CHECK(!showsMixedCard(telex, c));
}

// Portable (keyboard hook, no TIP): every switch that only the TIP makes work is hidden,
// the "Gợi ý cạnh con trỏ" group as a whole (one line instead), the installed build shows
// everything as before. Display only: no value changes.
TEST(settings_pages_portable_hides_tip_only_rows) {
    const Field kTipOnly[] = {&Settings::retroactiveEnglish, &Settings::englishByFrequency,
                              &Settings::underlineMisspelled, &Settings::mathResults,
                              &Settings::numberChips,        &Settings::typoHints,
                              &Settings::toneHints,          &Settings::dateHints,
                              &Settings::filterSensitive,    &Settings::learnWords};
    auto tipOnly = [&](Field f) {
        for (Field t : kTipOnly)
            if (t == f) return true;
        return false;
    };
    PageContext installed = allOpen(), portable = allOpen();
    portable.portable = true;
    const Settings s = allParentsOn();
    const std::vector<PageRow> a = allRows(s, installed), b = allRows(s, portable);
    for (Field f : kAllToggles) {
        CHECK(rowOf(a, f) != nullptr);
        CHECK((rowOf(b, f) == nullptr) == tipOnly(f));
        CHECK(hiddenInPortable(f) == tipOnly(f));
    }
    // "Sửa dấu từ đã gõ" works in portable (⌫ back into the word, hook_reopen.h): it stays.
    CHECK(rowOf(b, &Settings::reEditWord) != nullptr);
    // Their groups keep the switches that do work: Quyết định theo ngữ cảnh, Chính tả.
    CHECK(rowOf(b, &Settings::contextualEnglish) != nullptr);
    CHECK(rowOf(b, &Settings::liveSpellCheck) != nullptr);

    // Gợi ý & công cụ: the hints group is gone (header, learned-words reset, Windows' prediction
    // link), one note line stands in, Công cụ văn bản stays.
    for (const PageContext& base : {PageContext(), allOpen()}) {
        PageContext pc = base, ic = base;
        pc.portable = true;
        const std::vector<PageRow> p = settingsPageRows(SettingsPage::Suggestions, s, pc);
        const std::vector<PageRow> i = settingsPageRows(SettingsPage::Suggestions, s, ic);
        bool pHints = false, iHints = false;
        for (const PageRow& r : p)
            if (r.kind == RowKind::Section && r.id == static_cast<int>(PageSection::Hints)) pHints = true;
        for (const PageRow& r : i)
            if (r.kind == RowKind::Section && r.id == static_cast<int>(PageSection::Hints)) iHints = true;
        CHECK(!pHints && iHints);
        CHECK(hasControl(p, PageControl::PortableHintsNote));
        CHECK(!hasControl(i, PageControl::PortableHintsNote));
        CHECK(!hasControl(p, PageControl::ClearLearned) && hasControl(i, PageControl::ClearLearned));
        CHECK(!hasControl(p, PageControl::TextPredictionLink) && hasControl(i, PageControl::TextPredictionLink));
        CHECK(!p.empty() && p.front().kind == RowKind::Control &&
              p.front().id == static_cast<int>(PageControl::PortableHintsNote) && p.front().indent == 0);
        bool tools = false;
        for (const PageRow& r : p)
            if (r.kind == RowKind::Expander && r.id == static_cast<int>(Expander::TextTools)) tools = true;
        CHECK(tools);
        if (base.isExpanded(Expander::TextTools)) {
            CHECK(hasControl(p, PageControl::AddTonesHotkey));
            CHECK(rowOf(p, &Settings::textToolsInMenu) != nullptr);
        }
    }
    // Where a switch lives is unchanged (findToggle uses the installed plan).
    for (Field f : kTipOnly) {
        SettingsPage pg = SettingsPage::Count;
        int e = -2;
        CHECK(findToggle(f, pg, e));
    }
    // The note line and the portable caption of "Sửa dấu từ đã gõ", both languages.
    setEnglish(false);
    CHECK(std::wcscmp(tr(S::PortableHintsNote), L"Bản portable không có gợi ý từ — dùng bản cài để có gợi ý.") == 0);
    CHECK(std::wcsstr(tr(S::ReEditWordPortableDesc), L"toán") != nullptr);
    setEnglish(true);
    CHECK(std::wcscmp(tr(S::PortableHintsNote),
                      L"The portable version has no suggestions — use the installed version for them.") == 0);
    CHECK(std::wcsstr(tr(S::ReEditWordPortableDesc), L"Backspace") != nullptr);
    setEnglish(false);
}

// (a) The profile picker writes the same keys as before, and each one is on the page that
// holds the picker.
TEST(settings_pages_profile_switches_reachable) {
    for (Field f : profileFields()) {
        SettingsPage p = SettingsPage::Count;
        int e = -2;
        CHECK(findToggle(f, p, e));
        CHECK(p == SettingsPage::Typing);
    }
    Settings s;
    applyProfile(s, TypingProfile::En);
    CHECK(s.startEnglish && s.contextualEnglish && s.englishByFrequency);
    applyProfile(s, TypingProfile::Vi);
    CHECK(!s.startEnglish);
    // The page plan never writes settings.
    Settings before;
    (void)allRows(before, allOpen());
    TypingProfile m = TypingProfile::En;
    CHECK(matchProfile(before, "", m) && m == TypingProfile::Vi);
}

// (d) §3 labels (vi) and the new page/group names.
TEST(settings_strings_labels) {
    setEnglish(false);
    CHECK(std::wcscmp(tr(S::FreeMarking), L"Bỏ dấu tự do") == 0);
    CHECK(std::wcscmp(tr(S::ModernOrthography), L"Bỏ dấu kiểu mới (oà, uý)") == 0);
    CHECK(std::wcscmp(tr(S::ReEditWord), L"Sửa dấu từ đã gõ") == 0);
    CHECK(std::wcscmp(tr(S::NumberChips), L"Gợi ý số tiền") == 0);
    CHECK(std::wcscmp(tr(S::AutoRestore), L"Tự khôi phục từ tiếng Anh") == 0);
    CHECK(std::wcsstr(tr(S::AutoRestoreDesc), L"google, github") != nullptr);
    CHECK(std::wcscmp(tr(S::ProfileTitle), L"Bạn thường gõ thế nào?") == 0);
    CHECK(std::wcscmp(tr(S::SecSwitch), L"Chuyển Việt/Anh") == 0);
    CHECK(std::wcscmp(tr(S::MoreOptions), L"Tuỳ chọn thêm") == 0);
    CHECK(std::wcscmp(tr(S::MenuAutostart), L"Khởi động cùng Windows") == 0);
    CHECK(std::wcscmp(tr(S::AdminAtStartup), L"Chạy với quyền Administrator") == 0);
    CHECK(std::wcsstr(tr(S::ElevatedNoticeTurnOn), L"Cài đặt → Chung") != nullptr);
    CHECK(std::wcsstr(tr(S::RaiseAdminFailed), L"Cài đặt → Chung") != nullptr);
    CHECK(std::wcsstr(tr(S::CollisionPrefersViDesc), L"lisst → list") != nullptr);
    CHECK(std::wcscmp(tr(S::TabTyping), L"Gõ phím") == 0);
    CHECK(std::wcscmp(tr(S::TabSpelling), L"Gợi ý & công cụ") == 0);
    CHECK(std::wcscmp(tr(S::TabShortcuts), L"Gõ tắt") == 0);
    CHECK(std::wcscmp(tr(S::TabApps), L"Ứng dụng") == 0);
    CHECK(std::wcscmp(tr(S::TabAbout), L"Chung") == 0);
    CHECK(std::wcsstr(tr(S::ProfileIntro), L"Cài đặt → Gõ phím") != nullptr);
    CHECK(std::wcsstr(tr(S::MixedCardDesc), tr(S::ProfileTitle)) != nullptr);
    CHECK(std::wcsstr(tr(S::MixedCardDesc), tr(S::MixedAdvanced)) != nullptr);
    setEnglish(true);
    CHECK(std::wcsstr(tr(S::MixedCardDesc), tr(S::ProfileTitle)) != nullptr);
    setEnglish(false);
}

// (c) No string names another Vietnamese input method (names stored ROT13 so this file
// does not spell them either).
TEST(settings_strings_no_other_input_method_names) {
    const char* const kRot13[] = {"havxrl", "bcraxrl", "rixrl", "ivrgxrl", "tbgvrativrg", "ynonaxrl", "onzobb", "kxrl"};
    std::vector<std::wstring> names;
    for (const char* r : kRot13) {
        std::wstring n;
        for (const char* c = r; *c; ++c) n.push_back(static_cast<wchar_t>((*c - 'a' + 13) % 26 + 'a'));
        names.push_back(n);
    }
    for (int en = 0; en < 2; ++en) {
        setEnglish(en != 0);
        for (int i = 0; i < static_cast<int>(S::Count); ++i) {
            std::wstring s;
            for (const wchar_t* p = tr(static_cast<S>(i)); *p; ++p)
                s.push_back(*p < 128 ? static_cast<wchar_t>(std::towlower(*p)) : *p);  // ASCII case-fold
            for (const std::wstring& n : names)
                if (s.find(n) != std::wstring::npos) {
                    std::printf("  string %d (%s) names another input method\n", i, en ? "en" : "vi");
                    CHECK(false);
                }
        }
    }
    setEnglish(false);
}

// Every caption the settings window shows is ONE short line (maintainer 06/11/2026: "too wordy,
// cramped"): <= 95 characters in both languages, same limit as macOS SettingsCleanupTests.
TEST(settings_captions_are_short) {
    const S kCaptions[] = {
        S::InputMethodTelexDesc, S::InputMethodVniDesc, S::StartupPortableDesc, S::StartupOffInWindows, S::StartupDesc, S::SimpleTelexDesc, S::FreeMarkingDesc, S::QuickTelexDesc,
        S::ModernOrthographyDesc, S::BracketVowelsDesc, S::AutoRestoreDesc, S::LiveSpellCheckDesc,
        S::ContextualEnglishDesc, S::CollisionPrefersViDesc, S::TeencodeDesc, S::ReEditWordDesc,
        S::SwitchHotkeyDesc, S::MenuIconDesc, S::ShowTrayDesc, S::UiLanguageDesc, S::AutoUpdateCheckDesc,
        S::DebugLoggingDesc, S::CheckNowDesc, S::UninstallDesc, S::ShortcutsDesc, S::AppsDesc,
        S::HotkeyNoteWinPerApp, S::HotkeyNoteWinGlobal, S::HotkeyNoteWinUnknown,
        S::PerAppWinOn, S::PerAppWinOff, S::PerAppWinUnknown,
        S::TextToolsInMenuDesc, S::AddTonesHotkeyDesc, S::TextToolsSummary,
        S::MathResultsDesc, S::NumberChipsDesc, S::TypoHintsDesc, S::ToneHintsDesc, S::DateHintsDesc,
        S::FilterSensitiveDesc, S::UnderlineMisspelledDesc, S::AutoOffFullscreenDesc, S::GameModeDesc,
        S::GameModeHotkeyDesc, S::SwitchIndicatorDesc, S::HookTypingDesc, S::ConflictDesc, S::WinHotkeyDesc,
        S::DefaultInputDesc, S::TextToolsNoTray, S::LearnWordsDesc, S::ClearLearnedDesc, S::TrayStyleDesc,
        S::RetroEnglishDesc, S::EnglishByFrequencyDesc, S::StartEnglishDesc, S::StartHiddenDesc, S::SwitchSoundDesc, S::AutoCircumflexDesc, S::ConsonantShorthandDesc, S::MixedCardDesc,
        S::ProfileCustomDesc, S::ProfileViEx, S::ProfileMixedEx, S::ProfileEnEx,
        S::TypingAdvancedSummary, S::MixedAdvancedSummary, S::SwitchAdvancedSummary, S::GamesSummary,
        S::IconStylesSummary, S::MixedVniNote, S::PortableHintsNote, S::ReEditWordPortableDesc,
        S::ModeComposition, S::ModeInPlace, S::ModeHook, S::ModeOff, S::ModeDirect,
        S::EncodingUnicodeDesc, S::EncodingTcvn3Desc,
        S::ConvertSummary, S::ConvertToTcvn3Desc, S::ConvertFromTcvn3Desc, S::ConvertVniDesc, S::ConvertRunDesc,
        S::ConvertHotkeyDesc, S::ConvertToUnicodeDesc, S::ConvertFromAutoDesc, S::ConvertAutoToUnicodeDesc,
    };
    for (int en = 0; en < 2; ++en) {
        setEnglish(en != 0);
        for (S id : kCaptions) {
            const size_t n = std::wcslen(tr(id));
            if (n > 95) {
                std::printf("  caption %d (%s) is %zu chars\n", static_cast<int>(id), en ? "en" : "vi", n);
                CHECK(false);
            }
        }
        // The text-prediction row joins the state and its caption.
        CHECK(textPredictionDesc(true).size() <= 95);
        CHECK(textPredictionDesc(false).size() <= 95);
    }
    setEnglish(false);
    // Per-app mode names describe the symptom, not the mechanism (same spirit as Linux/macOS).
    for (S id : {S::ModeComposition, S::ModeInPlace, S::ModeHook, S::ModeDirect})
        for (const wchar_t* jargon : {L"Composition", L"hook", L"Dự phòng"}) CHECK(std::wcsstr(tr(id), jargon) == nullptr);
}

// 2026-12 report: Page Down / Page Up did nothing in the Settings window (Chung, after a click
// on an empty area). core/settings_scroll.h: the keys a Windows settings page scrolls with,
// never taken from a control that uses them.
TEST(settings_scroll_page_keys_scroll_the_page) {
    const int view = 600, content = 2000, line = 40;
    // No control focused (the window after a click on an empty area) or a switch / button.
    for (ScrollFocus f : {ScrollFocus::None, ScrollFocus::Button}) {
        CHECK_EQ(keyScroll(ScrollKey::PageDown, false, false, f, 0, view, content, line), 560);
        CHECK_EQ(keyScroll(ScrollKey::PageDown, false, false, f, 560, view, content, line), 1120);
        CHECK_EQ(keyScroll(ScrollKey::PageDown, false, false, f, 1300, view, content, line), 1400);  // bottom
        CHECK_EQ(keyScroll(ScrollKey::PageUp, false, false, f, 1400, view, content, line), 840);
        CHECK_EQ(keyScroll(ScrollKey::PageUp, false, false, f, 100, view, content, line), 0);  // top
        CHECK_EQ(keyScroll(ScrollKey::Home, false, false, f, 900, view, content, line), 0);
        CHECK_EQ(keyScroll(ScrollKey::End, false, false, f, 0, view, content, line), 1400);
        CHECK_EQ(keyScroll(ScrollKey::Home, true, false, f, 900, view, content, line), 0);  // Ctrl+Home
        CHECK_EQ(keyScroll(ScrollKey::End, true, false, f, 0, view, content, line), 1400);
    }
    // Arrows scroll a line only with no control focused; on a switch / button they keep their
    // dialog meaning (the focus moves, then revealScroll brings the control into view).
    CHECK_EQ(keyScroll(ScrollKey::Down, false, false, ScrollFocus::None, 0, view, content, line), 40);
    CHECK_EQ(keyScroll(ScrollKey::Up, false, false, ScrollFocus::None, 40, view, content, line), 0);
    CHECK_EQ(keyScroll(ScrollKey::Up, false, false, ScrollFocus::None, 0, view, content, line), 0);
    CHECK_EQ(keyScroll(ScrollKey::Down, false, false, ScrollFocus::Button, 0, view, content, line), kNoScroll);
    CHECK_EQ(keyScroll(ScrollKey::Up, false, false, ScrollFocus::Button, 80, view, content, line), kNoScroll);
    // A page shorter than the window: nothing to scroll, the key is still the page's.
    CHECK_EQ(keyScroll(ScrollKey::PageDown, false, false, ScrollFocus::None, 0, view, 400, line), 0);
}

TEST(settings_scroll_never_steals_keys_from_a_control_that_uses_them) {
    // Edit box, combo box (open or closed), list view / list box: all their keys.
    for (ScrollKey k : {ScrollKey::PageUp, ScrollKey::PageDown, ScrollKey::Home, ScrollKey::End, ScrollKey::Up,
                        ScrollKey::Down})
        for (int ctrl = 0; ctrl < 2; ++ctrl)
            CHECK_EQ(keyScroll(k, ctrl != 0, false, ScrollFocus::Owner, 300, 600, 2000, 40), kNoScroll);
    // Shift / Alt with them (selection, system keys), Ctrl+PgUp/PgDn and Ctrl+arrows: not ours.
    CHECK_EQ(keyScroll(ScrollKey::PageDown, false, true, ScrollFocus::None, 0, 600, 2000, 40), kNoScroll);
    CHECK_EQ(keyScroll(ScrollKey::End, false, true, ScrollFocus::Button, 0, 600, 2000, 40), kNoScroll);
    CHECK_EQ(keyScroll(ScrollKey::PageDown, true, false, ScrollFocus::None, 0, 600, 2000, 40), kNoScroll);
    CHECK_EQ(keyScroll(ScrollKey::Down, true, false, ScrollFocus::None, 0, 600, 2000, 40), kNoScroll);
    CHECK_EQ(keyScroll(ScrollKey::Other, false, false, ScrollFocus::None, 0, 600, 2000, 40), kNoScroll);
}

// #225: the wheel over a closed drop-down changed it (Telex -> VNI, Ctrl+Shift -> Win+Space).
TEST(settings_wheel_never_changes_a_closed_combo) {
    CHECK(comboWheelTarget(false) == WheelTarget::Page);
    CHECK(comboWheelTarget(true) == WheelTarget::List);
}

TEST(settings_scroll_tab_to_an_off_screen_control_reveals_it) {
    const int view = 600, content = 2000, margin = 8;
    // Already in view: no move.
    CHECK_EQ(revealScroll(100, 160, 0, view, content, margin), 0);
    CHECK_EQ(revealScroll(500, 560, 0, view, content, margin), 0);
    // Below the view (Tab forward): the smallest move that shows it with the margin.
    CHECK_EQ(revealScroll(900, 960, 0, view, content, margin), 368);
    CHECK_EQ(revealScroll(590, 650, 0, view, content, margin), 58);
    // Above the view (Shift+Tab, or Tab wrapping to the first control): its top.
    CHECK_EQ(revealScroll(20, 80, 700, view, content, margin), 12);
    CHECK_EQ(revealScroll(4, 60, 700, view, content, margin), 0);
    // Near the end of the page: never past the bottom.
    CHECK_EQ(revealScroll(1960, 1996, 0, view, content, margin), 1400);
    // Taller than the view (a table): its top.
    CHECK_EQ(revealScroll(300, 1200, 0, view, content, margin), 292);
    CHECK_EQ(revealScroll(300, 1200, 500, view, content, margin), 292);
}

// ---------------------------------------------------------------- accessibility
// core/settings_a11y.h: what a screen reader is told about everything the window draws.
// (The window paints itself: without this Narrator reads nothing but the title bar.)

namespace {
// Every page in every state that adds or removes rows: installed / portable, Telex / VNI,
// with and without the cards that only show sometimes, every parent switch on and off.
std::vector<PageRow> everyRowEverShown() {
    std::vector<PageRow> out;
    for (int mask = 0; mask < 64; ++mask) {
        PageContext c = allOpen();
        c.portable = (mask & 1) != 0;
        c.conflicts = c.mixedCardPending = c.offerDefaultInput = (mask & 2) != 0;
        Settings s;
        s.vniMode = (mask & 4) != 0;
        s.autoRestore = s.contextualEnglish = (mask & 8) != 0;
        s.showTrayIcon = (mask & 16) != 0;
        s.gameMode = s.learnWords = (mask & 32) != 0;
        for (const PageRow& r : allRows(s, c)) out.push_back(r);
    }
    return out;
}
}  // namespace

// The test that fails when someone adds a control to the page plan (a new PageControl, a
// new RowKind) without saying what it is for a screen reader.
TEST(a11y_every_row_of_every_page_has_an_element) {
    const std::vector<PageRow> rows = everyRowEverShown();
    CHECK(rows.size() > 500);
    bool seen[static_cast<int>(Element::Count)] = {};
    for (const PageRow& r : rows) {
        const Element e = elementOf(r);
        CHECK(e != Element::Count);
        if (e == Element::Count) {
            std::printf("  no accessibility mapping: row kind %d id %d\n", static_cast<int>(r.kind), r.id);
            continue;
        }
        seen[static_cast<int>(e)] = true;
        CHECK(traitsOf(e).role != A11yRole::None);
    }
    // The plan reaches every kind of card.
    for (Element e : {Element::SectionTitle, Element::Caption, Element::Toggle, Element::Combo, Element::ActionButton,
                      Element::LinkButton, Element::ProfileRow, Element::Expander, Element::IconTile, Element::Table,
                      Element::Segment})
        CHECK(seen[static_cast<int>(e)]);
    // Spot checks: the kind matters, not only "something".
    CHECK(elementOf(RowKind::Toggle, 0) == Element::Toggle);
    CHECK(elementOf(RowKind::Expander, static_cast<int>(Expander::Games)) == Element::Expander);
    CHECK(elementOf(RowKind::Control, static_cast<int>(PageControl::InputMethod)) == Element::Segment);
    CHECK(elementOf(RowKind::Control, static_cast<int>(PageControl::StartWithWindows)) == Element::Toggle);
    CHECK(elementOf(RowKind::Control, static_cast<int>(PageControl::PerAppWin)) == Element::Toggle);
    CHECK(elementOf(RowKind::Control, static_cast<int>(PageControl::Uninstall)) == Element::ActionButton);
    CHECK(elementOf(RowKind::Control, static_cast<int>(PageControl::ProfileRows)) == Element::ProfileRow);
    CHECK(elementOf(RowKind::Control, static_cast<int>(PageControl::IconPicker)) == Element::IconTile);
    CHECK(elementOf(RowKind::Control, static_cast<int>(PageControl::ShortcutTable)) == Element::Table);
    CHECK(elementOf(RowKind::Control, static_cast<int>(PageControl::TextPredictionLink)) == Element::LinkButton);
    CHECK(elementOf(RowKind::Control, static_cast<int>(PageControl::Encoding)) == Element::Combo);
    // An id the plan does not know: no mapping (the check above would catch it in a page).
    CHECK(elementOf(RowKind::Control, 9999) == Element::Count);
}

// Every kind of element: a role, and — when the user can act on it — keyboard focus and a
// way to act that a screen reader can call.
TEST(a11y_every_element_has_a_role_and_every_control_can_be_operated) {
    for (int i = 0; i < static_cast<int>(Element::Count); ++i) {
        const Element e = static_cast<Element>(i);
        const A11yTraits t = traitsOf(e);
        CHECK(t.role != A11yRole::None);
        CHECK(uiaControlType(t.role) != 0);
        const bool text = t.role == A11yRole::Text || t.role == A11yRole::Heading;
        CHECK_EQ(isInteractive(e), !text);
        if (text) {
            CHECK(!t.focusable && !t.invoke && !t.toggle && !t.expand && !t.select && !t.native);
            continue;
        }
        CHECK(t.focusable);
        // Operable: our own action, or Windows' own provider for the native control.
        CHECK(t.invoke || t.toggle || t.select || t.native);
        if (t.native) CHECK(!t.invoke && !t.toggle && !t.expand && !t.select);  // one provider, not two
    }
    CHECK(traitsOf(Element::Count).role == A11yRole::None);
    // Roles, as UI Automation control types.
    CHECK_EQ(uiaControlType(traitsOf(Element::Toggle).role), uia::kButton);  // + Toggle pattern = a switch
    CHECK(traitsOf(Element::Toggle).toggle && !traitsOf(Element::Toggle).invoke);
    CHECK_EQ(uiaControlType(traitsOf(Element::ActionButton).role), uia::kButton);
    CHECK(traitsOf(Element::ActionButton).invoke);
    CHECK_EQ(uiaControlType(traitsOf(Element::TableButton).role), uia::kButton);
    CHECK_EQ(uiaControlType(traitsOf(Element::Expander).role), uia::kButton);
    CHECK(traitsOf(Element::Expander).expand && traitsOf(Element::Expander).invoke);
    CHECK_EQ(uiaControlType(traitsOf(Element::LinkButton).role), uia::kHyperlink);
    CHECK_EQ(uiaControlType(traitsOf(Element::NavItem).role), uia::kTabItem);
    CHECK(traitsOf(Element::NavItem).select);
    CHECK_EQ(uiaControlType(traitsOf(Element::ProfileRow).role), uia::kRadioButton);
    CHECK_EQ(uiaControlType(traitsOf(Element::IconTile).role), uia::kRadioButton);
    CHECK_EQ(uiaControlType(traitsOf(Element::Segment).role), uia::kRadioButton);
    CHECK(traitsOf(Element::Segment).select);
    CHECK_EQ(uiaControlType(traitsOf(Element::SearchResult).role), uia::kButton);
    CHECK(traitsOf(Element::IconTile).select);
    CHECK_EQ(uiaControlType(traitsOf(Element::Combo).role), uia::kComboBox);
    // The numbers Windows defines (UIAutomationClient.h), checked against a live tree: a wrong
    // one is silently ignored there (headings were plain text with 50001).
    CHECK_EQ(uia::kHeadingLevelNone + 1, 80051);
    CHECK_EQ(uia::kButton, 50000);
    CHECK_EQ(uia::kTabItem, 50019);
    CHECK_EQ(uia::kRadioButton, 50013);
    CHECK_EQ(uia::kHyperlink, 50005);
    CHECK_EQ(uia::kText, 50020);
    CHECK_EQ(uiaControlType(traitsOf(Element::Table).role), uia::kList);
    CHECK_EQ(uiaControlType(traitsOf(Element::TextField).role), uia::kEdit);
    CHECK_EQ(uiaControlType(traitsOf(Element::Caption).role), uia::kText);
    CHECK_EQ(uiaControlType(traitsOf(Element::PageTitle).role), uia::kText);
}

TEST(a11y_names_start_with_what_is_drawn_and_are_never_empty) {
    // A switch / combo: the card title. The caption is the help text.
    A11yNode n = makeA11yNode(Element::Toggle, tr(S::SimpleTelex), L"", tr(S::SimpleTelexDesc), A11yState());
    CHECK(n.name == tr(S::SimpleTelex));
    CHECK(n.help == tr(S::SimpleTelexDesc));
    // A button whose caption says little ("Xoá…", "Mở cài đặt"): caption first (what
    // is on screen), then the card it belongs to — never the caption alone.
    n = makeA11yNode(Element::ActionButton, tr(S::ClearLearned), tr(S::ClearLearnedButton), tr(S::ClearLearnedDesc),
                     A11yState());
    CHECK(n.name.find(tr(S::ClearLearnedButton)) == 0);
    CHECK(n.name.find(tr(S::ClearLearned)) != std::wstring::npos);
    CHECK(n.name != tr(S::ClearLearnedButton));
    // The same text on the button and the card: said once.
    CHECK(a11yName(L"Kiểm tra", L"Kiểm tra") == L"Kiểm tra");
    CHECK(a11yName(L"", L"Thêm") == L"Thêm");
    CHECK(a11yName(L"Gõ phím", L"") == L"Gõ phím");
    // Every title the window uses for the fixed parts is a non-empty string, in both languages.
    const S titles[] = {S::TabTyping,   S::TabSpelling,  S::TabShortcuts, S::TabApps,     S::TabAbout,  S::SecStartup,
                        S::ProfileTitle,    S::SecSwitch,    S::SecSupport,  S::SecShortcuts, S::SecApps,  S::MenuAutostart,
                        S::IconStyles, S::MixedAdvanced, S::MoreOptions,  S::SecTextTools, S::SecGames, S::SecAppearance,
                        S::InputMethod, S::SwitchHotkey, S::SwitchIndicator, S::HookTyping, S::AddTonesHotkey, S::GameModeHotkey,
                        S::UiLanguage,  S::TrayStyle,    S::MenuIcon,     S::ProfileVi,   S::ProfileMixed, S::ProfileEn,
                        S::ProfileCustom, S::Telex, S::Vni, S::IconVt,      S::IconStar,  S::IconFlag,
                        S::IconLogo,    S::IconVi,       S::LinkGuide,  S::LinkSource,  S::LinkReport,  S::LinkLearn, S::ShortcutKey,
                        S::ShortcutValue, S::AppExe,     S::AppModeLabel, S::Add,         S::Remove,    S::Import,
                        S::Export,      S::CheckNow,     S::SearchHint,  S::Uninstall,   S::UninstallButton,
                        S::ClearLearned, S::ClearLearnedButton, S::TextPrediction, S::TextPredictionButton,
                        S::PerAppWin,   S::AdminAtStartup, S::SearchTitle, S::DefaultInputTitle,
                        S::DefaultInputButton, S::ConflictTitle, S::ConflictButton, S::MixedCardTitle,
                        S::MixedCardButton, S::A11ySwitch, S::On, S::Off};
    for (int en = 0; en < 2; ++en) {
        setEnglish(en != 0);
        for (S t : titles) {
            CHECK(tr(t)[0] != 0);
            for (Element e : {Element::Toggle, Element::ActionButton, Element::NavItem})
                CHECK(!makeA11yNode(e, tr(t), L"", L"", A11yState()).name.empty());
        }
    }
    setEnglish(false);
}

TEST(a11y_state_follows_the_model) {
    A11yState on;
    on.on = true;
    CHECK(makeA11yNode(Element::Toggle, L"t", L"", L"", on).state.on);
    CHECK(!makeA11yNode(Element::Toggle, L"t", L"", L"", A11yState()).state.on);
    A11yState open;
    open.expanded = true;
    CHECK(makeA11yNode(Element::Expander, L"t", L"", L"", open).state.expanded);
    CHECK(!makeA11yNode(Element::Expander, L"t", L"", L"", A11yState()).state.expanded);
    A11yState sel;
    sel.selected = true;
    sel.position = 2;
    sel.setSize = 5;
    for (Element e : {Element::NavItem, Element::ProfileRow, Element::IconTile, Element::Segment}) {
        const A11yNode n = makeA11yNode(e, L"t", L"", L"", sel);
        CHECK(n.state.selected);
        CHECK_EQ(n.state.position, 2);
        CHECK_EQ(n.state.setSize, 5);
        CHECK(!makeA11yNode(e, L"t", L"", L"", A11yState()).state.selected);
    }
    A11yState off;
    off.enabled = false;
    CHECK(!makeA11yNode(Element::Toggle, L"t", L"", L"", off).state.enabled);
    CHECK(makeA11yNode(Element::Toggle, L"t", L"", L"", A11yState()).state.enabled);
    // State that is not the role's is never reported (a button is not "on", a switch is not
    // "selected", a text is nothing).
    A11yState all;
    all.on = all.expanded = all.selected = true;
    all.position = 1;
    all.setSize = 3;
    A11yNode n = makeA11yNode(Element::ActionButton, L"t", L"", L"", all);
    CHECK(!n.state.on && !n.state.expanded && !n.state.selected && n.state.position == 0);
    n = makeA11yNode(Element::Toggle, L"t", L"", L"", all);
    CHECK(n.state.on && !n.state.expanded && !n.state.selected);
    n = makeA11yNode(Element::Caption, L"t", L"", L"", all);
    CHECK(!n.state.on && !n.state.expanded && !n.state.selected);
    // Headings: the page title above the sections.
    CHECK_EQ(makeA11yNode(Element::PageTitle, L"t", L"", L"", A11yState()).headingLevel, 1);
    CHECK_EQ(makeA11yNode(Element::SectionTitle, L"t", L"", L"", A11yState()).headingLevel, 2);
    CHECK_EQ(makeA11yNode(Element::Caption, L"t", L"", L"", A11yState()).headingLevel, 0);
    CHECK_EQ(makeA11yNode(Element::Toggle, L"t", L"", L"", A11yState()).headingLevel, 0);
}

// ---------------------------------------------------------------- contrast themes
// core/settings_look.h: with a Windows contrast theme on, only the user's system colours,
// in the pairs Windows defines.
TEST(high_contrast_uses_only_system_colours_in_their_pairs) {
    // "Night sky"-like and "Desert"-like themes, and one with made-up distinct values.
    const SystemColors themes[] = {
        {0x000000, 0xFFFFFF, 0xFFD6D7, 0x000000, 0x000000, 0x00FFFF, 0x8FA6A6, 0xFAFA75},
        {0xDCF5FF, 0x16143D, 0x413090, 0xDCF5FF, 0xDCF5FF, 0x16143D, 0x5E5E67, 0x6A1F1F},
        {0x010101, 0x020202, 0x030303, 0x040404, 0x050505, 0x060606, 0x070707, 0x080808},
    };
    for (const SystemColors& s : themes) {
        const SettingsColors c = highContrastColors(s);
        // Surfaces and their text: COLOR_WINDOW / COLOR_WINDOWTEXT.
        CHECK_EQ(c.bg, s.window);
        CHECK_EQ(c.card, s.window);
        CHECK_EQ(c.ctrlBg, s.window);
        CHECK_EQ(c.text, s.windowText);
        CHECK_EQ(c.subtext, s.windowText);  // captions are not dimmed
        // Cards are told apart from the page by a border in the text colour.
        CHECK_EQ(c.cardBorder, s.windowText);
        CHECK(c.cardBorder != c.card);
        // On / selected / primary: COLOR_HIGHLIGHT with COLOR_HIGHLIGHTTEXT on it.
        CHECK_EQ(c.accent, s.highlight);
        CHECK_EQ(c.accentText, s.highlightText);
        CHECK_EQ(c.navSelected, s.highlight);
        CHECK_EQ(c.navSelectedText, s.highlightText);
        // An off switch: outline and knob in the text colour on the window colour.
        CHECK_EQ(c.toggleOffBorder, s.windowText);
        // Push buttons: COLOR_BTNFACE / COLOR_BTNTEXT, the danger button too (no red).
        CHECK_EQ(c.btnBg, s.btnFace);
        CHECK_EQ(c.btnText, s.btnText);
        CHECK_EQ(c.ctrlBorder, s.btnText);
        CHECK_EQ(c.danger, s.btnFace);
        CHECK_EQ(c.dangerText, s.btnText);
        // Links, disabled, focus.
        CHECK_EQ(c.link, s.hotlight);
        CHECK_EQ(c.disabledText, s.grayText);
        CHECK_EQ(c.focus, s.windowText);
        // Nothing but the eight system colours comes out.
        const Rgb in[] = {s.window, s.windowText, s.highlight, s.highlightText, s.btnFace, s.btnText, s.grayText,
                          s.hotlight};
        const Rgb outs[] = {c.bg,        c.card,       c.cardBorder, c.text,    c.subtext,         c.navHover,
                            c.navSelected, c.accent,   c.accentText, c.ctrlBg,  c.toggleOffBorder, c.divider,
                            c.ctrlBorder, c.danger,    c.dangerText, c.navSelectedText, c.btnBg,   c.btnText,
                            c.link,      c.disabledText, c.focus};
        for (Rgb o : outs) {
            bool system = false;
            for (Rgb i : in) system = system || o == i;
            CHECK(system);
        }
    }
}

// ---------------------------------------------------------------- window placement
// 2026-12 report: on a 1280×720 screen the bottom of the Settings window sat under the
// taskbar. core/settings_look.h fitToWorkArea.
TEST(window_fits_the_work_area) {
    const PlaceRect work720 = {0, 0, 1280, 672};  // 1280×720, 48-px taskbar at the bottom
    // 920×660 client at 100 % is ~936×699 outside: taller than the work area. It is
    // shortened to it (the page scrolls) and stays where Windows put it horizontally.
    PlaceRect r = fitToWorkArea({78, 78, 78 + 936, 78 + 699}, work720);
    CHECK_EQ(r.top, 0);
    CHECK_EQ(r.bottom, 672);
    CHECK_EQ(r.left, 78);
    CHECK_EQ(r.width(), 936);
    // Fits already: not moved, not resized.
    const PlaceRect work1080 = {0, 0, 1920, 1032};
    r = fitToWorkArea({200, 100, 200 + 936, 100 + 699}, work1080);
    CHECK_EQ(r.left, 200);
    CHECK_EQ(r.top, 100);
    CHECK_EQ(r.width(), 936);
    CHECK_EQ(r.height(), 699);
    // Fits in size but hangs over the bottom / right edge (a cascade position): moved in.
    r = fitToWorkArea({1500, 600, 1500 + 936, 600 + 699}, work1080);
    CHECK_EQ(r.right, 1920);
    CHECK_EQ(r.bottom, 1032);
    CHECK_EQ(r.width(), 936);
    CHECK_EQ(r.height(), 699);
    // Taskbar at the top / left: the work area does not start at 0.
    const PlaceRect workTop = {60, 48, 1920, 1080};
    r = fitToWorkArea({0, 0, 936, 699}, workTop);
    CHECK_EQ(r.left, 60);
    CHECK_EQ(r.top, 48);
    // A position on a monitor that no longer exists (it was to the right, or above-left at
    // negative coordinates): the whole window lands on the monitor given.
    for (const PlaceRect& gone : {PlaceRect{2600, 300, 2600 + 936, 300 + 699}, PlaceRect{-1800, -900, -1800 + 936, -900 + 699},
                                  PlaceRect{5000, 5000, 5936, 5699}}) {
        r = fitToWorkArea(gone, work1080);
        CHECK(r.left >= work1080.left && r.right <= work1080.right);
        CHECK(r.top >= work1080.top && r.bottom <= work1080.bottom);
        CHECK_EQ(r.width(), 936);
        CHECK_EQ(r.height(), 699);
    }
    // A second monitor left of the primary (negative coordinates) is a real place.
    const PlaceRect workLeft = {-1920, 0, 0, 1032};
    r = fitToWorkArea({-1000, 900, -1000 + 936, 900 + 699}, workLeft);
    CHECK_EQ(r.right, -64);
    CHECK_EQ(r.bottom, 1032);
    // Larger than the work area both ways: exactly the work area.
    r = fitToWorkArea({-50, -50, 3000, 3000}, work720);
    CHECK_EQ(r.left, 0);
    CHECK_EQ(r.top, 0);
    CHECK_EQ(r.right, 1280);
    CHECK_EQ(r.bottom, 672);
}

TEST(window_size_scales_with_dpi_and_still_fits) {
    // DIP -> px, rounded like MulDiv.
    CHECK_EQ(dipToPx(920, 96), 920);
    CHECK_EQ(dipToPx(920, 120), 1150);
    CHECK_EQ(dipToPx(660, 120), 825);
    CHECK_EQ(dipToPx(920, 144), 1380);
    CHECK_EQ(dipToPx(660, 144), 990);
    CHECK_EQ(dipToPx(660, 192), 1320);
    CHECK_EQ(dipToPx(1, 144), 2);   // 1.5 rounds up
    CHECK_EQ(dipToPx(3, 120), 4);   // 3.75
    CHECK_EQ(dipToPx(0, 144), 0);
    // 1280×720 at 125 %: the client alone (1150×825) is taller than the screen; the fitted
    // window is the work area's height and keeps its width.
    const PlaceRect work = {0, 0, 1280, 660};  // the taskbar is 60 px at 125 %
    PlaceRect r = fitToWorkArea({100, 100, 100 + dipToPx(920, 120) + 20, 100 + dipToPx(660, 120) + 50}, work);
    CHECK_EQ(r.height(), 660);
    CHECK_EQ(r.top, 0);
    CHECK_EQ(r.width(), 1170);
    CHECK(r.right <= 1280);
    // 150 % on the same screen: wider than the screen too — exactly the work area.
    r = fitToWorkArea({100, 100, 100 + dipToPx(920, 144) + 24, 100 + dipToPx(660, 144) + 60}, work);
    CHECK_EQ(r.left, 0);
    CHECK_EQ(r.width(), 1280);
    CHECK_EQ(r.height(), 660);
    // A 4K monitor at 150 %: the full size fits and is kept.
    const PlaceRect work4k = {0, 0, 3840, 2088};
    r = fitToWorkArea({300, 200, 300 + dipToPx(920, 144) + 24, 200 + dipToPx(660, 144) + 60}, work4k);
    CHECK_EQ(r.width(), dipToPx(920, 144) + 24);
    CHECK_EQ(r.height(), dipToPx(660, 144) + 60);
    CHECK_EQ(r.left, 300);
}

// ---------------------------------------------------------------- Khởi động (core/startup.h)
TEST(startup_switch_shows_what_windows_will_do) {
    using Mark = std::vector<unsigned char>;
    // Windows writes 12 bytes: 02… = on, 03… + a time = turned off by the user (06 / 07 also seen).
    const Mark none, on = {2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, off = {3, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8};
    CHECK(startupState(true, none) == StartupState::On);
    CHECK(startupState(true, on) == StartupState::On);
    CHECK(startupState(true, {6}) == StartupState::On);
    CHECK(startupState(true, off) == StartupState::OffInWindows);
    CHECK(startupState(true, {7}) == StartupState::OffInWindows);
    // No command, or another copy's: off, whatever mark was left behind.
    for (const Mark& m : {none, on, off}) CHECK(startupState(false, m) == StartupState::Off);
    CHECK(startsWithWindows(StartupState::On));
    CHECK(!startsWithWindows(StartupState::Off) && !startsWithWindows(StartupState::OffInWindows));
}

// The administrator row: never hidden while it is on, nor when something points at it.
TEST(startup_group_rows) {
    Settings s;
    PageContext c;
    auto rows = [&] { return settingsPageRows(SettingsPage::General, s, c); };
    auto at = [&](Field f) {
        const std::vector<PageRow> v = rows();
        for (size_t i = 0; i < v.size(); ++i)
            if (v[i].kind == RowKind::Toggle && v[i].field == f) return static_cast<int>(i);
        return -1;
    };
    // Autostart on: header, the switch, the administrator row under it, "Không hiện cửa sổ này".
    std::vector<PageRow> v = rows();
    const int admin = at(&Settings::adminAtStartup);
    CHECK(admin >= 2);
    if (admin >= 2) {
        CHECK(v[admin - 2].kind == RowKind::Section && v[admin - 2].id == static_cast<int>(PageSection::Startup));
        CHECK(v[admin - 1].kind == RowKind::Control &&
              v[admin - 1].id == static_cast<int>(PageControl::StartWithWindows));
        CHECK_EQ(v[admin].indent, 1);
        CHECK(v[admin + 1].field == &Settings::startHidden && v[admin + 1].indent == 0);
    }
    // Off: gone with it — unless it is on (it still applies whenever VietTelex is opened) or asked for.
    c.startsWithWindows = false;
    CHECK_EQ(at(&Settings::adminAtStartup), -1);
    CHECK(at(&Settings::startHidden) > 0);
    s.adminAtStartup = true;
    CHECK(at(&Settings::adminAtStartup) > 0);
    s.adminAtStartup = false;
    c.revealAdmin = true;
    CHECK(at(&Settings::adminAtStartup) > 0);
    // The switch itself is always there, installed and portable; nothing is written.
    c = PageContext();
    c.startsWithWindows = false;
    for (bool portable : {false, true}) {
        c.portable = portable;
        CHECK(hasControl(rows(), PageControl::StartWithWindows));
    }
    CHECK(!s.adminAtStartup);
}

// ---------------------------------------------------------------- grouped cards
TEST(settings_cards_join_rows_until_a_header_or_a_new_card) {
    auto edges = [](const std::vector<PageRow>& rows) {
        std::vector<CardItem> items;
        for (const PageRow& r : rows) items.push_back({cardOf(r), r.newCard});
        return cardEdges(items);
    };
    const std::vector<PageRow> g = settingsPageRows(SettingsPage::General, Settings(), allOpen());
    const std::vector<CardEdge> e = edges(g);
    CHECK_EQ(e.size(), g.size());
    // About and "Tự kiểm tra cập nhật" are one card.
    CHECK(e[0].first && !e[0].last && !e[1].first && e[1].last);
    CHECK(g[1].field == &Settings::autoUpdateCheck);
    for (size_t i = 0; i < g.size(); ++i) {
        if (cardOf(g[i]) != RowCard::Grouped) {
            CHECK(e[i].first && e[i].last);
            continue;
        }
        if (i > 0) CHECK(e[i].first == (cardOf(g[i - 1]) != RowCard::Grouped || g[i].newCard));
        if (i + 1 < g.size()) CHECK(e[i].last == e[i + 1].first || cardOf(g[i + 1]) != RowCard::Grouped);
    }
    // Công cụ văn bản is a card of its own under the hints although it has no header.
    const std::vector<PageRow> h = settingsPageRows(SettingsPage::Suggestions, Settings(), PageContext());
    const std::vector<CardEdge> he = edges(h);
    CHECK(h.back().kind == RowKind::Expander && h.back().newCard && he.back().first && he.back().last);
    CHECK(he[h.size() - 2].last);
    // The warning cards stay apart from the first card.
    PageContext warn;
    warn.conflicts = warn.mixedCardPending = true;
    const std::vector<PageRow> t = settingsPageRows(SettingsPage::Typing, Settings(), warn);
    const std::vector<CardEdge> te = edges(t);
    CHECK(te[0].first && te[0].last && te[1].first && te[1].last && te[2].first && !te[2].last);
    CHECK(cardEdges({}).empty());
}

// A caption that is only a tooltip never belongs to a row that warns about something.
TEST(settings_captions_kept_where_they_matter) {
    for (const PageRow& r : allRows(allParentsOn(), allOpen())) {
        if (!captionInTooltip(r)) continue;
        CHECK(rowText(r).desc != S::Count);
        CHECK(r.field == nullptr || r.field != &Settings::adminAtStartup);
        CHECK(r.field == nullptr || r.field != &Settings::debugLogging);
    }
}

// Every row has its words (settings_text.cpp): a new one without a title shows here.
TEST(settings_every_row_has_words) {
    for (const PageRow& r : everyRowEverShown()) {
        if (r.kind == RowKind::Control && r.id == static_cast<int>(PageControl::Links)) continue;
        CHECK(rowText(r).title != S::Count);
        if (r.kind == RowKind::Toggle) CHECK(rowText(r).desc != S::Count);
    }
    CHECK_EQ(kToggleCount, static_cast<int>(sizeof(kAllToggles) / sizeof(kAllToggles[0])));
}

// Bảng mã (Unicode / TCVN3): one row, the last of "Kiểu gõ → Tuỳ chọn thêm" on the typing page
// — next to the typing-method options, out of the way of everyone who never needs it. In the
// portable build too (the hook types it). Its caption says what the choice in use means.
TEST(settings_encoding_row) {
    auto isEncoding = [](const PageRow& r) {
        return r.kind == RowKind::Control && r.id == static_cast<int>(PageControl::Encoding);
    };
    for (bool portable : {false, true}) {
        PageContext open = allOpen();
        open.portable = portable;
        int n = 0;
        for (const PageRow& r : allRows(allParentsOn(), open))
            if (isEncoding(r)) ++n;
        CHECK_EQ(n, 1);
        const std::vector<PageRow> typing = settingsPageRows(SettingsPage::Typing, allParentsOn(), open);
        size_t at = typing.size();
        for (size_t i = 0; i < typing.size(); ++i)
            if (isEncoding(typing[i])) at = i;
        CHECK(at < typing.size());
        if (at >= typing.size()) continue;
        CHECK_EQ(typing[at].expander, ex(Expander::TypingAdvanced));
        CHECK_EQ(typing[at].indent, 1);
        // The last row of the expander: the next one is the "Bạn thường gõ thế nào?" header.
        CHECK(at + 1 < typing.size() && typing[at + 1].kind == RowKind::Section);
        CHECK(at > 0 && typing[at - 1].expander == ex(Expander::TypingAdvanced));
        // Collapsed (as the window opens): not on the page.
        PageContext closed;
        closed.portable = portable;
        CHECK(!hasControl(settingsPageRows(SettingsPage::Typing, allParentsOn(), closed), PageControl::Encoding));
    }
    // VNI keeps it: the encoding is not a Telex option.
    Settings vni = allParentsOn();
    vni.vniMode = true;
    CHECK(hasControl(settingsPageRows(SettingsPage::Typing, vni, allOpen()), PageControl::Encoding));
    // Words.
    const PageRow row = {RowKind::Control, static_cast<int>(PageControl::Encoding), nullptr, 1, false,
                         ex(Expander::TypingAdvanced)};
    CHECK(rowText(row).title == S::Encoding);
    CHECK(rowText(row).desc == S::EncodingUnicodeDesc);
    CHECK(encodingCaption(false) == S::EncodingUnicodeDesc);
    CHECK(encodingCaption(true) == S::EncodingTcvn3Desc);
    setEnglish(false);
    CHECK(std::wstring(tr(S::Encoding)) == L"Bảng mã");
    CHECK(std::wstring(tr(S::EncodingUnicode)) == L"Unicode");
    CHECK(std::wstring(tr(S::EncodingTcvn3)) == L"TCVN3 (ABC)");
    CHECK(std::wstring(tr(S::EncodingTcvn3Desc)).find(L".VnTimeH") != std::wstring::npos);
    setEnglish(true);
    CHECK(std::wstring(tr(S::Encoding)) == L"Encoding");
    CHECK(std::wstring(tr(S::EncodingTcvn3)) == L"TCVN3 (ABC)");
    CHECK(std::wstring(tr(S::EncodingUnicodeDesc)).find(L".VnTime") != std::wstring::npos);
    setEnglish(false);
    // Unicode is the default: nobody gets TCVN3 without choosing it.
    CHECK(!Settings().outputTcvn3);
}

// ---------------------------------------------------------------- Tìm cài đặt
TEST(settings_search_folds_tones_case_and_punctuation) {
    CHECK(foldForSearch(L"Khởi động cùng Windows") == L"khoi dong cung windows");
    CHECK(foldForSearch(L"  ĐƯỜNG — “Tắt”/Bật… ") == L"duong tat bat");
    CHECK(foldForSearch(L"kho\u031B\u0309i") == L"khoi");  // decomposed
    CHECK(foldForSearch(L" …") == L"");
}

TEST(settings_search_finds_settings_in_both_languages) {
    auto first = [](const wchar_t* q, bool portable = false) {
        PageContext c;
        c.portable = portable;
        const std::vector<SearchHit> h = searchSettings(q, c);
        return h.empty() ? PageRow{RowKind::Section, -1, nullptr, 0, false, -1} : h.front().row;
    };
    auto isToggle = [](const PageRow& r, Field f) { return r.kind == RowKind::Toggle && r.field == f; };
    auto isControl = [](const PageRow& r, PageControl c) {
        return r.kind == RowKind::Control && r.id == static_cast<int>(c);
    };
    for (int en = 0; en < 2; ++en) {
        setEnglish(en != 0);  // the window's language does not matter
        for (const wchar_t* q : {L"admin", L"quản trị", L"quan tri", L"ADMINISTRATOR", L"uac"})
            CHECK(isToggle(first(q), &Settings::adminAtStartup));
        for (const wchar_t* q : {L"khởi động", L"khoi dong", L"Khởi động cùng", L"start with windows", L"autostart", L"tự chạy"})
            CHECK(isControl(first(q), PageControl::StartWithWindows));
        CHECK(isToggle(first(L"teencode"), &Settings::teencode));
        CHECK(isControl(first(L"vni"), PageControl::InputMethod));
        CHECK(isControl(first(L"ngôn ngữ"), PageControl::UiLanguage));
        CHECK(isControl(first(L"language"), PageControl::UiLanguage));
        CHECK(isControl(first(L"gõ tắt macro"), PageControl::ShortcutTable));
        for (const wchar_t* q : {L"tcvn3", L"TCVN", L"abc", L"bảng mã", L"bang ma", L"vntime", L".VnTime", L"encoding",
                                 L"charset"}) {
            CHECK(isControl(first(q), PageControl::Encoding));
            CHECK(isControl(first(q, true), PageControl::Encoding));  // portable too
        }
        CHECK(isControl(first(L"cập nhật", false), PageControl::About));
        CHECK(searchSettings(L"xyzzy", PageContext()).empty());
        CHECK(searchSettings(L"", PageContext()).empty());
        CHECK(searchSettings(L" … ", PageContext()).empty());
        // Every word must match.
        CHECK(searchSettings(L"teencode xyzzy", PageContext()).empty());
        // Captions that only mention the word (Chế độ game) do not follow the real matches.
        for (const SearchHit& h : searchSettings(L"khoi dong", PageContext()))
            CHECK(h.page == SettingsPage::General);
    }
    setEnglish(false);
    // Portable: what that build does not have is not found.
    PageContext p;
    p.portable = true;
    for (const SearchHit& h : searchSettings(L"g", p)) {
        CHECK(!(h.row.kind == RowKind::Toggle && hiddenInPortable(h.row.field)));
        CHECK(!isControl(h.row, PageControl::Uninstall));
    }
    CHECK(isControl(first(L"khoi dong", true), PageControl::StartWithWindows));
    // Where it is: page and section.
    const std::vector<SearchHit> h = searchSettings(L"admin", PageContext());
    CHECK(!h.empty() && h[0].page == SettingsPage::General && h[0].section == S::SecStartup);
}

// A result always leads somewhere, whatever is switched off: the row, or the one that brings
// it back.
TEST(settings_search_jump_never_ends_on_nothing) {
    for (int mask = 0; mask < 64; ++mask) {
        Settings s;
        s.vniMode = (mask & 1) != 0;
        s.autoRestore = (mask & 2) != 0;
        s.contextualEnglish = (mask & 4) != 0;
        s.showTrayIcon = (mask & 8) != 0;
        PageContext c;
        c.portable = (mask & 16) != 0;
        c.startsWithWindows = (mask & 32) != 0;
        for (int p = 0; p < static_cast<int>(SettingsPage::Count); ++p)
            for (const PageRow& r : everyRow(static_cast<SettingsPage>(p), c)) {
                const RowPlace at = placeOf(r, s, c);
                CHECK(at.page != SettingsPage::Count);
                // Shown once its expander is open (and the administrator row asked for).
                PageContext open = c;
                open.revealAdmin = true;
                if (at.row.expander >= 0) open.expanded[at.row.expander] = true;
                bool shown = false;
                for (const PageRow& x : settingsPageRows(at.page, s, open)) shown = shown || sameRow(x, at.row);
                CHECK(shown);
            }
    }
    // Spot checks.
    Settings vni;
    vni.vniMode = true;
    const PageRow simple = {RowKind::Toggle, 0, &Settings::simpleTelex, 0, false, -1};
    CHECK(placeOf(simple, vni, PageContext()).row.id == static_cast<int>(PageControl::InputMethod));
    CHECK(placeOf(simple, Settings(), PageContext()).row.field == &Settings::simpleTelex);
    Settings noTray;
    noTray.showTrayIcon = false;
    const PageRow style = {RowKind::Control, static_cast<int>(PageControl::TrayStyle), nullptr, 0, false, -1};
    CHECK(placeOf(style, noTray, PageContext()).row.field == &Settings::showTrayIcon);
}

TEST(settings_pages_copyright_line) {
    CHECK(copyrightLine(2026) == L"\u00A9 2026 Phil Trinh");
    CHECK(copyrightLine(2031) == L"\u00A9 2031 Phil Trinh");
}

// ---- (2.0.8) fields of our own windows that take their keys as typed ----------------------
// Settings -> Ứng dụng, installed 2.0.7: "notepad.exe" typed into the program-name box came
// out "notepad.ễ". A program's file name / a website's host is matched letter for letter:
// that box is marked (app_policy.h kAsTypedProp). Everything else stays composed: the search
// box, the welcome's try box, a shortcut's expansion — and a shortcut's key: the first build
// of the rule made it as-typed too, the owner decided it composes Vietnamese as before.
TEST(own_fields_only_the_program_name_takes_keys_as_typed) {
    CHECK(takesKeysAsTyped(OwnTextField::AppName));
    CHECK(!takesKeysAsTyped(OwnTextField::ShortcutKey));
    CHECK(!takesKeysAsTyped(OwnTextField::ShortcutValue));
    CHECK(!takesKeysAsTyped(OwnTextField::Search));
    CHECK(!takesKeysAsTyped(OwnTextField::WelcomeTry));
}
