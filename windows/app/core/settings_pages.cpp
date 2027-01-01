#include "settings_pages.h"

#include "convert_logic.h"

namespace vtx::app {

namespace {

using Field = bool Settings::*;

struct Builder {
    const Settings& s;
    const PageContext& ctx;
    std::vector<PageRow> rows;
    bool open = true;  // false while inside a collapsed expander
    int level = 0;     // 1 inside an expander
    int inside = -1;   // that expander
    bool breakCard = false;  // the next row starts a new card

    void push(RowKind kind, int id, Field field, int indent) {
        rows.push_back({kind, id, field, indent, breakCard, inside});
        breakCard = false;
    }
    void section(PageSection id) {
        endExpander();
        breakCard = false;
        push(RowKind::Section, static_cast<int>(id), nullptr, 0);
    }
    void expander(Expander e) {
        push(RowKind::Expander, static_cast<int>(e), nullptr, 0);
        level = 1;
        inside = static_cast<int>(e);
        open = ctx.isExpanded(e);
    }
    void endExpander() {
        level = 0;
        inside = -1;
        open = true;
    }
    void toggle(Field f, int extraIndent = 0) {
        if (open && !hiddenByParent(s, f) && !(ctx.portable && hiddenInPortable(f)))
            push(RowKind::Toggle, 0, f, level + extraIndent);
    }
    void control(PageControl c, int extraIndent = 0) {
        if (open) push(RowKind::Control, static_cast<int>(c), nullptr, level + extraIndent);
    }
};

}  // namespace

bool isTelexOnly(bool Settings::*field) {
    return field == &Settings::simpleTelex || field == &Settings::freeMarking || field == &Settings::quickTelex;
}

bool hidesMixedGroup(const Settings& s) { return s.vniMode; }

bool hiddenByParent(const Settings& s, bool Settings::*field) {
    if (s.vniMode && isTelexOnly(field)) return true;
    // Tự khôi phục từ tiếng Anh off: no English restore ⇒ nothing to prefer on a collision,
    // nothing to guess by frequency.
    if (!s.autoRestore && (field == &Settings::collisionPrefersVietnamese || field == &Settings::englishByFrequency))
        return true;
    // Quyết định theo ngữ cảnh off: both experiments build on the context decision.
    if (!s.contextualEnglish && (field == &Settings::retroactiveEnglish || field == &Settings::englishByFrequency))
        return true;
    // The tray menu only exists with the tray icon (main.cpp).
    if (!s.showTrayIcon && field == &Settings::textToolsInMenu) return true;
    return false;
}

bool hiddenInPortable(bool Settings::*field) {
    return field == &Settings::retroactiveEnglish || field == &Settings::englishByFrequency ||
           field == &Settings::underlineMisspelled || field == &Settings::mathResults ||
           field == &Settings::numberChips || field == &Settings::typoHints || field == &Settings::toneHints ||
           field == &Settings::dateHints || field == &Settings::filterSensitive || field == &Settings::learnWords;
}

bool showsTrayStyle(const Settings& s) { return s.showTrayIcon; }

bool showsMixedCard(const Settings& s, const PageContext& ctx) { return ctx.mixedCardPending && !hidesMixedGroup(s); }

bool affectsLayout(bool Settings::*field) {
    return field == &Settings::autoRestore || field == &Settings::contextualEnglish ||
           field == &Settings::showTrayIcon;
}

std::vector<PageRow> settingsPageRows(SettingsPage page, const Settings& s, const PageContext& ctx) {
    Builder b{s, ctx, {}};
    switch (page) {
        case SettingsPage::Typing:
            if (ctx.conflicts) b.control(PageControl::ConflictCard);
            if (showsMixedCard(s, ctx)) b.control(PageControl::MixedCard);
            // The first card has no header: the page title says it.
            b.control(PageControl::InputMethod);
            b.control(PageControl::SwitchHotkey);
            b.toggle(&Settings::liveSpellCheck);
            b.expander(Expander::TypingAdvanced);
            b.toggle(&Settings::simpleTelex);
            b.toggle(&Settings::freeMarking);
            b.toggle(&Settings::quickTelex);
            b.toggle(&Settings::consonantShorthand);   // Telex and VNI: never hidden
            b.toggle(&Settings::modernOrthography);
            b.toggle(&Settings::teencode);
            b.toggle(&Settings::bracketVowels);
            b.toggle(&Settings::autoCircumflex);
            b.toggle(&Settings::reEditWord);
            b.toggle(&Settings::underlineMisspelled);
            // Bảng mã (Unicode / TCVN3): last, for the few who need old .Vn fonts. Portable too
            // (the hook types it).
            b.control(PageControl::Encoding);
            b.endExpander();
            // Bạn thường gõ thế nào? (ONBOARDING-SPEC §4): the profile rows, English detection
            // in the expander. The two experiments sit under "Quyết định theo ngữ cảnh".
            b.section(PageSection::Mixed);
            if (hidesMixedGroup(s)) {
                // VNI: nothing in this group changes what is typed — one line instead.
                b.control(PageControl::MixedVniNote);
            } else {
                b.control(PageControl::ProfileRows);
                b.expander(Expander::MixedAdvanced);
                b.toggle(&Settings::autoRestore);
                b.toggle(&Settings::collisionPrefersVietnamese);
                b.toggle(&Settings::contextualEnglish);
                b.toggle(&Settings::retroactiveEnglish, 1);
                b.toggle(&Settings::englishByFrequency, 1);
                b.endExpander();
            }
            // Chuyển Việt/Anh: what apps remember; the rest in the expander. Portable has no
            // Windows input method to remember: how a new app starts is the first row there.
            b.section(PageSection::Switch);
            if (ctx.portable) b.toggle(&Settings::startEnglish);
            else b.control(PageControl::PerAppWin);
            b.expander(Expander::SwitchAdvanced);
            if (!ctx.portable) b.toggle(&Settings::startEnglish);
            if (ctx.offerDefaultInput && !ctx.portable) b.control(PageControl::DefaultInput);
            b.control(PageControl::SwitchIndicator);
            b.toggle(&Settings::switchSound);
            b.endExpander();
            break;
        case SettingsPage::Suggestions:
            if (ctx.portable) {
                // Every row of "Gợi ý cạnh con trỏ" is the TIP's (hiddenInPortable, plus the
                // learned-words reset and Windows' word-prediction link): the group goes, one
                // line says why. Công cụ văn bản (VietTelex.exe itself) stays.
                b.control(PageControl::PortableHintsNote);
            } else {
                b.section(PageSection::Hints);
                b.toggle(&Settings::mathResults);
                b.toggle(&Settings::numberChips);
                b.toggle(&Settings::typoHints);
                b.toggle(&Settings::toneHints);
                b.toggle(&Settings::dateHints);
                b.toggle(&Settings::filterSensitive);
                b.toggle(&Settings::learnWords);
                b.control(PageControl::ClearLearned);
                b.control(PageControl::TextPredictionLink);
            }
            b.breakCard = true;
            b.expander(Expander::TextTools);
            b.toggle(&Settings::textToolsInMenu);
            b.control(PageControl::AddTonesHotkey);
            b.endExpander();
            // Chuyển mã (GitHub #235): a tool of VietTelex.exe itself, so in the portable copy
            // too. A card of its own, under the text tools.
            b.breakCard = true;
            b.expander(Expander::Convert);
            b.control(PageControl::ConvertFrom);
            b.control(PageControl::ConvertTo);
            // "Đảo chiều" swaps two encodings: with the source "Tự nhận" there is nothing to
            // swap, and the row is not there (convert_logic.h ConvertChoice).
            if (!convertChoice(s.convertFrom, s.convertTo).autoSource) b.control(PageControl::ConvertSwap);
            b.control(PageControl::ConvertRun);
            b.control(PageControl::ConvertHotkey);
            b.endExpander();
            break;
        case SettingsPage::Shortcuts: b.control(PageControl::ShortcutTable); break;
        case SettingsPage::Apps:
            b.control(PageControl::AppTable);
            b.expander(Expander::Games);
            b.toggle(&Settings::autoOffFullscreen);
            b.toggle(&Settings::gameMode);
            b.control(PageControl::GameHotkey);
            b.endExpander();
            break;
        case SettingsPage::General:
            b.control(PageControl::About);
            b.toggle(&Settings::autoUpdateCheck);
            // Khởi động (core/startup.h). #225 (raise.h): off by default; works in the portable
            // copy too. "Không hiện cửa sổ này…" is about opening VietTelex by hand (a start at
            // sign-in never shows a window): not a child of the first switch.
            b.section(PageSection::Startup);
            b.control(PageControl::StartWithWindows);
            if (showsAdminSwitch(s, ctx)) b.toggle(&Settings::adminAtStartup, 1);
            b.toggle(&Settings::startHidden);
            b.section(PageSection::Appearance);
            b.control(PageControl::UiLanguage);
            b.toggle(&Settings::showTrayIcon);
            if (ctx.portable) {
                // No keyboard icon there: the tray style is a single row, no expander for it.
                if (showsTrayStyle(s)) b.control(PageControl::TrayStyle, 1);
            } else {
                b.expander(Expander::Icons);
                if (showsTrayStyle(s)) b.control(PageControl::TrayStyle);
                b.control(PageControl::IconPicker);
                b.endExpander();
            }
            b.section(PageSection::Support);
            // The portable copy always types by hook: no choice to show (core/hook_mode.h).
            if (!ctx.portable) b.control(PageControl::HookTyping);
            b.toggle(&Settings::debugLogging);
            if (!ctx.portable) b.control(PageControl::Uninstall);
            b.control(PageControl::Links);
            break;
        default: break;
    }
    return b.rows;
}

bool showsAdminSwitch(const Settings& s, const PageContext& ctx) {
    return ctx.startsWithWindows || s.adminAtStartup || ctx.revealAdmin;
}

std::vector<PageRow> everyRow(SettingsPage page, const PageContext& ctx) {
    PageContext all = ctx;
    for (bool& e : all.expanded) e = true;
    all.revealAdmin = true;
    Settings s;  // every parent on, so no dependent row is left out
    s.vniMode = false;
    s.autoRestore = s.contextualEnglish = s.showTrayIcon = true;
    s.convertFrom = "unicode";  // two encodings chosen: "Đảo chiều" is there
    s.convertTo = "tcvn3";
    return settingsPageRows(page, s, all);
}

bool findToggle(bool Settings::*field, SettingsPage& page, int& expander) {
    for (int p = 0; p < static_cast<int>(SettingsPage::Count); ++p)
        for (const PageRow& r : everyRow(static_cast<SettingsPage>(p), PageContext()))
            if (r.kind == RowKind::Toggle && r.field == field) {
                page = static_cast<SettingsPage>(p);
                expander = r.expander;
                return true;
            }
    return false;
}

namespace {

PageRow toggleRow(Field f) { return {RowKind::Toggle, 0, f, 0, false, -1}; }
PageRow controlRow(PageControl c) { return {RowKind::Control, static_cast<int>(c), nullptr, 0, false, -1}; }

// The row to use instead of one the page leaves out right now; `row` itself = none known.
PageRow parentOf(const PageRow& row, const Settings& s) {
    if (row.kind == RowKind::Control && row.id == static_cast<int>(PageControl::TrayStyle))
        return toggleRow(&Settings::showTrayIcon);
    // "Đảo chiều" while the source is "Tự nhận": the picker that brings it back.
    if (row.kind == RowKind::Control && row.id == static_cast<int>(PageControl::ConvertSwap))
        return controlRow(PageControl::ConvertFrom);
    if (row.kind == RowKind::Toggle) {
        if (row.field == &Settings::textToolsInMenu) return toggleRow(&Settings::showTrayIcon);
        if (isTelexOnly(row.field)) return controlRow(PageControl::InputMethod);
        if (!hidesMixedGroup(s)) {
            if (!s.autoRestore && (row.field == &Settings::collisionPrefersVietnamese ||
                                   row.field == &Settings::englishByFrequency))
                return toggleRow(&Settings::autoRestore);
            if (row.field == &Settings::retroactiveEnglish || row.field == &Settings::englishByFrequency)
                return toggleRow(&Settings::contextualEnglish);
        }
    }
    // The whole "Bạn thường gõ thế nào?" group under VNI: its header with the one-line reason.
    if (hidesMixedGroup(s)) return {RowKind::Section, static_cast<int>(PageSection::Mixed), nullptr, 0, false, -1};
    return row;
}

}  // namespace

RowPlace placeOf(const PageRow& row, const Settings& s, const PageContext& ctx) {
    PageContext open = ctx;
    for (bool& e : open.expanded) e = true;
    open.revealAdmin = true;
    PageRow want = row;
    for (int hop = 0; hop < 3; ++hop) {
        for (int p = 0; p < static_cast<int>(SettingsPage::Count); ++p)
            for (const PageRow& r : settingsPageRows(static_cast<SettingsPage>(p), s, open))
                if (sameRow(r, want)) return {static_cast<SettingsPage>(p), r};
        want = parentOf(want, s);
    }
    return {};
}

RowCard cardOf(const PageRow& r) {
    if (r.kind == RowKind::Section) return RowCard::None;
    if (r.kind == RowKind::Control) switch (static_cast<PageControl>(r.id)) {
            case PageControl::ConflictCard:
            case PageControl::MixedCard:
            case PageControl::ShortcutTable:
            case PageControl::AppTable: return RowCard::Own;
            case PageControl::Links:
            case PageControl::MixedVniNote:
            case PageControl::PortableHintsNote: return RowCard::None;
            default: break;
        }
    return RowCard::Grouped;
}

std::vector<CardEdge> cardEdges(const std::vector<CardItem>& items) {
    std::vector<CardEdge> out(items.size());
    for (size_t i = 1; i < items.size(); ++i)
        if (items[i].card == RowCard::Grouped && items[i - 1].card == RowCard::Grouped && !items[i].newCard)
            out[i].first = out[i - 1].last = false;
    return out;
}

bool captionInTooltip(const PageRow& r) {
    if (r.kind == RowKind::Toggle)
        return r.field == &Settings::liveSpellCheck || r.field == &Settings::autoUpdateCheck ||
               r.field == &Settings::startHidden || r.field == &Settings::showTrayIcon;
    if (r.kind == RowKind::Control)
        return r.id == static_cast<int>(PageControl::UiLanguage) || r.id == static_cast<int>(PageControl::Uninstall) ||
               r.id == static_cast<int>(PageControl::TrayStyle);
    return false;
}

}  // namespace vtx::app
