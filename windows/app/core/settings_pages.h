// settings_pages.h — what each page of the Settings window shows, and in which order
// (docs/SETTINGS-CLEANUP-SPEC.md §1, §3, §4). Portable and unit-tested; the Win32 side
// (app/src/settings_window.cpp) turns every row into a card, a section header or an
// expander. Only WHERE a setting is shown lives here: registry keys, defaults and what a
// switch does are unchanged (settings.h).
//
//   Gõ phím          Kiểu gõ, phím chuyển, kiểm tra chính tả, › Tuỳ chọn thêm ·
//                    Bạn thường gõ thế nào? (hồ sơ + › Tuỳ chỉnh chi tiết) ·
//                    Chuyển Việt/Anh (nhớ theo ứng dụng + › Tuỳ chọn thêm)
//   Gợi ý & công cụ  Gợi ý cạnh con trỏ (+ dòng link tới cài đặt gợi ý của Windows) ·
//                    › Công cụ văn bản · › Chuyển mã (clipboard: Unicode / TCVN3 / VNI Windows)
//   Gõ tắt           bảng gõ tắt
//   Ứng dụng         bảng chế độ theo ứng dụng · › Chơi game / toàn màn hình
//   Chung            giới thiệu + cập nhật · Khởi động (cùng Windows, quyền Administrator) ·
//                    Giao diện (ngôn ngữ, khay, › Kiểu biểu tượng) · Hỗ trợ
//
// One card per group, one row per setting (cardOf / cardEdges): rows that follow each other
// share a card until a section header or a row that starts a new card (PageRow::newCard).
//
// "›" = an expander (collapsed by default, one level: an expander never holds another).
// VNI hides the whole "Bạn thường gõ thế nào?" group (profile rows + its expander): VNI puts
// tones on digit keys so English words come out as typed and none of those switches does
// anything. One line (MixedVniNote) stands in for it; the keys keep their values (§1).
// A row that depends on a switch right above it in the same group is HIDDEN while that
// parent makes it do nothing, and comes back in place as soon as the parent changes (§0.4,
// table §6). The one cross-page case — "Hiện công cụ văn bản trong menu" (tray menu) under
// the tray switch on Chung — is hidden too; the Công cụ văn bản expander's summary then
// says to turn the tray icon on in Chung (S::TextToolsNoTray). Display only: no key changes.
#pragma once
#include <string>
#include <vector>

#include "settings.h"

namespace vtx::app {

enum class SettingsPage : int { Typing = 0, Suggestions, Shortcuts, Apps, General, Count };

enum class Expander : int {
    TypingAdvanced,  // Kiểu gõ → Tuỳ chọn thêm
    MixedAdvanced,   // Bạn thường gõ thế nào? → Tuỳ chỉnh chi tiết
    SwitchAdvanced,  // Chuyển Việt/Anh → Tuỳ chọn thêm
    TextTools,       // Công cụ văn bản
    Games,           // Chơi game / toàn màn hình
    Icons,           // Giao diện → Kiểu biểu tượng
    Convert,         // Chuyển mã (GitHub #235; core/convert_logic.h)
    Count
};

enum class PageSection : int { Mixed, Switch, Hints, Startup, Appearance, Support };

// Everything that is not a plain switch.
enum class PageControl : int {
    ConflictCard,        // another Vietnamese input method is running (only when detected)
    MixedCard,           // one-time card for upgraded users (only while pending)
    InputMethod,         // Telex / VNI
    ProfileRows,         // the 3 profile rows (+ "Tuỳ chỉnh" while custom)
    SwitchHotkey,        // the Việt/Anh switch key
    PerAppWin,           // Windows' "input method per app window": a switch on Windows' own value
    DefaultInput,        // make VietTelex Windows' default input method (only when advised)
    SwitchIndicator,     // V/E indicator when switching
    HookTyping,          // installed build: type by keyboard hook in every app (core/hook_mode.h)
    TextPredictionLink,  // word prediction is a Windows setting: one link row, no switch
    ClearLearned,
    AddTonesHotkey,
    ShortcutTable,
    AppTable,
    GameHotkey,
    About,               // icon, version, update state, "Kiểm tra cập nhật"
    StartWithWindows,    // a switch on Windows' own state (core/startup.h), not a Settings key
    UiLanguage,
    IconPicker,
    TrayStyle,
    Uninstall,
    Links,
    MixedVniNote,        // VNI: the one line shown instead of the "Gõ lẫn tiếng Anh" group
    PortableHintsNote,   // portable: the one line shown instead of the "Gợi ý cạnh con trỏ" group
    Encoding,            // Bảng mã: Unicode / TCVN3 (ABC) (ime/core/tcvn3.h) — Settings::outputTcvn3
    // Chuyển mã (core/convert_logic.h): the two pickers, the swap button, the button that
    // converts the clipboard's text (its caption is the last result) and the hotkey.
    ConvertFrom,
    ConvertTo,
    ConvertSwap,
    ConvertRun,
    ConvertHotkey,
};

enum class RowKind { Section, Expander, Toggle, Control };

struct PageRow {
    RowKind kind = RowKind::Toggle;
    int id = 0;                          // PageSection / Expander / PageControl value
    bool Settings::*field = nullptr;     // Toggle
    int indent = 0;                      // +1 inside an expander, +1 under its parent switch
    bool newCard = false;                // starts a card of its own although no section precedes it
    int expander = -1;                   // the expander it is in (-1 = page level)
};

struct PageContext {
    bool conflicts = false;          // detectConflicts() found something
    bool mixedCardPending = false;   // HKCU mixedCardPending
    bool offerDefaultInput = false;  // defaultInputAdvice(...) == MakeVietTelexDefault
    // Portable build (core/portable.h): no Windows keyboard to manage — no per-app input
    // method card, no default-keyboard card, no keyboard icon (an HKLM profile value), no
    // uninstaller (delete the folder). And no TIP: what only the TIP does is hidden too
    // (hiddenInPortable, the whole "Gợi ý cạnh con trỏ" group -> PortableHintsNote).
    bool portable = false;
    // Windows starts this copy at sign-in (core/startup.h startsWithWindows).
    bool startsWithWindows = true;
    // The administrator row was asked for (a click on a notice, a search result): shown even
    // when showsAdminSwitch would leave it out, until the window closes.
    bool revealAdmin = false;
    bool expanded[static_cast<int>(Expander::Count)] = {};
    bool isExpanded(Expander e) const { return expanded[static_cast<int>(e)]; }
};

// The rows of one page; children of a collapsed expander are left out.
std::vector<PageRow> settingsPageRows(SettingsPage page, const Settings& s, const PageContext& ctx);

// Telex-only switches (simple Telex, free tone placement, quick Telex): VNI never reads
// them. Teencode and bracket vowels are NOT here — both work in VNI too.
bool isTelexOnly(bool Settings::*field);
// VNI: the "Gõ lẫn tiếng Anh" group is replaced by one line (SETTINGS-CLEANUP-SPEC §1).
bool hidesMixedGroup(const Settings& s);
// §6: the switch is left out because the parent right above it makes it do nothing.
bool hiddenByParent(const Settings& s, bool Settings::*field);
// "Kiểu biểu tượng khay": only with the tray icon on.
bool showsTrayStyle(const Settings& s);
// The one-time "Bạn hay gõ trộn Anh/Việt?" card: hidden under VNI (its "Xem" points at the
// hidden group); the HKCU flag is kept, so it shows again after switching back to Telex.
bool showsMixedCard(const Settings& s, const PageContext& ctx);
// Portable (keyboard hook, no TIP): switches that do nothing there. "Tự sửa từ phía trước"
// and "Đoán từ trùng theo tần suất" need to read the text back (the hook strips the retro
// engine flag, which the frequency guess depends on); "Gạch đỏ âm tiết sai chính tả" decorates
// a composition (the hook types in place); every caret hint, word prediction, typo fix,
// "Lọc từ nhạy cảm" and "Học từ bạn gõ" are shown / fed by the TIP only. Hidden in place
// (§0.4: same group as the switches that stay), values kept.
bool hiddenInPortable(bool Settings::*field);
// Changing this switch shows/hides other rows: the window rebuilds the page at once.
bool affectsLayout(bool Settings::*field);

// "Chạy với quyền Administrator" (core/startup.h explains the dependency): left out only while
// VietTelex neither starts with Windows nor asks for the rights — never while it is on.
bool showsAdminSwitch(const Settings& s, const PageContext& ctx);

// Where a switch lives: its page and expander (-1 = page level). False if no page shows it.
bool findToggle(bool Settings::*field, SettingsPage& page, int& expander);

// Same row (kind, id, field), wherever it is.
inline bool sameRow(const PageRow& a, const PageRow& b) {
    return a.kind == b.kind && a.id == b.id && a.field == b.field;
}
// Every row the build (`ctx.portable`) can ever show on a page: all expanders open, every
// parent on, no VNI. What the search box looks through.
std::vector<PageRow> everyRow(SettingsPage page, const PageContext& ctx);
// Where to go for `row` as the settings are now: itself while it is shown (its expander may
// be closed), else the row that brings it back (the parent switch, Kiểu gõ for a Telex-only
// switch), so a jump never ends on nothing.
struct RowPlace {
    SettingsPage page = SettingsPage::Count;
    PageRow row;
};
RowPlace placeOf(const PageRow& row, const Settings& s, const PageContext& ctx);

// ---- cards ------------------------------------------------------------------------------
// Grouped: a row of the card it shares with its neighbours. Own: a card by itself (warning
// cards, tables). None: no card (section headers, links, notes).
enum class RowCard { None, Own, Grouped };
RowCard cardOf(const PageRow& r);
struct CardEdge {
    bool first = true, last = true;  // rounded top / bottom; a hairline separates the others
};
struct CardItem {
    RowCard card = RowCard::None;
    bool newCard = false;
};
std::vector<CardEdge> cardEdges(const std::vector<CardItem>& items);

// The caption of a row whose title says it all is not painted: it is the row's tooltip (and
// still its help text for a screen reader). False = painted under the title.
bool captionInTooltip(const PageRow& r);

// ---- text fields of our own windows: Vietnamese, or keys as typed (2.0.8) -----------------
// Settings -> Ứng dụng: "notepad.exe" typed into the program-name box came out "notepad.ễ"
// (the text service types in our windows; the portable build's hook does). A field that
// takes a name the computer matches letter for letter takes its keys as typed: the window
// marks it (ime/core/app_policy.h kAsTypedProp) and both typists leave it alone.
//   AppName        a program's file name ("notepad.exe") or a website's host ("zalo.me")
//   ShortcutKey    the key of a shortcut: Vietnamese, as it always was. The first build of
//                  this rule made it as-typed too ("ddc" stayed "ddc"); the owner decided
//                  against it — people write keys like "đc", "ko" the way they type them
//                  everywhere else, and a box that stops composing reads as broken.
//   ShortcutValue  the expansion: Vietnamese text
//   Search         "Tìm cài đặt": Vietnamese words ("gõ tắt", "ứng dụng")
//   WelcomeTry     the welcome window's try box: the whole point is to type Vietnamese
// Every other input of the windows is a switch, a list or a button (no text typed).
enum class OwnTextField { Search, AppName, ShortcutKey, ShortcutValue, WelcomeTry };
inline bool takesKeysAsTyped(OwnTextField f) {
    return f == OwnTextField::AppName;
}

// The last line of Chung, under the links: "© <year> Phil Trinh" — same form as the macOS
// About page. `year` = the current year (the window reads the clock; nothing to edit each
// January).
inline std::wstring copyrightLine(int year) { return L"\u00A9 " + std::to_wstring(year) + L" Phil Trinh"; }

}  // namespace vtx::app
