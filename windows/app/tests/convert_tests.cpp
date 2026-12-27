// "Chuyển mã" in VietTelex.exe (core/convert_logic.h, GitHub #235): the direction that is
// stored and picked, the hotkey choices, what one clipboard conversion does with the text,
// and the words the window, the tray menu and the toast use. The tables themselves:
// ime/tests/charset_convert_tests.cpp.
#include <cwchar>
#include <string>

#include "app_messages.h"
#include "convert_logic.h"
#include "game_logic.h"
#include "settings.h"
#include "settings_pages.h"
#include "settings_text.h"
#include "strings.h"
#include "test.h"
#include "text_action_logic.h"

using namespace vtx;
using namespace vtx::app;
using charset::Encoding;

namespace {
std::u16string codes(std::initializer_list<int> units) {
    std::u16string s;
    for (int u : units) s.push_back(static_cast<char16_t>(u));
    return s;
}
ConvertDirection dir(Encoding from, Encoding to) {
    ConvertDirection d;
    d.from = from;
    d.to = to;
    return d;
}
}  // namespace

TEST(convert_direction_is_stored_by_name) {
    // The defaults: Tự nhận -> TCVN3, no hotkey (between two encodings: Unicode -> TCVN3).
    const Settings s;
    CHECK_EQ(s.convertFrom, std::string("auto"));
    CHECK_EQ(s.convertTo, std::string("tcvn3"));
    CHECK_EQ(s.convertHotkey, std::string("off"));
    CHECK(convertDirection(s.convertFrom, s.convertTo) == ConvertDirection());
    CHECK(ConvertDirection().from == Encoding::Unicode && ConvertDirection().to == Encoding::Tcvn3);
    // Every pair of different encodings survives the names.
    int pairs = 0;
    for (Encoding from : kEncodingOrder)
        for (Encoding to : kEncodingOrder) {
            if (from == to) continue;
            ++pairs;
            CHECK(convertDirection(encodingId(from), encodingId(to)) == dir(from, to));
        }
    CHECK_EQ(pairs, 6);
    CHECK_EQ(encodingIndex("unicode"), 0);
    CHECK_EQ(encodingIndex("tcvn3"), 1);
    CHECK_EQ(encodingIndex("vni"), 2);
    CHECK_EQ(encodingIndex("VNI"), -1);
    // A missing or damaged value, or the same encoding twice: the default, never a direction
    // that does nothing.
    CHECK(convertDirection("", "") == ConvertDirection());
    CHECK(convertDirection("vni", "bogus") == ConvertDirection());
    CHECK(convertDirection("vni", "vni") == ConvertDirection());
    // They are not part of what the text service reads: a change is not a settings change
    // for it (settings.h operator==, the snapshot).
    Settings a, b;
    b.convertFrom = "vni";
    b.convertTo = "unicode";
    b.convertHotkey = "ctrl-alt-m";
    CHECK(a == b);
    CHECK(serialize(a) == serialize(b));
}

TEST(convert_pickers_never_show_one_encoding_twice) {
    const ConvertDirection d = dir(Encoding::Unicode, Encoding::Tcvn3);
    CHECK(swapped(d) == dir(Encoding::Tcvn3, Encoding::Unicode));
    CHECK(swapped(swapped(d)) == d);
    // Another encoding: only that picker changes.
    CHECK(withSource(d, Encoding::VniWindows) == dir(Encoding::VniWindows, Encoding::Tcvn3));
    CHECK(withTarget(d, Encoding::VniWindows) == dir(Encoding::Unicode, Encoding::VniWindows));
    // The one the other picker shows: the two swap.
    CHECK(withSource(d, Encoding::Tcvn3) == dir(Encoding::Tcvn3, Encoding::Unicode));
    CHECK(withTarget(d, Encoding::Unicode) == dir(Encoding::Tcvn3, Encoding::Unicode));
    // The one it shows already: nothing.
    CHECK(withSource(d, Encoding::Unicode) == d);
    CHECK(withTarget(d, Encoding::Tcvn3) == d);
    for (Encoding from : kEncodingOrder)
        for (Encoding to : kEncodingOrder) {
            if (from == to) continue;
            for (Encoding pick : kEncodingOrder) {
                const ConvertDirection a = withSource(dir(from, to), pick), b = withTarget(dir(from, to), pick);
                CHECK(a.from != a.to && a.from == pick);
                CHECK(b.from != b.to && b.to == pick);
            }
        }
}

TEST(convert_hotkey_choices) {
    unsigned mods = 0, vk = 0;
    CHECK(!convertHotkeyKeys("off", mods, vk));    // the default: nothing is registered
    CHECK(!convertHotkeyKeys("", mods, vk));
    CHECK(!convertHotkeyKeys("bogus", mods, vk));
    CHECK_EQ(convertHotkeyIndex("bogus"), size_t{0});
    CHECK(std::string(kConvertHotkeys[0].id) == "off" && kConvertHotkeys[0].label == nullptr);
    CHECK(convertHotkeyKeys("ctrl-alt-m", mods, vk));
    CHECK_EQ(mods, 3u);  // MOD_CONTROL | MOD_ALT
    CHECK_EQ(vk, static_cast<unsigned>('M'));
    CHECK(convertHotkeyKeys("ctrl-alt-f9", mods, vk) && mods == 3u && vk == 0x78u);
    for (size_t i = 1; i < kConvertHotkeyCount; ++i) {
        const HotkeyChoice& c = kConvertHotkeys[i];
        CHECK(c.vk != 0 && c.label != nullptr && c.label[0] != 0);
        CHECK_EQ(convertHotkeyIndex(c.id), i);
        CHECK(!(c.mods & 0x4u));  // never Shift: the key is eaten, Ctrl+Shift alone would switch Việt/Anh
        CHECK(!(c.mods & 0x8u));  // never Win: Game Bar's
        CHECK(c.mods & 0x1u);     // always with Alt: not a shortcut of the app in front
        // No other VietTelex hotkey is the same chord.
        for (const HotkeyChoice& t : kAddTonesHotkeys) CHECK(!(t.vk && t.vk == c.vk && t.mods == c.mods));
        for (const GameHotkeyChoice& g : kGameModeHotkeys) CHECK(!(g.vk && g.vk == c.vk && g.mods == c.mods));
        for (size_t j = 1; j < i; ++j) CHECK(!(kConvertHotkeys[j].vk == c.vk && kConvertHotkeys[j].mods == c.mods));
    }
}

TEST(convert_clipboard_text) {
    std::u16string out = u"stale";
    // Nothing on the clipboard.
    ConvertOutcome r = convertClipboardText(u"", ConvertDirection(), out);
    CHECK(r.status == ConvertStatus::NoText && out.empty() && r.letters == 0);
    // Converted: what to write back, and how many letters.
    r = convertClipboardText(u"Đường Việt", dir(Encoding::Unicode, Encoding::Tcvn3), out);
    CHECK(r.status == ConvertStatus::Converted);
    CHECK_EQ(r.letters, size_t{4});
    CHECK_EQ(out, codes({0xA7, 0xAD, 0xEA, 'n', 'g', ' ', 'V', 'i', 0xD6, 't'}));
    r = convertClipboardText(std::u16string(out), dir(Encoding::Tcvn3, Encoding::VniWindows), out);
    CHECK(r.status == ConvertStatus::Converted);
    CHECK_EQ(out, codes({0xD1, 0xF6, 0xF4, 0xF8, 'n', 'g', ' ', 'V', 'i', 'e', 0xE4, 't'}));
    r = convertClipboardText(std::u16string(out), dir(Encoding::VniWindows, Encoding::Unicode), out);
    CHECK(r.status == ConvertStatus::Converted && out == u"Đường Việt");
    CHECK_EQ(r.letters, size_t{4});
    // Text without a letter that changes: the clipboard is left alone.
    for (Encoding from : kEncodingOrder)
        for (Encoding to : kEncodingOrder) {
            if (from == to) continue;
            out = u"stale";
            r = convertClipboardText(u"Plain text, 123.\r\n", dir(from, to), out);
            CHECK(r.status == ConvertStatus::Unchanged && out.empty() && r.letters == 0);
        }
    // Unicode text with a legacy source chosen: said as such, nothing written.
    r = convertClipboardText(u"Đường Việt", dir(Encoding::Tcvn3, Encoding::Unicode), out);
    CHECK(r.status == ConvertStatus::AlreadyUnicode && out.empty());
    r = convertClipboardText(u"Đường Việt", dir(Encoding::VniWindows, Encoding::Tcvn3), out);
    CHECK(r.status == ConvertStatus::AlreadyUnicode && out.empty());
    // …but a text with legacy lines among Unicode ones is converted (those lines).
    r = convertClipboardText(u"Đường\n" + codes({'V', 'i', 0xD6, 't'}), dir(Encoding::Tcvn3, Encoding::Unicode), out);
    CHECK(r.status == ConvertStatus::Converted && out == u"Đường\nViệt");
    CHECK_EQ(r.letters, size_t{1});
    // Too long: refused whole, never cut.
    CHECK_EQ(kConvertMaxUnits, size_t{8} * 1024 * 1024);
    std::u16string big(kConvertMaxUnits, u'a');
    big[5] = u'ệ';
    r = convertClipboardText(big, dir(Encoding::Unicode, Encoding::VniWindows), out);
    CHECK(r.status == ConvertStatus::Converted && out.size() == kConvertMaxUnits + 1);
    big.push_back(u'a');
    r = convertClipboardText(big, dir(Encoding::Unicode, Encoding::VniWindows), out);
    CHECK(r.status == ConvertStatus::TooLarge && out.empty());
}

// Twice in a row (the hotkey pressed again, the button clicked again): the result of the
// first conversion is not text in the source encoding — it is left alone and said so.
TEST(convert_never_converts_its_own_result_again) {
    const ConvertDirection toTcvn3 = dir(Encoding::Unicode, Encoding::Tcvn3);
    const std::u16string text = u"có lẽ tôi đúng";
    std::u16string first, out;
    ConvertMemory none;
    ConvertOutcome r = convertClipboardText(text, toTcvn3, first, &none, 41);
    CHECK(r.status == ConvertStatus::Converted);
    CHECK_EQ(first, codes({0x63, 0xE3, 0x20, 0x6C, 0xCF, 0x20, 0x74, 0xAB, 0x69, 0x20, 0xAE, 0xF3, 0x6E, 0x67}));
    // What a second pass would do to it: other letters, and "converted".
    r = convertClipboardText(first, toTcvn3, out);
    CHECK(r.status == ConvertStatus::Converted && out != first);
    CHECK_EQ(out, codes({0x63, 0xB7, 0x20, 0x6C, 0xCF, 0x20, 0x74, 0xAB, 0x69, 0x20, 0xAE, 0xE3, 0x6E, 0x67}));

    // The clipboard after our write: sequence 44 (Windows counted our own changes).
    const ConvertMemory last = rememberConversion(44, toTcvn3, first);
    CHECK(holdsOwnResult(last, 44, first));
    out = u"stale";
    r = convertClipboardText(first, toTcvn3, out, &last, 44);
    CHECK(r.status == ConvertStatus::OwnResult && out.empty() && r.letters == 0);
    // …whatever the target now is: the source asked for is not what the clipboard holds.
    r = convertClipboardText(first, dir(Encoding::Unicode, Encoding::VniWindows), out, &last, 44);
    CHECK(r.status == ConvertStatus::OwnResult && out.empty());
    r = convertClipboardText(first, dir(Encoding::VniWindows, Encoding::Unicode), out, &last, 44);
    CHECK(r.status == ConvertStatus::OwnResult && out.empty());
    // Back again after "Đảo chiều", or on to the third encoding: it is read as what it is.
    r = convertClipboardText(first, swapped(toTcvn3), out, &last, 44);
    CHECK(r.status == ConvertStatus::Converted && out == text);
    r = convertClipboardText(first, dir(Encoding::Tcvn3, Encoding::VniWindows), out, &last, 44);
    CHECK(r.status == ConvertStatus::Converted);
    CHECK_EQ(out, charset::convert(text, Encoding::Unicode, Encoding::VniWindows));

    // Anything copied since — the very same characters too — is somebody's text: converted.
    CHECK(!holdsOwnResult(last, 45, first));
    r = convertClipboardText(first, toTcvn3, out, &last, 45);
    CHECK(r.status == ConvertStatus::Converted);
    // The same number with another text (a change between our write and our reading of the
    // number): not ours.
    CHECK(!holdsOwnResult(last, 44, text));
    CHECK(!holdsOwnResult(last, 44, first + u"x"));
    std::u16string other = first;
    other[1] = 0xE8;
    CHECK(!holdsOwnResult(last, 44, other));
    r = convertClipboardText(text, toTcvn3, out, &last, 44);
    CHECK(r.status == ConvertStatus::Converted && out == first);
    // Nothing remembered, or Windows could not tell the number (0): no guard, never a refusal.
    CHECK(!holdsOwnResult(ConvertMemory(), 0, u""));
    CHECK(!holdsOwnResult(ConvertMemory(), 44, first));
    CHECK(!holdsOwnResult(rememberConversion(0, toTcvn3, first), 0, first));
    r = convertClipboardText(first, toTcvn3, out, &none, 44);
    CHECK(r.status == ConvertStatus::Converted);

    // Every direction after every direction: refused exactly when the source asked for is
    // not the encoding the last conversion wrote.
    const std::u16string sample = u"Đường kính Ø16 ±0.5°, dày 200 × 300\nTRƯỜNG ĐẠI HỌC XÂY DỰNG";
    for (Encoding from : kEncodingOrder)
        for (Encoding to : kEncodingOrder) {
            if (from == to) continue;
            const std::u16string source = charset::convert(sample, Encoding::Unicode, from);
            std::u16string written;
            r = convertClipboardText(source, dir(from, to), written);
            CHECK(r.status == ConvertStatus::Converted);
            const ConvertMemory m = rememberConversion(7, dir(from, to), written);
            for (Encoding f2 : kEncodingOrder)
                for (Encoding t2 : kEncodingOrder) {
                    if (f2 == t2) continue;
                    r = convertClipboardText(written, dir(f2, t2), out, &m, 7);
                    CHECK((r.status == ConvertStatus::OwnResult) == (f2 != to));
                    if (r.status == ConvertStatus::OwnResult) CHECK(out.empty());
                }
        }
}

TEST(convert_result_stays_two_seconds) {
    CHECK_EQ(kConvertToastMs, 2000u);
    CHECK_EQ(kSwitchToastMs, 1000u);  // the Việt/Anh indicator keeps its own
}

TEST(convert_words) {
    for (int en = 0; en < 2; ++en) {
        setEnglish(en != 0);
        // The encodings, as the typing page calls them.
        CHECK(encodingLabel(Encoding::Unicode) == S::EncodingUnicode);
        CHECK(encodingLabel(Encoding::Tcvn3) == S::EncodingTcvn3);
        CHECK(encodingLabel(Encoding::VniWindows) == S::EncodingVni);
        CHECK(std::wstring(tr(S::EncodingVni)) == L"VNI Windows");
        CHECK(convertDirectionText(ConvertDirection()) == L"Unicode \u2192 TCVN3 (ABC)");
        CHECK(convertDirectionText(dir(Encoding::VniWindows, Encoding::Unicode)) == L"VNI Windows \u2192 Unicode");
        // How a conversion ended: one line each, the count in place of "{n}".
        ConvertOutcome o;
        o.status = ConvertStatus::Converted;
        o.letters = 1234;
        const std::wstring done = convertOutcomeText(o);
        CHECK(done.find(en ? L"1,234" : L"1.234") != std::wstring::npos);  // the language's digit grouping
        CHECK(done.find(L"{") == std::wstring::npos);
        for (ConvertStatus st : {ConvertStatus::Converted, ConvertStatus::NoText, ConvertStatus::Unchanged,
                                 ConvertStatus::AlreadyUnicode, ConvertStatus::OwnResult, ConvertStatus::TooLarge,
                                 ConvertStatus::Busy, ConvertStatus::Failed}) {
            o.status = st;
            const std::wstring line = convertOutcomeText(o);
            CHECK(!line.empty() && line.size() <= 48);  // it is also the toast after the hotkey
            for (ConvertStatus other : {ConvertStatus::Converted, ConvertStatus::NoText, ConvertStatus::Unchanged,
                                        ConvertStatus::AlreadyUnicode, ConvertStatus::OwnResult, ConvertStatus::TooLarge,
                                        ConvertStatus::Busy, ConvertStatus::Failed}) {
                ConvertOutcome p = o;
                p.status = other;
                CHECK((convertOutcomeText(p) == line) == (other == st));
            }
        }
    }
    setEnglish(false);
    ConvertOutcome o;
    o.status = ConvertStatus::Converted;
    o.letters = 152;
    CHECK(convertOutcomeText(o) == L"Đã chuyển 152 ký tự.");
    o.status = ConvertStatus::NoText;
    CHECK(convertOutcomeText(o) == L"Clipboard không có văn bản.");
    o.status = ConvertStatus::OwnResult;
    CHECK(convertOutcomeText(o) == L"Clipboard đang chứa kết quả vừa chuyển.");
    // The count is grouped the way the language writes numbers; under a thousand it is bare.
    o.status = ConvertStatus::Converted;
    o.letters = 200000;
    CHECK(convertOutcomeText(o) == L"Đã chuyển 200.000 ký tự.");
    setEnglish(true);
    CHECK(convertOutcomeText(o) == L"Characters converted: 200,000.");
    setEnglish(false);
    CHECK(groupDigits(0, L'.') == L"0");
    CHECK(groupDigits(7, L'.') == L"7");
    CHECK(groupDigits(999, L'.') == L"999");
    CHECK(groupDigits(1000, L'.') == L"1.000");
    CHECK(groupDigits(12345, L',') == L"12,345");
    CHECK(groupDigits(123456, L',') == L"123,456");
    CHECK(groupDigits(1234567, L'.') == L"1.234.567");
    CHECK(groupDigits(kConvertMaxUnits, L'.') == L"8.388.608");
    // The caption under "Bảng mã đích" describes the RESULT of this direction.
    CHECK(convertNote(dir(Encoding::Unicode, Encoding::Tcvn3)) == ConvertNote::ToTcvn3);
    CHECK(convertNote(dir(Encoding::VniWindows, Encoding::Tcvn3)) == ConvertNote::ToTcvn3);
    CHECK(convertNote(dir(Encoding::Tcvn3, Encoding::Unicode)) == ConvertNote::FromTcvn3);
    CHECK(convertNote(dir(Encoding::Tcvn3, Encoding::VniWindows)) == ConvertNote::FromTcvn3);
    CHECK(convertNote(dir(Encoding::Unicode, Encoding::VniWindows)) == ConvertNote::ToVni);
    CHECK(convertNote(dir(Encoding::VniWindows, Encoding::Unicode)) == ConvertNote::ToUnicode);
    CHECK(convertCaption(dir(Encoding::Unicode, Encoding::Tcvn3)) == S::ConvertToTcvn3Desc);
    CHECK(convertCaption(dir(Encoding::Tcvn3, Encoding::Unicode)) == S::ConvertFromTcvn3Desc);
    CHECK(convertCaption(dir(Encoding::Unicode, Encoding::VniWindows)) == S::ConvertVniDesc);
    CHECK(convertCaption(dir(Encoding::VniWindows, Encoding::Unicode)) == S::ConvertToUnicodeDesc);
    for (int en = 0; en < 2; ++en) {
        setEnglish(en != 0);
        CHECK(std::wcsstr(tr(S::ConvertToTcvn3Desc), L".VnTimeH") != nullptr);  // the capital font
        CHECK(std::wcsstr(tr(S::ConvertFromTcvn3Desc), L"TCVN3") != nullptr);
        CHECK(std::wcsstr(tr(S::ConvertVniDesc), L"VNI-Times") != nullptr);
        // A Unicode target: about Unicode, not about the fonts of the source.
        CHECK(std::wcsstr(tr(S::ConvertToUnicodeDesc), L"Unicode") != nullptr);
        CHECK(std::wcsstr(tr(S::ConvertToUnicodeDesc), L"VNI") == nullptr);
        CHECK(std::wcslen(tr(S::ConvertToUnicodeDesc)) <= 95);
        // Formatting is not kept: said where the group is always visible (its summary).
        CHECK(std::wcsstr(tr(S::ConvertSummary), en ? L"formatting is not kept" : L"định dạng không được giữ") != nullptr);
        CHECK(std::wcsstr(tr(S::ConvertSummary), L"clipboard") != nullptr);
        for (S caption : {S::ConvertSummary, S::ConvertToTcvn3Desc, S::ConvertFromTcvn3Desc, S::ConvertVniDesc,
                          S::ConvertRunDesc, S::ConvertHotkeyDesc})
            CHECK(std::wcslen(tr(caption)) <= 95);  // one short line, like every caption of the window
    }
    setEnglish(false);
    CHECK(std::wstring(tr(S::SecConvert)) == L"Chuyển mã");
    CHECK(std::wstring(tr(S::ConvertRun)) == L"Chuyển văn bản trong clipboard");
}

// Where the group is: Gợi ý & công cụ, an expander of its own under Công cụ văn bản — in the
// portable copy too (VietTelex.exe does it, no text service involved).
TEST(convert_settings_rows) {
    const PageControl kRows[] = {PageControl::ConvertFrom, PageControl::ConvertTo, PageControl::ConvertSwap,
                                 PageControl::ConvertRun, PageControl::ConvertHotkey};
    for (bool portable : {false, true}) {
        PageContext closed;
        closed.portable = portable;
        PageContext open = closed;
        for (bool& e : open.expanded) e = true;
        Settings two;  // two encodings chosen (with the source "Tự nhận": convert_auto_settings_rows)
        two.convertFrom = "unicode";
        const std::vector<PageRow> shut = settingsPageRows(SettingsPage::Suggestions, two, closed);
        const std::vector<PageRow> rows = settingsPageRows(SettingsPage::Suggestions, two, open);
        // Closed: only the expander, the last row of the page, starting a card of its own.
        CHECK(!shut.empty() && shut.back().kind == RowKind::Expander &&
              shut.back().id == static_cast<int>(Expander::Convert) && shut.back().newCard && shut.back().indent == 0);
        for (const PageRow& r : shut) CHECK(r.expander != static_cast<int>(Expander::Convert));
        // Open: the five rows, in this order, inside it, right after it.
        size_t at = rows.size();
        for (size_t i = 0; i < rows.size(); ++i)
            if (rows[i].kind == RowKind::Expander && rows[i].id == static_cast<int>(Expander::Convert)) at = i;
        CHECK_EQ(at + 6, rows.size());
        if (at + 6 != rows.size()) continue;
        for (size_t i = 0; i < 5; ++i) {
            const PageRow& r = rows[at + 1 + i];
            CHECK(r.kind == RowKind::Control && r.id == static_cast<int>(kRows[i]));
            CHECK_EQ(r.expander, static_cast<int>(Expander::Convert));
            CHECK_EQ(r.indent, 1);
            CHECK(rowText(r).title != S::Count);
            CHECK(std::wcslen(searchKeywords(r)) > 0);
        }
        // It comes after the text tools.
        size_t tools = rows.size();
        for (size_t i = 0; i < rows.size(); ++i)
            if (rows[i].kind == RowKind::Expander && rows[i].id == static_cast<int>(Expander::TextTools)) tools = i;
        CHECK(tools < at);
    }
    // No other page has them.
    for (SettingsPage p : {SettingsPage::Typing, SettingsPage::Shortcuts, SettingsPage::Apps, SettingsPage::General}) {
        PageContext open;
        for (bool& e : open.expanded) e = true;
        for (const PageRow& r : settingsPageRows(p, Settings(), open))
            for (PageControl c : kRows) CHECK(!(r.kind == RowKind::Control && r.id == static_cast<int>(c)));
    }
    CHECK(expanderTitle(Expander::Convert) == S::SecConvert);
    CHECK(expanderSummary(Expander::Convert, true) == S::ConvertSummary);
    CHECK(expanderSummary(Expander::Convert, false) == S::ConvertSummary);
}

TEST(convert_is_found_by_the_search_box) {
    auto found = [](const wchar_t* q, bool portable) {
        PageContext c;
        c.portable = portable;
        for (const SearchHit& h : searchSettings(q, c))
            if (h.row.kind == RowKind::Control && h.row.id == static_cast<int>(PageControl::ConvertRun))
                return h.page == SettingsPage::Suggestions && h.section == S::SecConvert;
        return false;
    };
    auto first = [](const wchar_t* q) {
        const std::vector<SearchHit> h = searchSettings(q, PageContext());
        return h.empty() ? -1 : h.front().row.kind == RowKind::Control ? h.front().row.id : -2;
    };
    for (int en = 0; en < 2; ++en) {
        setEnglish(en != 0);
        for (bool portable : {false, true})
            for (const wchar_t* q : {L"chuyển mã", L"chuyen ma", L"convert", L"clipboard", L"vni windows", L"VNI-Times",
                                     L"tcvn3", L"autocad", L"chuyển đổi bảng mã"})
                CHECK(found(q, portable));
        // The words only this group has lead to it; "clipboard" to the button itself.
        for (const wchar_t* q : {L"chuyển mã", L"convert", L"autocad"}) {
            const int id = first(q);
            CHECK(id >= static_cast<int>(PageControl::ConvertFrom) && id <= static_cast<int>(PageControl::ConvertHotkey));
        }
        CHECK_EQ(first(L"clipboard"), static_cast<int>(PageControl::ConvertRun));
        // What the typing page's "Bảng mã" row and the Telex/VNI choice were found by still
        // finds them first.
        for (const wchar_t* q : {L"bảng mã", L"tcvn3", L"encoding", L"charset", L"vntime"})
            CHECK_EQ(first(q), static_cast<int>(PageControl::Encoding));
        CHECK_EQ(first(L"vni"), static_cast<int>(PageControl::InputMethod));
    }
    setEnglish(false);
}

// ---- "Tự nhận": the source worked out from the text ------------------------------------------
namespace {
ConvertChoice autoTo(Encoding to) {
    ConvertChoice c;
    c.dir.to = to;
    return c;
}
ConvertChoice manual(Encoding from, Encoding to) {
    ConvertChoice c;
    c.autoSource = false;
    c.dir = dir(from, to);
    return c;
}
std::u16string enc(const std::u16string& s, Encoding e) { return charset::convert(s, Encoding::Unicode, e); }
}  // namespace

TEST(convert_auto_is_the_default_source) {
    const Settings s;
    const ConvertChoice c = convertChoice(s.convertFrom, s.convertTo);
    CHECK(c.autoSource && c.dir.to == Encoding::Tcvn3);
    CHECK(c == ConvertChoice());
    CHECK(std::string(convertSourceId(c)) == "auto" && std::string(kConvertAutoId) == "auto");
    // "auto" with every target, Unicode included.
    for (Encoding to : kEncodingOrder) {
        const ConvertChoice a = convertChoice("auto", encodingId(to));
        CHECK(a.autoSource && a.dir.to == to);
        CHECK(a == autoTo(to));
    }
    // Two encodings: as stored, exactly the direction convertDirection gives.
    for (Encoding from : kEncodingOrder)
        for (Encoding to : kEncodingOrder) {
            if (from == to) continue;
            const ConvertChoice m = convertChoice(encodingId(from), encodingId(to));
            CHECK(!m.autoSource && m.dir == dir(from, to));
            CHECK(m.dir == convertDirection(encodingId(from), encodingId(to)));
            CHECK(std::string(convertSourceId(m)) == encodingId(from));
        }
    // Missing or damaged: the default. "auto" with a damaged target: Tự nhận -> TCVN3.
    for (const ConvertChoice& d : {convertChoice("", ""), convertChoice("bogus", "vni"), convertChoice("vni", "vni"),
                                   convertChoice("vni", "bogus"), convertChoice("auto", "bogus"), convertChoice("auto", ""),
                                   convertChoice("AUTO", "unicode")})
        CHECK(d == ConvertChoice());
    // The source of Tự nhận is not part of what makes two choices equal.
    ConvertChoice a = autoTo(Encoding::Unicode), b = a;
    b.dir.from = Encoding::VniWindows;
    CHECK(a == b);
    CHECK(!(a == autoTo(Encoding::Tcvn3)) && !(a == manual(Encoding::Tcvn3, Encoding::Unicode)));
}

// A store from the version before Tự nhận has "convertFrom" and no "convertSource".
TEST(convert_auto_for_those_who_never_chose_a_source) {
    // "unicode" was that version's default, written for everybody: Tự nhận.
    CHECK_EQ(migratedConvertSource("unicode"), std::string("auto"));
    // A legacy source can only have been picked: kept.
    CHECK_EQ(migratedConvertSource("tcvn3"), std::string("tcvn3"));
    CHECK_EQ(migratedConvertSource("vni"), std::string("vni"));
    // Damaged: Tự nhận.
    CHECK_EQ(migratedConvertSource(""), std::string("auto"));
    CHECK_EQ(migratedConvertSource("bogus"), std::string("auto"));
    // With the target that store has: never a pair that does nothing.
    CHECK(convertChoice(migratedConvertSource("unicode"), "tcvn3") == autoTo(Encoding::Tcvn3));
    CHECK(convertChoice(migratedConvertSource("unicode"), "vni") == autoTo(Encoding::VniWindows));
    CHECK(convertChoice(migratedConvertSource("tcvn3"), "unicode") == manual(Encoding::Tcvn3, Encoding::Unicode));
    CHECK(convertChoice(migratedConvertSource("vni"), "tcvn3") == manual(Encoding::VniWindows, Encoding::Tcvn3));
}

TEST(convert_auto_pickers) {
    CHECK_EQ(kConvertSourceCount, 4);
    CHECK_EQ(convertSourceIndex(ConvertChoice()), 0);
    for (int i = 0; i < charset::kEncodingCount; ++i) {
        const Encoding other = kEncodingOrder[(i + 1) % charset::kEncodingCount];
        CHECK_EQ(convertSourceIndex(manual(kEncodingOrder[i], other)), 1 + i);
    }
    // Tự nhận: the target is any of the three; picking one changes only the target.
    for (Encoding was : kEncodingOrder)
        for (Encoding to : kEncodingOrder) CHECK(withTargetChoice(autoTo(was), to) == autoTo(to));
    // Tự nhận -> an encoding. Another one than the target: the target stays.
    CHECK(withSourceIndex(autoTo(Encoding::Tcvn3), 1) == manual(Encoding::Unicode, Encoding::Tcvn3));
    CHECK(withSourceIndex(autoTo(Encoding::Tcvn3), 3) == manual(Encoding::VniWindows, Encoding::Tcvn3));
    CHECK(withSourceIndex(autoTo(Encoding::Unicode), 2) == manual(Encoding::Tcvn3, Encoding::Unicode));
    // The one the target shows: the target moves to Unicode (to TCVN3 from Unicode).
    CHECK(withSourceIndex(autoTo(Encoding::Tcvn3), 2) == manual(Encoding::Tcvn3, Encoding::Unicode));
    CHECK(withSourceIndex(autoTo(Encoding::VniWindows), 3) == manual(Encoding::VniWindows, Encoding::Unicode));
    CHECK(withSourceIndex(autoTo(Encoding::Unicode), 1) == manual(Encoding::Unicode, Encoding::Tcvn3));
    // An encoding -> Tự nhận: the target stays. Tự nhận again: nothing.
    for (Encoding from : kEncodingOrder)
        for (Encoding to : kEncodingOrder) {
            if (from == to) continue;
            CHECK(withSourceIndex(manual(from, to), 0) == autoTo(to));
        }
    CHECK(withSourceIndex(autoTo(Encoding::VniWindows), 0) == autoTo(Encoding::VniWindows));
    // Between two encodings the pickers are what they were.
    for (Encoding from : kEncodingOrder)
        for (Encoding to : kEncodingOrder) {
            if (from == to) continue;
            for (int i = 0; i < charset::kEncodingCount; ++i) {
                const Encoding pick = kEncodingOrder[i];
                CHECK(withSourceIndex(manual(from, to), 1 + i).dir == withSource(dir(from, to), pick));
                CHECK(!withSourceIndex(manual(from, to), 1 + i).autoSource);
                CHECK(withTargetChoice(manual(from, to), pick).dir == withTarget(dir(from, to), pick));
            }
            CHECK(swappedChoice(manual(from, to)) == manual(to, from));
        }
    // Never the same encoding on both sides, whatever is picked in whatever order.
    for (int first = 0; first < kConvertSourceCount; ++first)
        for (Encoding to : kEncodingOrder)
            for (int second = 0; second < kConvertSourceCount; ++second) {
                const ConvertChoice c = withSourceIndex(withTargetChoice(withSourceIndex(ConvertChoice(), first), to), second);
                CHECK(c.autoSource == (second == 0));
                CHECK(c.autoSource || c.dir.from != c.dir.to);
                CHECK(convertChoice(convertSourceId(c), encodingId(c.dir.to)) == c);  // it survives the store
            }
    // "Đảo chiều" with Tự nhận: nothing to swap, nothing changes; an index out of range: nothing.
    for (Encoding to : kEncodingOrder) CHECK(swappedChoice(autoTo(to)) == autoTo(to));
    CHECK(withSourceIndex(autoTo(Encoding::Tcvn3), -1) == autoTo(Encoding::Tcvn3));
    CHECK(withSourceIndex(autoTo(Encoding::Tcvn3), 4) == autoTo(Encoding::Tcvn3));
}

TEST(convert_auto_clipboard_text) {
    const std::u16string label = u"Mặt bằng tầng 2, tỷ lệ 1:100";
    const std::u16string tcvn3 = enc(label, Encoding::Tcvn3), vni = enc(label, Encoding::VniWindows);
    std::u16string out = u"stale";
    // Recognised: converted from that encoding to the target, and the outcome names it.
    ConvertOutcome r = convertClipboardText(tcvn3, autoTo(Encoding::Unicode), out);
    CHECK(r.status == ConvertStatus::Converted && out == label);
    CHECK(r.detected && r.source == Encoding::Tcvn3);
    CHECK_EQ(r.letters, size_t{5});  // ặ ằ ầ ỷ ệ
    r = convertClipboardText(vni, autoTo(Encoding::Unicode), out);
    CHECK(r.status == ConvertStatus::Converted && out == label && r.detected && r.source == Encoding::VniWindows);
    r = convertClipboardText(label, autoTo(Encoding::Tcvn3), out);
    CHECK(r.status == ConvertStatus::Converted && out == tcvn3 && r.detected && r.source == Encoding::Unicode);
    r = convertClipboardText(label, autoTo(Encoding::VniWindows), out);
    CHECK(r.status == ConvertStatus::Converted && out == vni && r.source == Encoding::Unicode);
    r = convertClipboardText(tcvn3, autoTo(Encoding::VniWindows), out);  // legacy to legacy
    CHECK(r.status == ConvertStatus::Converted && out == vni && r.source == Encoding::Tcvn3);
    r = convertClipboardText(vni, autoTo(Encoding::Tcvn3), out);
    CHECK(r.status == ConvertStatus::Converted && out == tcvn3 && r.source == Encoding::VniWindows);
    // Already in the target encoding: nothing is written, and it is said which.
    const struct {
        const std::u16string* text;
        Encoding is;
    } kSame[] = {{&label, Encoding::Unicode}, {&tcvn3, Encoding::Tcvn3}, {&vni, Encoding::VniWindows}};
    for (const auto& same : kSame) {
        out = u"stale";
        r = convertClipboardText(*same.text, autoTo(same.is), out);
        CHECK(r.status == ConvertStatus::AlreadyTarget && out.empty() && r.letters == 0);
        CHECK(r.detected && r.source == same.is);
    }
    // Not sure: nothing is guessed, nothing is written — whatever the target.
    for (const char16_t* unsure : {u"có", u"tôi", u"chó ý", u"Vi\u00D6t", u"Vie\u00E4t Nam", u"Ø100", u"45° ± 0.5°",
                                   u"déjà vu", u"Größe", u"señor", u"où", u"façade", u"5 µm", u"2×4"})
        for (Encoding to : kEncodingOrder) {
            out = u"stale";
            r = convertClipboardText(unsure, autoTo(to), out);
            CHECK(r.status == ConvertStatus::Unsure && out.empty() && r.letters == 0 && r.detected);
        }
    // Plain ASCII is not "unrecognised": no direction changes it.
    for (Encoding to : kEncodingOrder) {
        r = convertClipboardText(u"Plain text, 123.\r\n", autoTo(to), out);
        CHECK(r.status == ConvertStatus::Unchanged && out.empty());
    }
    // Nothing, and too much.
    r = convertClipboardText(u"", autoTo(Encoding::Unicode), out);
    CHECK(r.status == ConvertStatus::NoText && out.empty());
    std::u16string big(kConvertMaxUnits + 1, u'a');
    r = convertClipboardText(big, autoTo(Encoding::Unicode), out);
    CHECK(r.status == ConvertStatus::TooLarge && out.empty());
    // Unicode that is sure, towards a legacy encoding, with no letter that encoding has.
    r = convertClipboardText(u"Größe \u0111", autoTo(Encoding::Unicode), out);
    CHECK(r.status == ConvertStatus::AlreadyTarget && r.source == Encoding::Unicode);
    // Several encodings in one text: Unicode lines among TCVN3 ones. Towards Unicode the
    // TCVN3 lines are converted and the rest is Unicode already; towards a legacy encoding
    // nothing is guessed.
    const std::u16string mixed = u"Đường Lê Lợi\n" + enc(u"Chi tiết móng M1\nBê tông mác 250", Encoding::Tcvn3);
    r = convertClipboardText(mixed, autoTo(Encoding::Unicode), out);
    CHECK(r.status == ConvertStatus::Converted && r.source == Encoding::Tcvn3);
    CHECK_EQ(out, std::u16string(u"Đường Lê Lợi\nChi tiết móng M1\nBê tông mác 250"));
    for (Encoding to : {Encoding::Tcvn3, Encoding::VniWindows}) {
        out = u"stale";
        r = convertClipboardText(mixed, autoTo(to), out);
        CHECK(r.status == ConvertStatus::Unsure && out.empty());
    }
    // A source chosen by hand goes exactly the old way, through the same entry point.
    for (Encoding from : kEncodingOrder)
        for (Encoding to : kEncodingOrder) {
            if (from == to) continue;
            for (const std::u16string* text : {&label, &tcvn3, &vni}) {
                std::u16string a, b;
                const ConvertOutcome x = convertClipboardText(*text, manual(from, to), a);
                const ConvertOutcome y = convertClipboardText(*text, dir(from, to), b);
                CHECK(x.status == y.status && x.letters == y.letters && a == b);
                CHECK(!x.detected && x.source == from);
            }
        }
    // …where the wrong source converts and Tự nhận would not: "có" read as TCVN3.
    r = convertClipboardText(u"có", manual(Encoding::Tcvn3, Encoding::Unicode), out);
    CHECK(r.status == ConvertStatus::Converted && out == u"cú" && !r.detected);
}

// Other languages and the symbols of drawings are never converted by Tự nhận towards
// Unicode (which is what reading them as legacy text would do).
TEST(convert_auto_leaves_other_text_alone) {
    int converted = 0, texts = 0;
    for (const char16_t* s : {u"The quick brown fox", u"où", u"déjà vu", u"Größe", u"señor", u"façade", u"Ø100", u"45°",
                              u"±0.00", u"2×4", u"", u" ", u"J'ai dû boire du thé", u"über Köln für Mädchen",
                              u"El niño está aquí, sí señor", u"torque 50 N·m, gap 5 µm", u"Ø16 × Ø20 × 2×4",
                              u"« Bonjour », dit-il", u"São Paulo não é", u"Jag går på bio så ofta", u"© 2024 ®"}) {
        ++texts;
        for (Encoding to : kEncodingOrder) {
            std::u16string out;
            const ConvertOutcome r = convertClipboardText(s, autoTo(to), out);
            if (r.status == ConvertStatus::Converted && r.source != Encoding::Unicode) ++converted;
            CHECK(out.empty() || r.source == Encoding::Unicode);
        }
        std::u16string out;
        CHECK(convertClipboardText(s, autoTo(Encoding::Unicode), out).status != ConvertStatus::Converted);
    }
    CHECK_EQ(converted, 0);
    CHECK(texts >= 20);
}

// The guard of convert_never_converts_its_own_result_again, with Tự nhận.
TEST(convert_auto_never_converts_its_own_result_again) {
    const std::u16string text = u"Trường Đại học Xây dựng, mặt bằng tầng 2";
    std::u16string first, out;
    ConvertMemory none;
    // Unicode -> TCVN3, recognised as Unicode.
    ConvertOutcome r = convertClipboardText(text, autoTo(Encoding::Tcvn3), first, &none, 41);
    CHECK(r.status == ConvertStatus::Converted && r.source == Encoding::Unicode);
    CHECK_EQ(first, enc(text, Encoding::Tcvn3));
    // Remembered as the direction that was run: from the encoding recognised.
    const ConvertMemory last = rememberConversion(44, dir(r.source, Encoding::Tcvn3), first);
    // The same key again: the clipboard holds our result, in the target encoding.
    out = u"stale";
    r = convertClipboardText(first, autoTo(Encoding::Tcvn3), out, &last, 44);
    CHECK(r.status == ConvertStatus::OwnResult && out.empty() && r.letters == 0);
    // (Without the memory Tự nhận refuses it as well: it is TCVN3 already.)
    r = convertClipboardText(first, autoTo(Encoding::Tcvn3), out);
    CHECK(r.status == ConvertStatus::AlreadyTarget && r.source == Encoding::Tcvn3 && out.empty());
    // The target changed to Unicode: back to the original. A toned capital comes back
    // lowercase from TCVN3 (charset_convert.h), nothing else differs — this text has none.
    r = convertClipboardText(first, autoTo(Encoding::Unicode), out, &last, 44);
    CHECK(r.status == ConvertStatus::Converted && out == text && r.detected && r.source == Encoding::Tcvn3);
    // …or on to the third encoding.
    r = convertClipboardText(first, autoTo(Encoding::VniWindows), out, &last, 44);
    CHECK(r.status == ConvertStatus::Converted && out == enc(text, Encoding::VniWindows) && r.source == Encoding::Tcvn3);

    // Our own result is read as what it IS, not as what it looks like: "chú ý" to TCVN3 is
    // "chó ý", which nothing could tell from Unicode.
    const std::u16string shortText = u"chú ý, số 5";
    std::u16string own;
    r = convertClipboardText(shortText, manual(Encoding::Unicode, Encoding::Tcvn3), own);
    CHECK(r.status == ConvertStatus::Converted);
    CHECK(convertClipboardText(own, autoTo(Encoding::Unicode), out).status == ConvertStatus::Unsure);
    const ConvertMemory m = rememberConversion(7, dir(Encoding::Unicode, Encoding::Tcvn3), own);
    r = convertClipboardText(own, autoTo(Encoding::Unicode), out, &m, 7);
    CHECK(r.status == ConvertStatus::Converted && out == shortText && r.source == Encoding::Tcvn3);
    r = convertClipboardText(own, autoTo(Encoding::Tcvn3), out, &m, 7);
    CHECK(r.status == ConvertStatus::OwnResult && out.empty());
    // Copied again since (another sequence number): somebody's text, recognised or not.
    r = convertClipboardText(own, autoTo(Encoding::Unicode), out, &m, 8);
    CHECK(r.status == ConvertStatus::Unsure && out.empty());
    r = convertClipboardText(first, autoTo(Encoding::Unicode), out, &last, 45);
    CHECK(r.status == ConvertStatus::Converted && out == text && r.source == Encoding::Tcvn3);
    // Windows could not tell the number (0): no memory, recognised from the text.
    r = convertClipboardText(first, autoTo(Encoding::Tcvn3), out, &none, 0);
    CHECK(r.status == ConvertStatus::AlreadyTarget);

    // Every target after every conversion, the result still on the clipboard: refused
    // exactly when the target is the encoding it was written in; otherwise converted from
    // that encoding — and back to where it came from, the original again.
    // (No Ø or × here: they are TCVN3 codes of ỉ and ì, so a text with them does not come
    // back from TCVN3 whoever picks the source — charset_convert.h.)
    const std::u16string sample = u"Đường kính D16 ±0.5°, dày 200 x 300\nTrường Đại học Xây dựng";
    for (Encoding from : kEncodingOrder)
        for (Encoding to : kEncodingOrder) {
            if (from == to) continue;
            const std::u16string source = enc(sample, from);
            std::u16string written;
            r = convertClipboardText(source, autoTo(to), written);
            CHECK(r.status == ConvertStatus::Converted && r.source == from);
            const ConvertMemory mem = rememberConversion(9, dir(r.source, to), written);
            for (Encoding next : kEncodingOrder) {
                r = convertClipboardText(written, autoTo(next), out, &mem, 9);
                CHECK((r.status == ConvertStatus::OwnResult) == (next == to));
                if (next == to) {
                    CHECK(out.empty());
                    continue;
                }
                CHECK(r.status == ConvertStatus::Converted && r.source == to);
                CHECK_EQ(out, enc(sample, next));
            }
            // A source chosen by hand after a Tự nhận conversion: the old guard, unchanged.
            for (Encoding f2 : kEncodingOrder)
                for (Encoding t2 : kEncodingOrder) {
                    if (f2 == t2) continue;
                    r = convertClipboardText(written, manual(f2, t2), out, &mem, 9);
                    CHECK((r.status == ConvertStatus::OwnResult) == (f2 != to));
                }
        }
}

TEST(convert_auto_words) {
    for (int en = 0; en < 2; ++en) {
        setEnglish(en != 0);
        // The pickers and the tray menu.
        CHECK(convertSourceLabel(0) == S::ConvertSourceAuto);
        CHECK(convertSourceLabel(1) == S::EncodingUnicode && convertSourceLabel(2) == S::EncodingTcvn3 &&
              convertSourceLabel(3) == S::EncodingVni);
        CHECK(convertDirectionText(ConvertChoice()) ==
              std::wstring(en ? L"Auto-detect" : L"Tự nhận") + L" \u2192 TCVN3 (ABC)");
        CHECK(convertDirectionText(autoTo(Encoding::Unicode)) == std::wstring(tr(S::ConvertSourceAuto)) + L" \u2192 Unicode");
        CHECK(convertDirectionText(manual(Encoding::VniWindows, Encoding::Unicode)) == L"VNI Windows \u2192 Unicode");
        // The caption of the source row: only while Tự nhận is chosen.
        CHECK(convertSourceCaption(ConvertChoice()) == S::ConvertFromAutoDesc);
        CHECK(convertSourceCaption(manual(Encoding::Unicode, Encoding::Tcvn3)) == S::Count);
        CHECK(std::wcslen(tr(S::ConvertFromAutoDesc)) <= 95 && std::wcslen(tr(S::ConvertAutoToUnicodeDesc)) <= 95);
        for (const wchar_t* e : {L"Unicode", L"TCVN3", L"VNI Windows"})
            CHECK(std::wcsstr(tr(S::ConvertFromAutoDesc), e) != nullptr);
        // The caption under the target: by the target; towards Unicode it does not promise
        // the capitals, which TCVN3 text does not have.
        CHECK(convertNote(autoTo(Encoding::Tcvn3)) == ConvertNote::ToTcvn3);
        CHECK(convertNote(autoTo(Encoding::VniWindows)) == ConvertNote::ToVni);
        CHECK(convertNote(autoTo(Encoding::Unicode)) == ConvertNote::AutoToUnicode);
        CHECK(convertNote(manual(Encoding::Tcvn3, Encoding::Unicode)) == ConvertNote::FromTcvn3);
        CHECK(convertCaption(autoTo(Encoding::Tcvn3)) == S::ConvertToTcvn3Desc);
        CHECK(convertCaption(autoTo(Encoding::VniWindows)) == S::ConvertVniDesc);
        CHECK(convertCaption(autoTo(Encoding::Unicode)) == S::ConvertAutoToUnicodeDesc);
        CHECK(convertCaption(manual(Encoding::VniWindows, Encoding::Unicode)) == S::ConvertToUnicodeDesc);
        CHECK(std::wcsstr(tr(S::ConvertAutoToUnicodeDesc), L"TCVN3") != nullptr);
        // How it ended: one line each, short enough for the toast, every placeholder filled.
        for (Encoding source : kEncodingOrder)
            for (ConvertStatus st : {ConvertStatus::Converted, ConvertStatus::AlreadyTarget, ConvertStatus::Unsure}) {
                ConvertOutcome o;
                o.status = st;
                o.detected = true;
                o.source = source;
                o.letters = 1234;
                const std::wstring line = convertOutcomeText(o);
                CHECK(!line.empty() && line.size() <= 48);
                CHECK(line.find(L"{") == std::wstring::npos);
                if (st != ConvertStatus::Unsure) CHECK(line.find(tr(encodingLabel(source))) != std::wstring::npos);
                if (st == ConvertStatus::Converted) CHECK(line.find(en ? L"1,234" : L"1.234") != std::wstring::npos);
            }
    }
    setEnglish(false);
    ConvertOutcome o;
    o.status = ConvertStatus::Converted;
    o.detected = true;
    o.source = Encoding::Tcvn3;
    o.letters = 7;
    CHECK(convertOutcomeText(o) == L"Đã nhận TCVN3 (ABC), chuyển 7 ký tự.");
    o.source = Encoding::VniWindows;
    o.letters = 200000;
    CHECK(convertOutcomeText(o) == L"Đã nhận VNI Windows, chuyển 200.000 ký tự.");
    o.detected = false;  // a source chosen by hand: the line of before
    CHECK(convertOutcomeText(o) == L"Đã chuyển 200.000 ký tự.");
    o.detected = true;
    o.status = ConvertStatus::AlreadyTarget;
    o.source = Encoding::Tcvn3;
    CHECK(convertOutcomeText(o) == L"Văn bản đã là TCVN3 (ABC), không cần chuyển.");
    o.source = Encoding::Unicode;  // the very words a legacy source chosen by hand gets for Unicode text
    CHECK(convertOutcomeText(o) == L"Văn bản đã là Unicode, không cần chuyển.");
    CHECK(convertOutcomeText(o) == tr(S::ConvertAlreadyUnicode));
    o.status = ConvertStatus::Unsure;
    CHECK(convertOutcomeText(o) == L"Không nhận ra bảng mã nguồn, hãy tự chọn.");
    setEnglish(true);
    CHECK(convertOutcomeText(o) == L"Source encoding unclear. Choose it yourself.");
    o.status = ConvertStatus::AlreadyTarget;
    CHECK(convertOutcomeText(o) == tr(S::ConvertAlreadyUnicode));
    o.source = Encoding::VniWindows;
    CHECK(convertOutcomeText(o) == L"The text is already VNI Windows.");
    o.status = ConvertStatus::Converted;
    o.letters = 200000;
    CHECK(convertOutcomeText(o) == L"From VNI Windows: 200,000 characters converted.");
    setEnglish(false);
}

// "Đảo chiều" swaps two encodings: its row is there only between two encodings.
TEST(convert_auto_settings_rows) {
    auto controls = [](const Settings& s) {
        PageContext open;
        for (bool& e : open.expanded) e = true;
        std::vector<int> ids;
        for (const PageRow& r : settingsPageRows(SettingsPage::Suggestions, s, open))
            if (r.kind == RowKind::Control && r.expander == static_cast<int>(Expander::Convert)) ids.push_back(r.id);
        return ids;
    };
    const std::vector<int> four = {static_cast<int>(PageControl::ConvertFrom), static_cast<int>(PageControl::ConvertTo),
                                   static_cast<int>(PageControl::ConvertRun), static_cast<int>(PageControl::ConvertHotkey)};
    std::vector<int> five = four;
    five.insert(five.begin() + 2, static_cast<int>(PageControl::ConvertSwap));
    Settings s;  // the default: Tự nhận
    CHECK(controls(s) == four);
    for (const char* to : {"unicode", "tcvn3", "vni"}) {
        s.convertFrom = "auto";
        s.convertTo = to;
        CHECK(controls(s) == four);
    }
    s.convertFrom = "unicode";
    s.convertTo = "vni";
    CHECK(controls(s) == five);
    s.convertFrom = "tcvn3";
    s.convertTo = "unicode";
    CHECK(controls(s) == five);
    s.convertFrom = s.convertTo = "vni";  // damaged: the default, Tự nhận
    CHECK(controls(s) == four);
    // The row is still known to the search box; while it is not shown the search leads to
    // the picker that brings it back.
    const PageRow swap = {RowKind::Control, static_cast<int>(PageControl::ConvertSwap), nullptr, 0, false, -1};
    bool known = false;
    for (const PageRow& r : everyRow(SettingsPage::Suggestions, PageContext()))
        if (r.kind == RowKind::Control && r.id == swap.id) known = true;
    CHECK(known);
    const RowPlace hidden = placeOf(swap, Settings(), PageContext());
    CHECK(hidden.page == SettingsPage::Suggestions && hidden.row.kind == RowKind::Control &&
          hidden.row.id == static_cast<int>(PageControl::ConvertFrom));
    Settings two;
    two.convertFrom = "unicode";
    const RowPlace shown = placeOf(swap, two, PageContext());
    CHECK(shown.page == SettingsPage::Suggestions && shown.row.id == swap.id);
    // The source row has a caption of its own now, and the group is found by its new words.
    CHECK(rowText({RowKind::Control, static_cast<int>(PageControl::ConvertFrom), nullptr, 0, false, -1}).desc ==
          S::ConvertFromAutoDesc);
    for (int en = 0; en < 2; ++en) {
        setEnglish(en != 0);
        for (const wchar_t* q : {L"tự nhận", L"tu nhan", L"auto-detect", L"autodetect", L"nhận dạng"}) {
            bool found = false;
            for (const SearchHit& h : searchSettings(q, PageContext()))
                if (h.row.kind == RowKind::Control && h.page == SettingsPage::Suggestions &&
                    h.row.id >= static_cast<int>(PageControl::ConvertFrom) &&
                    h.row.id <= static_cast<int>(PageControl::ConvertHotkey))
                    found = true;
            CHECK(found);
        }
    }
    setEnglish(false);
}
