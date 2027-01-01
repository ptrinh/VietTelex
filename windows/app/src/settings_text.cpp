#include "settings_text.h"

#include <cwchar>

namespace vtx::app {

const ToggleDef kToggles[] = {
    {&Settings::simpleTelex, S::SimpleTelex, S::SimpleTelexDesc},                      // 0
    {&Settings::freeMarking, S::FreeMarking, S::FreeMarkingDesc},                      // 1
    {&Settings::quickTelex, S::QuickTelex, S::QuickTelexDesc},                         // 2
    {&Settings::modernOrthography, S::ModernOrthography, S::ModernOrthographyDesc},    // 3
    {&Settings::bracketVowels, S::BracketVowels, S::BracketVowelsDesc},                // 4
    {&Settings::autoRestore, S::AutoRestore, S::AutoRestoreDesc},                      // 5
    {&Settings::liveSpellCheck, S::LiveSpellCheck, S::LiveSpellCheckDesc},             // 6
    {&Settings::contextualEnglish, S::ContextualEnglish, S::ContextualEnglishDesc},    // 7
    {&Settings::collisionPrefersVietnamese, S::CollisionPrefersVi, S::CollisionPrefersViDesc},  // 8
    {&Settings::teencode, S::Teencode, S::TeencodeDesc},                               // 9
    {&Settings::reEditWord, S::ReEditWord, S::ReEditWordDesc},                         // 10
    {&Settings::autoUpdateCheck, S::AutoUpdateCheck, S::AutoUpdateCheckDesc},          // 11
    {&Settings::debugLogging, S::DebugLogging, S::DebugLoggingDesc},                   // 12
    {&Settings::showTrayIcon, S::ShowTray, S::ShowTrayDesc},                           // 13
    {&Settings::textToolsInMenu, S::TextToolsInMenu, S::TextToolsInMenuDesc},          // 14
    {&Settings::mathResults, S::MathResults, S::MathResultsDesc},                      // 15
    {&Settings::numberChips, S::NumberChips, S::NumberChipsDesc},                      // 16
    {&Settings::typoHints, S::TypoHints, S::TypoHintsDesc},                            // 17
    {&Settings::toneHints, S::ToneHints, S::ToneHintsDesc},                            // 18
    {&Settings::dateHints, S::DateHints, S::DateHintsDesc},                            // 19
    {&Settings::underlineMisspelled, S::UnderlineMisspelled, S::UnderlineMisspelledDesc},  // 20
    {&Settings::autoOffFullscreen, S::AutoOffFullscreen, S::AutoOffFullscreenDesc},    // 21
    {&Settings::gameMode, S::GameMode, S::GameModeDesc},                               // 22
    {&Settings::filterSensitive, S::FilterSensitive, S::FilterSensitiveDesc},          // 23
    {&Settings::learnWords, S::LearnWords, S::LearnWordsDesc},                         // 24
    {&Settings::retroactiveEnglish, S::RetroEnglish, S::RetroEnglishDesc},             // 25
    {&Settings::englishByFrequency, S::EnglishByFrequency, S::EnglishByFrequencyDesc}, // 26
    {&Settings::startEnglish, S::StartEnglish, S::StartEnglishDesc},                   // 27
    {&Settings::startHidden, S::StartHidden, S::StartHiddenDesc},                      // 28
    {&Settings::switchSound, S::SwitchSound, S::SwitchSoundDesc},                      // 29
    {&Settings::autoCircumflex, S::AutoCircumflex, S::AutoCircumflexDesc},             // 30
    {&Settings::consonantShorthand, S::ConsonantShorthand, S::ConsonantShorthandDesc}, // 31
    {&Settings::adminAtStartup, S::AdminAtStartup, S::AdminAtStartupDesc},             // 32 (#225)
};
const int kToggleCount = static_cast<int>(sizeof(kToggles) / sizeof(kToggles[0]));

int toggleIndex(bool Settings::*field) {
    for (int i = 0; i < kToggleCount; ++i)
        if (kToggles[i].field == field) return i;
    return -1;
}

S pageTitle(SettingsPage p) {
    switch (p) {
        case SettingsPage::Typing: return S::TabTyping;
        case SettingsPage::Suggestions: return S::TabSpelling;
        case SettingsPage::Shortcuts: return S::TabShortcuts;
        case SettingsPage::Apps: return S::TabApps;
        default: return S::TabAbout;
    }
}

S sectionTitle(PageSection s) {
    switch (s) {
        case PageSection::Mixed: return S::ProfileTitle;
        case PageSection::Switch: return S::SecSwitch;
        case PageSection::Hints: return S::SecHints;
        case PageSection::Startup: return S::SecStartup;
        case PageSection::Appearance: return S::SecAppearance;
        case PageSection::Support: return S::SecSupport;
    }
    return S::Count;
}

S expanderTitle(Expander e) {
    switch (e) {
        case Expander::MixedAdvanced: return S::MixedAdvanced;
        case Expander::TextTools: return S::SecTextTools;
        case Expander::Games: return S::SecGames;
        case Expander::Icons: return S::IconStyles;
        case Expander::Convert: return S::SecConvert;
        default: return S::MoreOptions;
    }
}

S expanderSummary(Expander e, bool trayIcon) {
    switch (e) {
        case Expander::TypingAdvanced: return S::TypingAdvancedSummary;
        case Expander::MixedAdvanced: return S::MixedAdvancedSummary;
        case Expander::SwitchAdvanced: return S::SwitchAdvancedSummary;
        case Expander::TextTools: return trayIcon ? S::TextToolsSummary : S::TextToolsNoTray;
        case Expander::Games: return S::GamesSummary;
        case Expander::Icons: return S::IconStylesSummary;
        case Expander::Convert: return S::ConvertSummary;
        default: return S::Count;
    }
}

RowText rowText(const PageRow& r) {
    switch (r.kind) {
        case RowKind::Section: return {sectionTitle(static_cast<PageSection>(r.id)), S::Count};
        case RowKind::Expander: {
            const Expander e = static_cast<Expander>(r.id);
            return {expanderTitle(e), expanderSummary(e, true)};
        }
        case RowKind::Toggle: {
            const int i = toggleIndex(r.field);
            return i < 0 ? RowText{} : RowText{kToggles[i].title, kToggles[i].desc};
        }
        case RowKind::Control: break;
    }
    switch (static_cast<PageControl>(r.id)) {
        case PageControl::ConflictCard: return {S::ConflictTitle, S::ConflictDesc};
        case PageControl::MixedCard: return {S::MixedCardTitle, S::MixedCardDesc};
        case PageControl::InputMethod: return {S::InputMethod, S::InputMethodTelexDesc};
        case PageControl::ProfileRows: return {S::ProfileTitle, S::Count};
        case PageControl::SwitchHotkey: return {S::SwitchHotkey, S::SwitchHotkeyDesc};
        case PageControl::PerAppWin: return {S::PerAppWin, S::PerAppWinOn};
        case PageControl::DefaultInput: return {S::DefaultInputTitle, S::DefaultInputDesc};
        case PageControl::SwitchIndicator: return {S::SwitchIndicator, S::SwitchIndicatorDesc};
        case PageControl::HookTyping: return {S::HookTyping, S::HookTypingDesc};
        case PageControl::TextPredictionLink: return {S::TextPrediction, S::TextPredictionCaption};
        case PageControl::ClearLearned: return {S::ClearLearned, S::ClearLearnedDesc};
        case PageControl::AddTonesHotkey: return {S::AddTonesHotkey, S::AddTonesHotkeyDesc};
        case PageControl::ShortcutTable: return {S::SecShortcuts, S::ShortcutsDesc};
        case PageControl::AppTable: return {S::SecApps, S::AppsDesc};
        case PageControl::GameHotkey: return {S::GameModeHotkey, S::GameModeHotkeyDesc};
        case PageControl::About: return {S::CheckNow, S::CheckNowDesc};
        case PageControl::StartWithWindows: return {S::MenuAutostart, S::StartupDesc};
        case PageControl::UiLanguage: return {S::UiLanguage, S::UiLanguageDesc};
        case PageControl::IconPicker: return {S::MenuIcon, S::MenuIconDesc};
        case PageControl::TrayStyle: return {S::TrayStyle, S::TrayStyleDesc};
        case PageControl::Uninstall: return {S::Uninstall, S::UninstallDesc};
        case PageControl::MixedVniNote: return {S::MixedVniNote, S::Count};
        case PageControl::PortableHintsNote: return {S::PortableHintsNote, S::Count};
        case PageControl::Encoding: return {S::Encoding, S::EncodingUnicodeDesc};
        case PageControl::ConvertFrom: return {S::ConvertFrom, S::ConvertFromAutoDesc};
        case PageControl::ConvertTo: return {S::ConvertTo, S::ConvertToTcvn3Desc};
        case PageControl::ConvertSwap: return {S::ConvertSwap, S::Count};
        case PageControl::ConvertRun: return {S::ConvertRun, S::ConvertRunDesc};
        case PageControl::ConvertHotkey: return {S::ConvertHotkey, S::ConvertHotkeyDesc};
        case PageControl::Links: break;
    }
    return {};
}

S encodingCaption(bool tcvn3) { return tcvn3 ? S::EncodingTcvn3Desc : S::EncodingUnicodeDesc; }

S encodingLabel(charset::Encoding e) {
    switch (e) {
        case charset::Encoding::Unicode: return S::EncodingUnicode;
        case charset::Encoding::Tcvn3: return S::EncodingTcvn3;
        case charset::Encoding::VniWindows: return S::EncodingVni;
    }
    return S::EncodingUnicode;
}

S convertCaption(ConvertDirection d) {
    switch (convertNote(d)) {
        case ConvertNote::ToTcvn3: return S::ConvertToTcvn3Desc;
        case ConvertNote::FromTcvn3: return S::ConvertFromTcvn3Desc;
        case ConvertNote::ToVni: return S::ConvertVniDesc;
        case ConvertNote::AutoToUnicode: return S::ConvertAutoToUnicodeDesc;  // (Tự nhận only: below)
        case ConvertNote::ToUnicode: break;
    }
    return S::ConvertToUnicodeDesc;
}

std::wstring convertDirectionText(ConvertDirection d) {
    return std::wstring(tr(encodingLabel(d.from))) + L" \u2192 " + tr(encodingLabel(d.to));
}

S convertCaption(const ConvertChoice& c) {
    if (!c.autoSource) return convertCaption(c.dir);
    const ConvertNote note = convertNote(c);
    if (note == ConvertNote::ToTcvn3) return S::ConvertToTcvn3Desc;
    return note == ConvertNote::ToVni ? S::ConvertVniDesc : S::ConvertAutoToUnicodeDesc;
}

std::wstring convertDirectionText(const ConvertChoice& c) {
    if (!c.autoSource) return convertDirectionText(c.dir);
    return std::wstring(tr(S::ConvertSourceAuto)) + L" \u2192 " + tr(encodingLabel(c.dir.to));
}

S convertSourceLabel(int index) {
    return index <= 0 || index >= kConvertSourceCount ? S::ConvertSourceAuto : encodingLabel(kEncodingOrder[index - 1]);
}

S convertSourceCaption(const ConvertChoice& c) { return c.autoSource ? S::ConvertFromAutoDesc : S::Count; }

namespace {
void fill(std::wstring& s, const wchar_t* key, const std::wstring& value) {
    const size_t at = s.find(key);
    if (at != std::wstring::npos) s.replace(at, std::wcslen(key), value);
}
}  // namespace

std::wstring convertOutcomeText(const ConvertOutcome& o) {
    switch (o.status) {
        case ConvertStatus::Converted: {
            // Tự nhận: the line names the encoding the text was read as.
            std::wstring s = tr(o.detected ? S::ConvertDoneDetected : S::ConvertDone);
            fill(s, L"{e}", tr(encodingLabel(o.source)));
            fill(s, L"{n}", groupDigits(o.letters, tr(S::DigitGroupSeparator)[0]));
            return s;
        }
        case ConvertStatus::AlreadyTarget: {
            std::wstring s = tr(S::ConvertAlreadyTarget);
            fill(s, L"{e}", tr(encodingLabel(o.source)));
            return s;
        }
        case ConvertStatus::Unsure: return tr(S::ConvertUnsure);
        case ConvertStatus::NoText: return tr(S::ConvertNoText);
        case ConvertStatus::Unchanged: return tr(S::ConvertUnchanged);
        case ConvertStatus::AlreadyUnicode: return tr(S::ConvertAlreadyUnicode);
        case ConvertStatus::OwnResult: return tr(S::ConvertOwnResult);
        case ConvertStatus::TooLarge: return tr(S::ConvertTooLarge);
        case ConvertStatus::Busy: return tr(S::ConvertBusy);
        case ConvertStatus::Failed: break;
    }
    return tr(S::ConvertFailed);
}

const wchar_t* searchKeywords(const PageRow& r) {
    if (r.kind == RowKind::Toggle) {
        if (r.field == &Settings::adminAtStartup) return L"admin quản trị quyền cao uac elevated run as administrator";
        if (r.field == &Settings::showTrayIcon) return L"tray icon biểu tượng khay taskbar thanh tác vụ ẩn hiện";
        if (r.field == &Settings::startHidden) return L"chạy nền ẩn cửa sổ background hidden minimized khởi động startup";
        if (r.field == &Settings::autoUpdateCheck) return L"update cập nhật phiên bản";
        if (r.field == &Settings::debugLogging) return L"debug log báo lỗi gỡ lỗi";
        if (r.field == &Settings::gameMode || r.field == &Settings::autoOffFullscreen) return L"game wasd fullscreen";
        if (r.field == &Settings::switchSound) return L"âm báo âm thanh sound beep";
        if (r.field == &Settings::teencode) return L"chat viết tắt";
        if (r.field == &Settings::liveSpellCheck || r.field == &Settings::underlineMisspelled)
            return L"chính tả spelling spell check";
        if (r.field == &Settings::contextualEnglish || r.field == &Settings::autoRestore)
            return L"gõ lẫn tiếng anh mixed english";
        return L"";
    }
    if (r.kind != RowKind::Control) return L"";
    switch (static_cast<PageControl>(r.id)) {
        case PageControl::StartWithWindows: return L"khởi động startup autostart run at startup tự chạy mở máy boot";
        case PageControl::InputMethod: return L"telex vni input method cách gõ";
        case PageControl::ProfileRows: return L"gõ lẫn tiếng anh mixed english profile hồ sơ song ngữ";
        case PageControl::SwitchHotkey: return L"hotkey phím tắt ctrl shift alt z win space";
        case PageControl::SwitchIndicator: return L"thông báo chữ v e indicator";
        case PageControl::HookTyping: return L"hook tsf text services không gõ được tiếng việt portable sendinput";
        case PageControl::UiLanguage: return L"tiếng việt english ngôn ngữ giao diện language";
        case PageControl::IconPicker: return L"icon logo cờ ngôi sao flag star taskbar";
        case PageControl::About: return L"update phiên bản version giới thiệu about";
        case PageControl::Uninstall: return L"gỡ bỏ xoá remove uninstall";
        case PageControl::ShortcutTable: return L"gõ tắt macro viết tắt abbreviation import export nhập xuất";
        case PageControl::AppTable: return L"ứng dụng app exe luôn tiếng anh gạch chân terminal website";
        case PageControl::TextPredictionLink: return L"word prediction đoán từ";
        case PageControl::Encoding: return L"tcvn3 abc bảng mã vntime .vntime vnarial encoding charset phông chữ cũ font legacy";
        // Chuyển mã: the same words on every row of the group, so any of them is found. (They
        // rank after "Bảng mã" on the typing page for the words both have: that one is first.)
        case PageControl::ConvertFrom:
        case PageControl::ConvertTo:
        case PageControl::ConvertSwap:
        case PageControl::ConvertRun:
        case PageControl::ConvertHotkey:
            return L"chuyển mã chuyển đổi bảng mã convert converter conversion clipboard unicode tcvn3 abc vni windows "
                   L"vni-times vntime charset autocad cad phông chữ cũ font legacy "
                   L"tự nhận tự động nhận dạng nhận biết auto detect auto-detect autodetect detection";
        default: return L"";
    }
}

std::vector<SearchHit> searchSettings(const std::wstring& query, const PageContext& ctx) {
    std::vector<SearchHit> rows;
    std::vector<SearchText> texts;
    for (int p = 0; p < static_cast<int>(SettingsPage::Count); ++p) {
        S section = S::Count;
        for (const PageRow& r : everyRow(static_cast<SettingsPage>(p), ctx)) {
            if (r.kind == RowKind::Section) section = rowText(r).title;
            // An expander that starts a card of its own is not part of the group above it
            // (Công cụ văn bản, Chuyển mã under "Gợi ý cạnh con trỏ"): its rows are "in" it.
            if (r.kind == RowKind::Expander && r.newCard) section = S::Count;
            // Headers are where a setting is, not a setting; the warning cards are not either.
            if (r.kind == RowKind::Section || r.kind == RowKind::Expander) continue;
            if (r.kind == RowKind::Control && (r.id == static_cast<int>(PageControl::ConflictCard) ||
                                               r.id == static_cast<int>(PageControl::MixedCard) ||
                                               r.id == static_cast<int>(PageControl::DefaultInput) ||
                                               r.id == static_cast<int>(PageControl::PortableHintsNote)))
                continue;
            const RowText t = rowText(r);
            if (t.title == S::Count) continue;
            SearchText words;
            words.title = std::wstring(tr(t.title)) + L" | " + trIn(t.title, false) + L" | " + trIn(t.title, true);
            words.keywords = searchKeywords(r);
            if (t.desc != S::Count) words.description = std::wstring(trIn(t.desc, false)) + L" " + trIn(t.desc, true);
            const S where = section == S::Count && r.expander >= 0 ? expanderTitle(static_cast<Expander>(r.expander)) : section;
            rows.push_back({r, static_cast<SettingsPage>(p), t.title, where});
            texts.push_back(std::move(words));
        }
    }
    std::vector<SearchHit> out;
    for (size_t i : searchMatches(query, texts)) out.push_back(rows[i]);
    return out;
}

}  // namespace vtx::app
