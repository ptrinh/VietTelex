// settings_a11y.h — what the Settings window tells a screen reader about each thing it
// draws (app/src/settings_window.cpp paints everything itself, so Windows knows nothing
// unless told). Pure and unit-tested (tests/settings_pages_tests.cpp); the Win32 side
// (app/src/settings_uia.cpp) only turns an A11yNode into UI Automation answers.
//
//   Element      every kind of thing the window puts on screen. A row of the page plan
//                (core/settings_pages.h) maps to one through elementOf(); a new PageControl
//                without a mapping fails the tests.
//   A11yTraits   what an Element is for assistive technology: role, whether it takes the
//                keyboard focus, what can be done to it.
//   A11yNode     one element as it is now: name, help text, state.
//
// Naming rule: the name starts with the text drawn ON the control (so voice-control users
// can say what they see), then the card title when that is something else:
// a button's bare "Xoá…" is never the whole name of a button.
#pragma once
#include <string>

#include "settings_pages.h"

namespace vtx::app {

enum class Element : int {
    NavItem,       // one page in the navigation column
    PageTitle,     // the page's big title
    SectionTitle,  // a section header
    Caption,       // text that is not attached to a control: section caption, note, about text
    Toggle,        // a card with an on/off switch
    Combo,         // a card with a drop-down list
    ActionButton,  // a card with a push button
    LinkButton,    // a link: to a Windows setting, to a web page
    ProfileRow,    // one row of the profile picker (one of several is in use)
    Expander,      // a collapsible card header
    IconTile,      // one tile of the icon picker (one of several is chosen)
    Table,         // a list of rows (shortcuts, per-app modes)
    TextField,     // a text box under a table
    TableButton,   // Add / Remove / Import / Export under a table
    // New kinds go at the end: the number is part of the automation id (settings_uia.cpp).
    Segment,       // one side of a segmented control (Telex | VNI; one is chosen)
    SearchResult,  // a setting the search box found: pressing it goes there
    Count
};

enum class A11yRole { None, Text, Heading, Tab, Switch, ComboBox, Button, Link, Radio, Expander, List, Edit };

struct A11yTraits {
    A11yRole role = A11yRole::None;
    bool focusable = false;  // reached with Tab / arrows
    bool invoke = false;     // Space / Enter presses it
    bool toggle = false;     // on / off
    bool expand = false;     // open / closed
    bool select = false;     // one of a set
    // Windows' own accessibility for the control is kept (it knows a combo's items, a list's
    // rows, an edit's text): only the name and the help text are supplied.
    bool native = false;
};

constexpr A11yTraits traitsOf(Element e) {
    switch (e) {
        case Element::NavItem: return {A11yRole::Tab, true, false, false, false, true, false};
        case Element::PageTitle:
        case Element::SectionTitle: return {A11yRole::Heading, false, false, false, false, false, false};
        case Element::Caption: return {A11yRole::Text, false, false, false, false, false, false};
        case Element::Toggle: return {A11yRole::Switch, true, false, true, false, false, false};
        case Element::Combo: return {A11yRole::ComboBox, true, false, false, false, false, true};
        case Element::ActionButton:
        case Element::SearchResult:
        case Element::TableButton: return {A11yRole::Button, true, true, false, false, false, false};
        case Element::LinkButton: return {A11yRole::Link, true, true, false, false, false, false};
        case Element::ProfileRow:
        case Element::Segment:
        case Element::IconTile: return {A11yRole::Radio, true, false, false, false, true, false};
        case Element::Expander: return {A11yRole::Expander, true, true, false, true, false, false};
        case Element::Table: return {A11yRole::List, true, false, false, false, false, true};
        case Element::TextField: return {A11yRole::Edit, true, false, false, false, false, true};
        case Element::Count: break;
    }
    return {};
}

// An element the user acts on (everything but plain text).
constexpr bool isInteractive(Element e) { return traitsOf(e).focusable; }

// The element a row of the page plan is shown as; Element::Count = no mapping (a bug: the
// row would be invisible to a screen reader).
constexpr Element elementOf(RowKind kind, int id) {
    switch (kind) {
        case RowKind::Section: return Element::SectionTitle;
        case RowKind::Expander: return Element::Expander;
        case RowKind::Toggle: return Element::Toggle;
        case RowKind::Control:
            switch (static_cast<PageControl>(id)) {
                case PageControl::ConflictCard:
                case PageControl::MixedCard:
                case PageControl::DefaultInput:
                case PageControl::ClearLearned:
                case PageControl::ConvertSwap:
                case PageControl::ConvertRun:
                case PageControl::Uninstall: return Element::ActionButton;
                case PageControl::SwitchHotkey:
                case PageControl::SwitchIndicator:
                case PageControl::HookTyping:
                case PageControl::AddTonesHotkey:
                case PageControl::GameHotkey:
                case PageControl::UiLanguage:
                case PageControl::TrayStyle:
                case PageControl::ConvertFrom:
                case PageControl::ConvertTo:
                case PageControl::ConvertHotkey:
                case PageControl::Encoding: return Element::Combo;
                case PageControl::PerAppWin:
                case PageControl::StartWithWindows: return Element::Toggle;
                case PageControl::InputMethod: return Element::Segment;
                case PageControl::ProfileRows: return Element::ProfileRow;
                case PageControl::TextPredictionLink:
                case PageControl::Links: return Element::LinkButton;
                case PageControl::ShortcutTable:
                case PageControl::AppTable: return Element::Table;
                case PageControl::IconPicker: return Element::IconTile;
                case PageControl::About:
                case PageControl::MixedVniNote:
                case PageControl::PortableHintsNote: return Element::Caption;
            }
            break;
    }
    return Element::Count;
}
constexpr Element elementOf(const PageRow& r) { return elementOf(r.kind, r.id); }

// What the window knows about an element right now.
struct A11yState {
    bool on = false;        // Toggle
    bool expanded = false;  // Expander
    bool selected = false;  // NavItem, ProfileRow, IconTile, Segment
    bool enabled = true;
    int position = 0;       // 1-based place in its set (NavItem, ProfileRow, IconTile, Segment), 0 = none
    int setSize = 0;
};

struct A11yNode {
    Element element = Element::Count;
    A11yTraits traits;
    std::wstring name;
    std::wstring help;
    A11yState state;
    int headingLevel = 0;  // 1 = page title, 2 = section
};

// `label` = the text drawn on the control itself (a button's caption), empty when the
// control shows none of its own (a switch, a combo, a tile whose caption IS the title).
inline std::wstring a11yName(const std::wstring& title, const std::wstring& label) {
    if (label.empty() || label == title) return title;
    if (title.empty()) return label;
    return label + L", " + title;
}

inline A11yNode makeA11yNode(Element e, const std::wstring& title, const std::wstring& label,
                             const std::wstring& help, const A11yState& state) {
    A11yNode n;
    n.element = e;
    n.traits = traitsOf(e);
    n.name = a11yName(title, label);
    n.help = help;
    n.state = state;
    // State that does not belong to the role is never reported.
    if (!n.traits.toggle) n.state.on = false;
    if (!n.traits.expand) n.state.expanded = false;
    if (!n.traits.select) n.state.selected = false, n.state.position = n.state.setSize = 0;
    n.headingLevel = e == Element::PageTitle ? 1 : e == Element::SectionTitle ? 2 : 0;
    return n;
}

// ---- UI Automation numbers (UIAutomationClient.h), kept here so the mapping is tested
// without Windows headers.
namespace uia {
constexpr int kButton = 50000, kComboBox = 50003, kEdit = 50004, kHyperlink = 50005, kList = 50008,
              kRadioButton = 50013, kTabItem = 50019, kText = 50020;
constexpr int kHeadingLevelNone = 80050;  // + level (HeadingLevel1 = 80051 …)
}  // namespace uia

constexpr int uiaControlType(A11yRole r) {
    switch (r) {
        case A11yRole::Text:
        case A11yRole::Heading: return uia::kText;
        case A11yRole::Tab: return uia::kTabItem;
        case A11yRole::Switch:
        case A11yRole::Button:
        case A11yRole::Expander: return uia::kButton;  // a switch = a button with the Toggle pattern
        case A11yRole::ComboBox: return uia::kComboBox;
        case A11yRole::Link: return uia::kHyperlink;
        case A11yRole::Radio: return uia::kRadioButton;
        case A11yRole::List: return uia::kList;
        case A11yRole::Edit: return uia::kEdit;
        case A11yRole::None: break;
    }
    return 0;
}

}  // namespace vtx::app
