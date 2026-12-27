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
    // The defaults: Unicode -> TCVN3, no hotkey.
    const Settings s;
    CHECK_EQ(s.convertFrom, std::string("unicode"));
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
        const std::vector<PageRow> shut = settingsPageRows(SettingsPage::Suggestions, Settings(), closed);
        const std::vector<PageRow> rows = settingsPageRows(SettingsPage::Suggestions, Settings(), open);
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
