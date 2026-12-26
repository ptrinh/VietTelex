// settings_text.h — the words of every row of the Settings page plan (core/settings_pages.h):
// one table for the window that paints them and for the search box. Portable, unit-tested.
#pragma once
#include <string>
#include <vector>

#include "settings_pages.h"
#include "settings_search.h"
#include "strings.h"

namespace vtx::app {

struct ToggleDef {
    bool Settings::*field;
    S title, desc;
};
// The index is the control id of the switch (settings_window.cpp IdToggleBase + index) and
// part of its automation id: new switches go at the end.
extern const ToggleDef kToggles[];
extern const int kToggleCount;
int toggleIndex(bool Settings::*field);  // -1 = not a switch of the window

S sectionTitle(PageSection s);
S expanderTitle(Expander e);
// S::Count = no summary. The text tools' says where they are while the tray icon is off.
S expanderSummary(Expander e, bool trayIcon);

struct RowText {
    S title = S::Count;  // S::Count = the row has no title of its own (profile rows, links…)
    S desc = S::Count;
};
RowText rowText(const PageRow& r);
// "Bảng mã": the caption says what the choice in use means.
S encodingCaption(bool tcvn3);
// Extra words people type for a row (admin, uac, autostart…), both languages; "" = none.
const wchar_t* searchKeywords(const PageRow& r);

// ---- the search box ---------------------------------------------------------------------
struct SearchHit {
    PageRow row;                             // of everyRow(): it may be hidden right now
    SettingsPage page = SettingsPage::Count;
    S title = S::Count, section = S::Count;  // its header, else its expander; S::Count = neither
};
// The settings that match `query` in either language, best first. An empty query: none.
std::vector<SearchHit> searchSettings(const std::wstring& query, const PageContext& ctx);

S pageTitle(SettingsPage p);

}  // namespace vtx::app
