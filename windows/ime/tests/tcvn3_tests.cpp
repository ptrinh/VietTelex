// "Bảng mã: TCVN3 (ABC)" (core/tcvn3.h, core/tcvn3_sink.h, SessionOptions::tcvn3): the table,
// the capitals that share a code, what is read back, and a typing session that sends TCVN3
// while it works in Unicode — in both output modes, against the real engine.
#include <viettelex/vtx_engine.h>

#include <fstream>
#include <vector>

#include "app_policy.h"
#include "fake_document.h"
#include "session.h"
#include "settings.h"
#include "tcvn3.h"
#include "tcvn3_sink.h"
#include "test.h"

using namespace vtx;
using vtx::test::FakeDocument;

namespace {

// TCVN 5712:1993 VN3 as the ".Vn" fonts draw it: {code, letter}. Written out from the
// TCVN5712-1 charmap (the lowercase letters and the seven capitals with a code), NOT from
// core/tcvn3.cpp — the two lists must agree.
struct Entry {
    uint8_t code;
    char16_t letter;
};
constexpr Entry kTable[] = {
    {0xA1, 0x0102}, {0xA2, 0x00C2}, {0xA3, 0x00CA}, {0xA4, 0x00D4}, {0xA5, 0x01A0}, {0xA6, 0x01AF},
    {0xA7, 0x0110}, {0xA8, 0x0103}, {0xA9, 0x00E2}, {0xAA, 0x00EA}, {0xAB, 0x00F4}, {0xAC, 0x01A1},
    {0xAD, 0x01B0}, {0xAE, 0x0111}, {0xB5, 0x00E0}, {0xB6, 0x1EA3}, {0xB7, 0x00E3}, {0xB8, 0x00E1},
    {0xB9, 0x1EA1}, {0xBB, 0x1EB1}, {0xBC, 0x1EB3}, {0xBD, 0x1EB5}, {0xBE, 0x1EAF}, {0xC6, 0x1EB7},
    {0xC7, 0x1EA7}, {0xC8, 0x1EA9}, {0xC9, 0x1EAB}, {0xCA, 0x1EA5}, {0xCB, 0x1EAD}, {0xCC, 0x00E8},
    {0xCE, 0x1EBB}, {0xCF, 0x1EBD}, {0xD0, 0x00E9}, {0xD1, 0x1EB9}, {0xD2, 0x1EC1}, {0xD3, 0x1EC3},
    {0xD4, 0x1EC5}, {0xD5, 0x1EBF}, {0xD6, 0x1EC7}, {0xD7, 0x00EC}, {0xD8, 0x1EC9}, {0xDC, 0x0129},
    {0xDD, 0x00ED}, {0xDE, 0x1ECB}, {0xDF, 0x00F2}, {0xE1, 0x1ECF}, {0xE2, 0x00F5}, {0xE3, 0x00F3},
    {0xE4, 0x1ECD}, {0xE5, 0x1ED3}, {0xE6, 0x1ED5}, {0xE7, 0x1ED7}, {0xE8, 0x1ED1}, {0xE9, 0x1ED9},
    {0xEA, 0x1EDD}, {0xEB, 0x1EDF}, {0xEC, 0x1EE1}, {0xED, 0x1EDB}, {0xEE, 0x1EE3}, {0xEF, 0x00F9},
    {0xF1, 0x1EE7}, {0xF2, 0x0169}, {0xF3, 0x00FA}, {0xF4, 0x1EE5}, {0xF5, 0x1EEB}, {0xF6, 0x1EED},
    {0xF7, 0x1EEF}, {0xF8, 0x1EE9}, {0xF9, 0x1EF1}, {0xFA, 0x1EF3}, {0xFB, 0x1EF7}, {0xFC, 0x1EF9},
    {0xFD, 0x00FD}, {0xFE, 0x1EF5},
};

// The 134 Vietnamese letters with a mark: 67 lowercase, their capitals in the same order.
const char16_t kLower[] = u"àảãáạăằẳẵắặâầẩẫấậđèẻẽéẹêềểễếệìỉĩíịòỏõóọôồổỗốộơờởỡớợùủũúụưừửữứựỳỷỹýỵ";
const char16_t kUpper[] = u"ÀẢÃÁẠĂẰẲẴẮẶÂẦẨẪẤẬĐÈẺẼÉẸÊỀỂỄẾỆÌỈĨÍỊÒỎÕÓỌÔỒỔỖỐỘƠỜỞỠỚỢÙỦŨÚỤƯỪỬỮỨỰỲỶỸÝỴ";
const char16_t kOwnCapital[] = u"ĂÂÊÔƠƯĐ";  // the only capitals with a code of their own

uint8_t wantCode(char16_t letter) {
    for (const Entry& e : kTable)
        if (e.letter == letter) return e.code;
    return 0;
}

bool ownCapital(char16_t c) { return std::u16string(kOwnCapital).find(c) != std::u16string::npos; }

std::u16string codes(std::initializer_list<int> units) {
    std::u16string s;
    for (int u : units) s.push_back(static_cast<char16_t>(u));
    return s;
}

}  // namespace

// ---------------------------------------------------------------- the table

TEST(tcvn3_table_matches_the_standard) {
    CHECK_EQ(sizeof(kTable) / sizeof(kTable[0]), size_t(74));
    for (const Entry& e : kTable) {
        CHECK_EQ(int(tcvn3::codeOf(e.letter)), int(e.code));
        CHECK_EQ(int(tcvn3::letterOf(e.code)), int(e.letter));
        CHECK_EQ(int(tcvn3::encodeUnit(e.letter)), int(e.code));
        CHECK_EQ(int(tcvn3::decodeUnit(static_cast<char16_t>(e.code))), int(e.letter));
    }
    // No other byte reads back as a letter.
    int defined = 0;
    for (int b = 0; b < 256; ++b) {
        if (!tcvn3::letterOf(static_cast<uint8_t>(b))) {
            CHECK_EQ(int(tcvn3::decodeUnit(static_cast<char16_t>(b))), b);
            continue;
        }
        ++defined;
        CHECK(b >= 0xA1 && b <= 0xFE);
    }
    CHECK_EQ(defined, 74);
}

TEST(tcvn3_all_134_letters_have_a_code) {
    const std::u16string lower = kLower, upper = kUpper;
    CHECK_EQ(lower.size(), size_t(67));
    CHECK_EQ(upper.size(), size_t(67));
    int shared = 0;
    for (size_t i = 0; i < lower.size(); ++i) {
        const uint8_t code = wantCode(lower[i]);
        CHECK(code >= 0xA8);  // every lowercase letter is in the standard's table
        CHECK_EQ(int(tcvn3::codeOf(lower[i])), int(code));
        CHECK(!tcvn3::sharesLowercaseCode(lower[i]));
        CHECK_EQ(int(tcvn3::foldUnit(lower[i])), int(lower[i]));
        if (ownCapital(upper[i])) {
            // Ă Â Ê Ô Ơ Ư Đ: their own code, read back as the capital.
            const uint8_t own = wantCode(upper[i]);
            CHECK(own >= 0xA1 && own <= 0xA7);
            CHECK_EQ(int(tcvn3::codeOf(upper[i])), int(own));
            CHECK(!tcvn3::sharesLowercaseCode(upper[i]));
            CHECK_EQ(int(tcvn3::foldUnit(upper[i])), int(upper[i]));
        } else {
            // A capital with a tone mark: the lowercase code (an all-caps font draws the capital).
            ++shared;
            CHECK_EQ(int(tcvn3::codeOf(upper[i])), int(code));
            CHECK(tcvn3::sharesLowercaseCode(upper[i]));
            CHECK_EQ(int(tcvn3::foldUnit(upper[i])), int(lower[i]));
            CHECK_EQ(int(tcvn3::decodeUnit(tcvn3::encodeUnit(upper[i]))), int(lower[i]));
        }
    }
    CHECK_EQ(shared, 60);
}

TEST(tcvn3_ascii_and_other_characters_are_untouched) {
    for (int c = 0; c < 0xA1; ++c) {
        const char16_t u = static_cast<char16_t>(c);
        CHECK_EQ(int(tcvn3::codeOf(u)), 0);
        CHECK_EQ(int(tcvn3::encodeUnit(u)), c);
        CHECK_EQ(int(tcvn3::decodeUnit(u)), c);
        CHECK_EQ(int(tcvn3::foldUnit(u)), c);
    }
    // Not Vietnamese letters: sent as they are (arrows, the dong sign, CJK, a surrogate pair).
    const std::u16string other = u"→₫“”…中\U0001F600ŀ";
    CHECK_EQ(tcvn3::encode(other), other);
    CHECK_EQ(tcvn3::decode(other), other);
    CHECK_EQ(tcvn3::fold(other), other);
    // Every unit of the BMP: one unit in, one unit out, and only Vietnamese letters change.
    int changed = 0;
    for (int c = 0; c < 0x10000; ++c) {
        const char16_t u = static_cast<char16_t>(c);
        if (tcvn3::encodeUnit(u) != u) {
            ++changed;
            CHECK(tcvn3::encodeUnit(u) >= 0x00A1 && tcvn3::encodeUnit(u) <= 0x00FE);
        }
    }
    CHECK_EQ(changed, 133);  // 134 letters; "ý" (U+00FD) has code FD: the same unit either way
    CHECK_EQ(int(tcvn3::encodeUnit(u'ý')), 0x00FD);
}

TEST(tcvn3_words) {
    // "tiếng Việt": ế = D5, ệ = D6.
    CHECK_EQ(tcvn3::encode(u"tiếng Việt"), codes({'t', 'i', 0xD5, 'n', 'g', ' ', 'V', 'i', 0xD6, 't'}));
    CHECK_EQ(tcvn3::decode(codes({'t', 'i', 0xD5, 'n', 'g', ' ', 'V', 'i', 0xD6, 't'})), std::u16string(u"tiếng Việt"));
    // "ĐƯỜNG": Đ = A7, Ư = A6, Ờ has no code -> ờ = EA.
    CHECK_EQ(tcvn3::encode(u"ĐƯỜNG"), codes({0xA7, 0xA6, 0xEA, 'N', 'G'}));
    CHECK_EQ(tcvn3::decode(codes({0xA7, 0xA6, 0xEA, 'N', 'G'})), std::u16string(u"ĐƯờNG"));
    CHECK_EQ(tcvn3::fold(u"ĐƯỜNG"), std::u16string(u"ĐƯờNG"));
    CHECK_EQ(tcvn3::encode(u"đường"), codes({0xAE, 0xAD, 0xEA, 'n', 'g'}));
    CHECK_EQ(tcvn3::encode(u"Ấn Độ"), codes({0xCA, 'n', ' ', 0xA7, 0xE9}));
    // Same length always.
    CHECK_EQ(tcvn3::encode(u"Nguyễn Thị Ánh Tuyết").size(), std::u16string(u"Nguyễn Thị Ánh Tuyết").size());
}

// What the session holds (folded text) is exactly what it reads back after sending it: the
// basis of every "is the screen still what I typed" comparison.
TEST(tcvn3_folded_text_round_trips) {
    for (int c = 0; c < 0x10000; ++c) {
        const char16_t u = static_cast<char16_t>(c);
        const char16_t f = tcvn3::foldUnit(u);
        CHECK_EQ(int(tcvn3::decodeUnit(tcvn3::encodeUnit(f))), int(f));
        CHECK_EQ(int(tcvn3::foldUnit(f)), int(f));                   // folding twice changes nothing
        CHECK_EQ(int(tcvn3::encodeUnit(f)), int(tcvn3::encodeUnit(u)));  // and sends the same unit
    }
    // What is read off a TCVN3 screen is written back unchanged.
    for (const Entry& e : kTable) {
        const char16_t on = static_cast<char16_t>(e.code);
        CHECK_EQ(int(tcvn3::encodeUnit(tcvn3::decodeUnit(on))), int(on));
    }
    // A character that is no Vietnamese letter but sits on a TCVN3 code reads back as that
    // letter: the session holds it that way from the start ("©" U+00A9 = the code of "â").
    CHECK_EQ(int(tcvn3::foldUnit(u'©')), int(u'â'));
    CHECK_EQ(int(tcvn3::encodeUnit(u'©')), 0xA9);
}

// ---------------------------------------------------------------- the case of a word read back

TEST(tcvn3_resolve_case) {
    auto resolved = [](const char16_t* onScreen, const char16_t* want) {
        std::u16string w = tcvn3::decode(tcvn3::encode(onScreen));  // as read back
        const bool ok = tcvn3::resolveCase(w);
        if (!ok) return false;
        CHECK_EQ(w, std::u16string(want));
        return true;
    };
    auto ambiguous = [](const char16_t* typed) {
        std::u16string w = tcvn3::decode(tcvn3::encode(typed));
        const std::u16string read = w;
        const bool ok = tcvn3::resolveCase(w);
        CHECK_EQ(w, read);  // left as read
        return !ok;
    };
    // Nothing toned: the case is on screen.
    CHECK(resolved(u"chao", u"chao"));
    CHECK(resolved(u"CHAO", u"CHAO"));
    CHECK(resolved(u"Đông", u"Đông"));
    CHECK(resolved(u"ĐÔNG", u"ĐÔNG"));
    // Lowercase first letter: lowercase throughout.
    CHECK(resolved(u"việt", u"việt"));
    CHECK(resolved(u"đường", u"đường"));
    // Capital first letter, a lowercase letter later: only the first is a capital.
    CHECK(resolved(u"Việt", u"Việt"));
    CHECK(resolved(u"Đường", u"Đường"));
    CHECK(resolved(u"Nguyễn", u"Nguyễn"));
    // Capital first letter, capitals later: the toned letters are capitals too.
    CHECK(resolved(u"VIỆT", u"VIỆT"));
    CHECK(resolved(u"ĐƯỜNG", u"ĐƯỜNG"));
    CHECK(resolved(u"NGUYỄN", u"NGUYỄN"));
    // A toned first letter followed by capitals.
    CHECK(resolved(u"ÁO", u"ÁO"));
    CHECK(resolved(u"ẤN", u"ẤN"));
    // Cannot tell: the toned letter is all there is to go by, or it comes first.
    CHECK(ambiguous(u"Từ"));
    CHECK(ambiguous(u"TỪ"));   // the same bytes as "Từ"
    CHECK_EQ(tcvn3::encode(u"Từ"), tcvn3::encode(u"TỪ"));
    CHECK(ambiguous(u"ấn"));
    CHECK(ambiguous(u"Ấn"));
    CHECK(ambiguous(u"ở"));
    CHECK(ambiguous(u"Ở"));
    CHECK(ambiguous(u"áo"));
    CHECK(ambiguous(u"Áo"));
    CHECK(ambiguous(u"LÝ"));
    // Mixed case after a capital: no rule.
    CHECK(ambiguous(u"McĐỗ"));
    // Digits and punctuation have no case.
    CHECK(resolved(u"5việt", u"5việt"));
    std::u16string empty;
    CHECK(tcvn3::resolveCase(empty));
}

// ---------------------------------------------------------------- ANSI windows

TEST(tcvn3_ansi_window_gets_the_byte) {
    // A Unicode window (no map): the unit itself.
    CHECK_EQ(int(tcvn3::unitForWindow(0x00E3, nullptr)), 0x00E3);
    // Code page 1252 decodes A1…FE to the same code points: nothing changes.
    const tcvn3::AnsiMap western = tcvn3::makeAnsiMap([](uint8_t b) { return static_cast<char16_t>(b); });
    for (const Entry& e : kTable)
        CHECK_EQ(int(tcvn3::unitForWindow(tcvn3::encodeUnit(e.letter), &western)), int(e.code));
    // Code page 1258 (the Vietnamese keyboard layout): fourteen bytes are other characters there
    // — the window gets the TCVN3 byte only when THAT character is sent.
    struct Cp1258 {
        uint8_t byte;
        char16_t unit;
    };
    const Cp1258 viet[] = {{0xC3, 0x0102}, {0xCC, 0x0300}, {0xD0, 0x0110}, {0xD2, 0x0309}, {0xD5, 0x01A0},
                           {0xDD, 0x01AF}, {0xDE, 0x0303}, {0xE3, 0x0103}, {0xEC, 0x0301}, {0xF0, 0x0111},
                           {0xF2, 0x0323}, {0xF5, 0x01A1}, {0xFD, 0x01B0}, {0xFE, 0x20AB}};
    const tcvn3::AnsiMap vietnamese = tcvn3::makeAnsiMap([&viet](uint8_t b) {
        for (const Cp1258& p : viet)
            if (p.byte == b) return p.unit;
        return static_cast<char16_t>(b);
    });
    CHECK_EQ(int(tcvn3::unitForWindow(tcvn3::encodeUnit(u'è'), &vietnamese)), 0x0300);  // byte CC
    CHECK_EQ(int(tcvn3::unitForWindow(tcvn3::encodeUnit(u'ó'), &vietnamese)), 0x0103);  // byte E3
    CHECK_EQ(int(tcvn3::unitForWindow(tcvn3::encodeUnit(u'ế'), &vietnamese)), 0x01A0);  // byte D5
    CHECK_EQ(int(tcvn3::unitForWindow(tcvn3::encodeUnit(u'ỵ'), &vietnamese)), 0x20AB);  // byte FE
    CHECK_EQ(int(tcvn3::unitForWindow(tcvn3::encodeUnit(u'á'), &vietnamese)), 0x00B8);  // same in both
    // ASCII and anything outside A1…FE never go through the map.
    CHECK_EQ(int(tcvn3::unitForWindow(u'a', &vietnamese)), int(u'a'));
    CHECK_EQ(int(tcvn3::unitForWindow(0x202F, &vietnamese)), 0x202F);
    CHECK_EQ(int(tcvn3::unitForWindow(0x00FF, &vietnamese)), 0x00FF);
    // A byte the code page does not define (0 in the map): the unit as it is.
    const tcvn3::AnsiMap holes = tcvn3::makeAnsiMap([](uint8_t) { return char16_t(0); });
    CHECK_EQ(int(tcvn3::unitForWindow(0x00D5, &holes)), 0x00D5);
}

// Which code page an ANSI window converts typed characters with: the one of the keyboard
// LAYOUT, not of the input language. Hands-on, Windows 11 (2026-12): under VietTelex's own
// keyboard (Vietnamese language, US layout: 0409042A) "tiếng" arrived as 74 69 4F 6E 67 when
// the table was built for 1258 — U+01A0 has no place in 1252 and became "O".
TEST(tcvn3_ansi_code_page_follows_the_layout) {
    const auto none = [](uint16_t) { return uint16_t(0); };
    CHECK_EQ(int(tcvn3::ansiLanguageOfKeyboard(0x04090409u, none)), 0x0409);  // English, US: 1252
    CHECK_EQ(int(tcvn3::ansiLanguageOfKeyboard(0x0409042Au, none)), 0x0409);  // Vietnamese, US layout: 1252
    CHECK_EQ(int(tcvn3::ansiLanguageOfKeyboard(0x042A042Au, none)), 0x042A);  // Vietnamese layout: 1258
    CHECK_EQ(int(tcvn3::ansiLanguageOfKeyboard(0x04190419u, none)), 0x0419);  // Russian: 1251
    CHECK_EQ(int(tcvn3::ansiLanguageOfKeyboard(0x040C042Au, none)), 0x040C);  // Vietnamese, French layout
    // A layout with a "Layout Id" (high word Fxxx): the language it is registered under.
    const auto dvorak = [](uint16_t id) { return uint16_t(id == 0x002 ? 0x0409 : 0); };
    CHECK_EQ(int(tcvn3::ansiLanguageOfKeyboard(0xF002042Au, dvorak)), 0x0409);
    CHECK_EQ(int(tcvn3::ansiLanguageOfKeyboard(0xF0020409u, dvorak)), 0x0409);
    CHECK_EQ(int(tcvn3::ansiLanguageOfKeyboard(0xF0C1042Au, dvorak)), 0x042A);  // unknown id: the language
    // An IME's handle, or no layout word at all: the language.
    CHECK_EQ(int(tcvn3::ansiLanguageOfKeyboard(0xE0010411u, none)), 0x0411);
    CHECK_EQ(int(tcvn3::ansiLanguageOfKeyboard(0x0000042Au, none)), 0x042A);
}

// An ANSI window types English only with Unicode output (as always); with TCVN3 the TIP hands
// it to the hook.
TEST(tcvn3_ansi_window_goes_to_the_hook) {
    ContextInfo c;
    c.hasContext = true;
    c.unicodeWindow = false;
    CHECK(classifyContext(c) == HostText::Literal);  // the TIP itself types nothing there
    CHECK(!ansiWindowGoesToHook(false, c));
    CHECK(ansiWindowGoesToHook(true, c));
    ContextInfo unicode = c;
    unicode.unicodeWindow = true;
    CHECK(!ansiWindowGoesToHook(true, unicode));
    ContextInfo disabled = c;
    disabled.keyboardDisabled = true;
    CHECK(!ansiWindowGoesToHook(true, disabled));
    ContextInfo readOnly = c;
    readOnly.readOnly = true;
    CHECK(!ansiWindowGoesToHook(true, readOnly));
    ContextInfo none = c;
    none.hasContext = false;
    CHECK(!ansiWindowGoesToHook(true, none));
}

// What reads the text around the caret by itself is off while TCVN3 is on.
TEST(tcvn3_switches_off_what_reads_the_screen) {
    const tcvn3::Features unicode = tcvn3::featuresFor(false);
    CHECK(unicode.caretHints && unicode.wordPrediction && unicode.retroEnglish);
    const tcvn3::Features legacy = tcvn3::featuresFor(true);
    CHECK(!legacy.caretHints && !legacy.wordPrediction && !legacy.retroEnglish);
}

// The same text service object activated again (Win+Space to another keyboard and back, the
// window left in between): its old request no longer stands — hands-on (2026-12) the ANSI
// window got raw keys ("nuwowcs") because nothing was asked again.
TEST(tcvn3_handover_asked_again_after_reactivation) {
    CHECK(handoverAskStands(true, 1, 1));    // asked in this activation: still waiting for the ack
    CHECK(!handoverAskStands(true, 1, 2));   // asked before the keyboard was switched away
    CHECK(!handoverAskStands(false, 1, 1));  // nothing asked
    CHECK(!handoverAskStands(false, 0, 0));
}

// Settings is ours: what is typed there (a shortcut, a search) must be Unicode — hands-on
// (2026-12) "notepad.exe" typed into the app list came out "notepad.Ô".
TEST(tcvn3_own_windows_stay_unicode) {
    CHECK(tcvn3::appliesTo(true, false));
    CHECK(!tcvn3::appliesTo(true, true));
    CHECK(!tcvn3::appliesTo(false, false));
    CHECK(!tcvn3::appliesTo(false, true));
    CHECK(tcvn3::isOwnExe("viettelex.exe"));
    CHECK(!tcvn3::isOwnExe("notepad.exe"));
    CHECK(!tcvn3::isOwnExe("viettelexsetuphelper.exe"));
    CHECK(!tcvn3::isOwnExe(""));
}

// ---------------------------------------------------------------- the setting

TEST(tcvn3_setting_snapshot_bit) {
    size_t n = 0;
    const BoolKey* keys = boolKeys(&n);
    CHECK(n >= 36);
    CHECK_EQ(std::string(keys[34].name), std::string("adminAtStartup"));
    CHECK_EQ(std::string(keys[35].name), std::string("outputTcvn3"));  // appended: bit 35
    Settings d;
    CHECK(!d.outputTcvn3);  // Unicode unless asked
    Settings s;
    s.outputTcvn3 = true;
    s.appModes["game.exe"] = AppMode::HookFallback;
    std::vector<uint8_t> b = serialize(s);
    Settings r;
    CHECK(deserialize(b.data(), b.size(), r));
    CHECK(r.outputTcvn3);
    CHECK(r == s);
    CHECK(!(r == d));
    Settings off = s;
    off.outputTcvn3 = false;
    b = serialize(off);
    CHECK(deserialize(b.data(), b.size(), r));
    CHECK(!r.outputTcvn3);
    // A 35-bool snapshot (older VietTelex.exe): the bit keeps its default, the rest is read.
    b = serialize(s);
    b[6] = 35;
    b[7] = 0;
    CHECK(deserialize(b.data(), b.size(), r));
    CHECK(!r.outputTcvn3);
    CHECK_EQ(r.appModes.size(), size_t(1));
    // The encoding changes no engine flag: the engine keeps composing Unicode.
    CHECK_EQ(s.engineFlags(), off.engineFlags());
}

// ---------------------------------------------------------------- the sink

TEST(tcvn3_sink_encodes_writes_and_decodes_reads) {
    FakeDocument doc;
    Tcvn3Sink sink(doc);
    CHECK(sink.replaceBeforeCaret(u"", u"Việt"));
    CHECK_EQ(doc.text, codes({'V', 'i', 0xD6, 't'}));
    CHECK_EQ(sink.textBeforeCaret(10), std::u16string(u"Việt"));
    CHECK(sink.appTextEndsWith(u"ệt") != AppView::Lacks);
    // The expected text is compared in the field's encoding.
    CHECK(sink.replaceBeforeCaret(u"ệt", u"ết"));
    CHECK_EQ(doc.text, codes({'V', 'i', 0xD5, 't'}));
    CHECK(!sink.replaceBeforeCaret(u"ệt", u"x"));  // not what is there
    CHECK_EQ(doc.text, codes({'V', 'i', 0xD5, 't'}));
    // A composition holds the codes too (the app draws it in its own font).
    doc.setText(u"");
    CHECK(sink.setComposition(u"đường", 0, false));
    CHECK(sink.compositionActive());
    CHECK_EQ(doc.text, codes({0xAE, 0xAD, 0xEA, 'n', 'g'}));
    std::u16string held;
    if (sink.compositionText(held)) CHECK_EQ(held, std::u16string(u"đường"));
    sink.endComposition(u"ĐƯỜNG ");
    CHECK(!sink.compositionActive());
    CHECK_EQ(doc.text, codes({0xA7, 0xA6, 0xEA, 'N', 'G', ' '}));
    doc.caret = doc.anchor = 1;
    CHECK_EQ(int(sink.charAfterCaret()), int(u'Ư'));
}

// ---------------------------------------------------------------- a typing session

namespace {

constexpr char kLeft = '\x01';

// SessionOptions::log is a plain function: the session under test writes here.
std::string* gLog = nullptr;
void logLine(const char* m) {
    if (gLog) *gLog += std::string(m) + "\n";
}

struct Rig {
    Settings settings;
    TypingSession s;
    FakeDocument doc;
    std::string log;
    explicit Rig(OutputMode m, bool tcvn3 = true) {
        settings.outputTcvn3 = tcvn3;
        s.setOutputMode(m);
        apply();
    }
    void apply() {
        SessionOptions o;
        // As the TIP configures it (text_service.cpp applyConfig): no retro rewrite with TCVN3.
        o.engineFlags = settings.engineFlags();
        if (!tcvn3::featuresFor(settings.outputTcvn3).retroEnglish)
            o.engineFlags &= ~static_cast<uint32_t>(VTX_RETRO_ENGLISH);
        o.autoRestore = settings.autoRestore;
        o.reEditWord = settings.reEditWord;
        o.underlineMisspelled = settings.underlineMisspelled;
        o.shortcuts = &settings.shortcuts;
        o.tcvn3 = settings.outputTcvn3;
        o.log = logLine;
        gLog = &log;
        s.configure(o);
    }
    void send(const KeyInput& k) {
        const bool wanted = s.wantsKey(k);
        if (!wanted) s.noteKeyPassedBy(k);
        const bool eaten = wanted && s.handleKey(k, doc);
        if (!eaten) {
            CHECK(!doc.comp);
            switch (k.kind) {
                case KeyKind::Char: doc.appInsert(static_cast<char16_t>(k.ch)); break;
                case KeyKind::Backspace: doc.appBackspace(); break;
                case KeyKind::Boundary: doc.appInsert(u'\n'); break;
                case KeyKind::Navigation:
                    if (doc.caret) doc.caret = doc.anchor = doc.caret - 1;
                    s.reset();
                    break;
                default: break;
            }
        }
        // The word the session holds is on screen, in the field's encoding.
        if (s.wordActive()) {
            const std::u16string w = s.shownOnScreen();
            CHECK(doc.caret >= w.size() && doc.text.compare(doc.caret - w.size(), w.size(), w) == 0);
            CHECK_EQ(w.size(), s.shown().size());
        }
    }
    void key(char c) {
        KeyInput k;
        if (c == '\b') k.kind = KeyKind::Backspace;
        else if (c == '\n') k.kind = KeyKind::Boundary;
        else if (c == kLeft) k.kind = KeyKind::Navigation;
        else { k.kind = KeyKind::Char; k.ch = static_cast<unsigned char>(c); }
        send(k);
    }
    void type(const char* keys) {
        for (const char* p = keys; *p; ++p) key(*p);
    }
    // The field holds TCVN3 text (typed earlier, or by another program).
    void setScreen(const char16_t* unicode) { doc.setText(tcvn3::encode(unicode)); }
    bool has(const char* what) const { return log.find(what) != std::string::npos; }
};

// Typed with TCVN3 on, the field holds the codes of `want`.
void typesAs(const char* keys, const char16_t* want) {
    for (OutputMode m : {OutputMode::Composition, OutputMode::InPlace}) {
        Rig r(m);
        r.type(keys);
        CHECK_EQ(r.doc.text, tcvn3::encode(want));
        CHECK(!r.doc.comp || r.s.wordActive());
    }
}

}  // namespace

TEST(tcvn3_session_types_codes) {
    for (OutputMode m : {OutputMode::Composition, OutputMode::InPlace}) {
        Rig r(m);
        r.type("tieengs Vieetj ");
        CHECK_EQ(r.doc.text, codes({'t', 'i', 0xD5, 'n', 'g', ' ', 'V', 'i', 0xD6, 't', ' '}));
        // Unicode stays the default and is untouched by all of this.
        Rig u(m, false);
        u.type("tieengs Vieetj ");
        CHECK_EQ(u.doc.text, std::u16string(u"tiếng Việt "));
        CHECK_EQ(u.s.shownOnScreen(), u.s.shown());
    }
    typesAs("xin chaof cacs banj.", u"xin chào các bạn.");
    typesAs("dduwowngf ", u"đường ");
    typesAs("google windows ", u"google windows ");  // English: restored, nothing to encode
}

TEST(tcvn3_session_capitals) {
    for (OutputMode m : {OutputMode::Composition, OutputMode::InPlace}) {
        Rig r(m);
        r.type("DDUWOWNGF ");
        // Đ and Ư have a capital code; Ờ goes out as ờ (EA) — an all-caps font draws it.
        CHECK_EQ(r.doc.text, codes({0xA7, 0xA6, 0xEA, 'N', 'G', ' '}));
    }
    typesAs("VIEETJ NAM ", u"VIỆT NAM ");
    typesAs("AAns DDooj ", u"Ấn Độ ");
    // The word in progress keeps its real case in the engine: later keys still see capitals.
    for (OutputMode m : {OutputMode::Composition, OutputMode::InPlace}) {
        Rig r(m);
        r.type("AAS");
        CHECK_EQ(r.s.shown(), std::u16string(u"ấ"));      // what the screen reads back as
        CHECK_EQ(r.doc.text, codes({0xCA}));
        r.type("z");                                        // tone removed: the capital returns
        CHECK_EQ(r.doc.text, codes({0xA2}));               // Â has its own code
        CHECK_EQ(r.s.shown(), std::u16string(u"Â"));
    }
}

TEST(tcvn3_session_composition_holds_codes) {
    Rig r(OutputMode::Composition);
    r.type("vieetj");
    CHECK(r.doc.comp);
    CHECK_EQ(r.doc.text, codes({'v', 'i', 0xD6, 't'}));
    CHECK_EQ(r.s.shown(), std::u16string(u"việt"));
    CHECK_EQ(r.s.shownOnScreen(), codes({'v', 'i', 0xD6, 't'}));
    r.type(" ");
    CHECK(!r.doc.comp);
    CHECK_EQ(r.doc.text, codes({'v', 'i', 0xD6, 't', ' '}));
}

TEST(tcvn3_session_backspace) {
    typesAs("vieetj\b", u"việ");
    typesAs("khoo\b\b\ba", u"a");
    typesAs("DDUWOWNGF\b\b", u"ĐƯỜ");
}

// ⌫ back into the word just typed: the engine's own record, compared with the decoded screen.
TEST(tcvn3_session_reopen_after_space) {
    typesAs("thays \ba", u"thấy");
    typesAs("hoc \bj", u"học");
    typesAs("VIEETJ \bs", u"VIẾT");
    typesAs("Tuwf \bs", u"Tứ");  // the engine knows the case: no guess needed here
}

// The hook's ⌫ re-open (blind): the text it kept is the session's (folded) commit text.
TEST(tcvn3_session_reopen_committed_blind) {
    Rig r(OutputMode::InPlace);
    r.type("TOANS ");
    const std::u16string raw = r.s.lastCommitRaw(), text = r.s.lastCommitText();
    CHECK_EQ(text, std::u16string(u"TOáN"));  // as it reads back
    r.doc.appBackspace();
    CHECK(r.s.reopenCommitted(raw.data(), int(raw.size()), text.data(), int(text.size())));
    CHECK(r.s.wordActive());
    r.type("F");
    CHECK_EQ(r.doc.text, tcvn3::encode(u"TOÀN"));
}

// "Sửa dấu từ đã gõ": the word before the caret is read back and decoded.
TEST(tcvn3_session_reedit_reads_codes) {
    for (OutputMode m : {OutputMode::Composition, OutputMode::InPlace}) {
        {
            Rig r(m);
            r.setScreen(u"xin chao");
            r.type("f ");
            CHECK_EQ(r.doc.text, tcvn3::encode(u"xin chào "));
        }
        {  // a toned word, lowercase
            Rig r(m);
            r.setScreen(u"việt");
            r.type("s ");
            CHECK_EQ(r.doc.text, tcvn3::encode(u"viết "));
        }
        {  // capital first letter, the rest lowercase: certain
            Rig r(m);
            r.setScreen(u"Việt");
            r.type("s ");
            CHECK_EQ(r.doc.text, tcvn3::encode(u"Viết "));
        }
        {  // all capitals: the toned letter is a capital too — removing the tone shows it
            Rig r(m);
            r.setScreen(u"ẤN");
            CHECK_EQ(r.doc.text, codes({0xCA, 'N'}));  // on screen: the code of "ấ"
            r.type("z ");
            CHECK_EQ(r.doc.text, codes({0xA2, 'N', ' '}));  // Â (A2), not â (A9)
        }
        {
            Rig r(m);
            r.setScreen(u"TOÁN");
            r.type("z ");
            CHECK_EQ(r.doc.text, std::u16string(u"TOAN "));
        }
    }
}

// A word whose case cannot be read back is left alone: the key types an ordinary letter.
TEST(tcvn3_session_reedit_refused_when_case_is_unknown) {
    for (OutputMode m : {OutputMode::Composition, OutputMode::InPlace}) {
        for (const char16_t* word : {u"Từ", u"TỪ", u"ấn", u"Ấn", u"ở"}) {
            Rig r(m);
            r.setScreen(word);
            const std::u16string before = r.doc.text;
            r.type("z");
            CHECK(r.has("TCVN3: the case of the word before the caret cannot be read back"));
            r.type(" ");
            CHECK_EQ(r.doc.text, before + u"z ");
        }
        // The same words in Unicode are re-edited as ever.
        Rig u(m, false);
        u.doc.setText(u"Ấn");
        u.type("z ");
        CHECK_EQ(u.doc.text, std::u16string(u"Ân "));
        // Never the text in the log.
        Rig r(m);
        r.setScreen(u"Từ");
        r.type("z");
        CHECK(r.log.find("T\xE1\xBB\xAB") == std::string::npos);
    }
}

// ⌫ right after a restore-to-English puts the Vietnamese back.
TEST(tcvn3_session_restore_undo) {
    for (OutputMode m : {OutputMode::Composition, OutputMode::InPlace}) {
        Rig r(m);
        r.type("NAS ");
        CHECK_EQ(r.doc.text, std::u16string(u"NAS "));
        CHECK(r.s.restoreUndoArmed());
        r.key('\b');
        CHECK_EQ(r.doc.text, tcvn3::encode(u"NÁ "));
        CHECK_EQ(r.s.restoreUndoCount(), 1);
        r.key('\b');
        CHECK_EQ(r.doc.text, tcvn3::encode(u"NÁ"));
    }
}

// Gõ tắt: what a shortcut expands to is typed text like any other.
TEST(tcvn3_session_shortcut_expansion_is_encoded) {
    for (OutputMode m : {OutputMode::Composition, OutputMode::InPlace}) {
        Rig r(m);
        r.settings.shortcuts[u"vn"] = u"Việt Nam";
        r.settings.shortcuts[u"=>"] = u"⟶";
        r.apply();
        r.type("vn ");
        CHECK_EQ(r.doc.text, tcvn3::encode(u"Việt Nam "));
        r.type("=> ");
        CHECK_EQ(r.doc.text, tcvn3::encode(u"Việt Nam ⟶ "));
    }
}

// A field that refuses the edit, or shows something else: no wrong text, no loop.
TEST(tcvn3_session_screen_differs) {
    // Unicode text already in the field ("việt" typed before the setting was on): its "ệ" is
    // not a TCVN3 code. In place the edit is checked against the field and refused — the key
    // is an ordinary letter; a composition takes the word over and types it in TCVN3.
    {
        Rig r(OutputMode::InPlace);
        r.doc.setText(u"việt");
        r.type("s ");
        CHECK_EQ(r.doc.text, std::u16string(u"việts "));
        Rig c(OutputMode::Composition);
        c.doc.setText(u"việt");
        c.type("s ");
        CHECK_EQ(c.doc.text, tcvn3::encode(u"viết "));
        CHECK(!c.doc.comp);
    }
    Rig r(OutputMode::InPlace);
    r.type("vie");
    r.doc.refuseReplace = true;
    r.type("etj ");
    CHECK(!r.s.wordActive());
    CHECK(!r.doc.comp);
}

// Switching the encoding drops the word in progress (it is held in the other form).
TEST(tcvn3_session_setting_change_mid_word) {
    Rig r(OutputMode::InPlace);
    r.type("vieetj");
    CHECK(r.s.wordActive());
    r.settings.outputTcvn3 = false;
    r.apply();
    CHECK(!r.s.wordActive());
    r.type(" vieetj ");
    CHECK_EQ(r.doc.text, tcvn3::encode(u"việt") + u" việt ");
}

// ---------------------------------------------------------------- person typing, both encodings
//
// TelexCore/Corpus/typing-scripts.tsv (typos fixed with ⌫, the caret jumping, Việt/Anh switched
// mid-sentence…) played twice with the same options: a Unicode field and a TCVN3 field. After
// every key the word the session holds is on screen; at the end the TCVN3 field holds exactly
// the codes of the Unicode one — unless a re-edit was refused because the case of the word
// could not be read back (logged; few).

namespace {

struct Player {
    Settings settings;
    TypingSession s;
    FakeDocument doc;
    bool tcvn3;
    bool vietnamese = true;
    std::string log;
    std::string broken;

    Player(OutputMode m, const std::string& config, bool teencode, bool legacy) : tcvn3(legacy) {
        settings.teencode = teencode;
        settings.vniMode = config == "vni";
        settings.contextualEnglish = config != "no-context";
        settings.englishByFrequency = config == "freq" || config == "retro-freq";
        SessionOptions o;
        // Both fields: what TCVN3 leaves on (no retro rewrite), so the two are comparable.
        o.engineFlags = settings.engineFlags() & ~static_cast<uint32_t>(VTX_RETRO_ENGLISH);
        o.autoRestore = settings.autoRestore;
        o.reEditWord = settings.reEditWord;
        o.tcvn3 = legacy;
        o.log = logLine;
        s.setOutputMode(m);
        s.configure(o);
    }
    void fail(const char* what) {
        if (broken.empty()) broken = what;
    }
    bool caseRefused() const { return log.find("TCVN3: the case") != std::string::npos; }
    // What the app (or the user with Vietnamese off) puts in the field, in the field's encoding.
    void appInsert(char16_t c) { doc.appInsert(tcvn3 ? tcvn3::encodeUnit(c) : c); }
    void send(const KeyInput& k) {
        const std::u16string before = doc.text;
        const size_t caret = doc.caret, tail = before.size() - caret;
        const bool wanted = s.wantsKey(k);
        if (!wanted) s.noteKeyPassedBy(k);
        const bool eaten = wanted && s.handleKey(k, doc);
        if (!eaten) {
            if (doc.comp) fail("a key reached the app while a composition was open");
            switch (k.kind) {
                case KeyKind::Char: appInsert(static_cast<char16_t>(k.ch)); break;
                case KeyKind::Backspace: doc.appBackspace(); break;
                case KeyKind::Boundary: doc.appInsert(u'\n'); break;
                default: break;
            }
        }
        if (doc.text.size() < tail || doc.text.compare(doc.text.size() - tail, tail, before, caret, tail) != 0)
            fail("text after the caret changed");
        if (s.wordActive() && !s.shown().empty()) {
            const std::u16string w = s.shownOnScreen();
            if (doc.caret < w.size() || doc.text.compare(doc.caret - w.size(), w.size(), w) != 0)
                fail("the screen is not the word the session holds");
        }
    }
    void moveCaret(size_t to) {
        if (doc.comp) doc.endCompositionAsIs();
        doc.caret = doc.anchor = to;
        if (vietnamese) s.reset();
    }
    void action(const std::string& name, int n) {
        KeyInput k;
        if (name == "bs") {
            k.kind = KeyKind::Backspace;
            if (vietnamese) send(k);
            else doc.appBackspace();
        } else if (name == "enter") {
            k.kind = KeyKind::Boundary;
            if (vietnamese) send(k);
            else doc.appInsert(u'\n');
        } else if (name == "left" || name == "right") {
            for (int i = 0; i < n; ++i) {
                k.kind = KeyKind::Navigation;
                if (vietnamese) send(k);
                if (name == "right") moveCaret(doc.caret < doc.text.size() ? doc.caret + 1 : doc.caret);
                else moveCaret(doc.caret ? doc.caret - 1 : 0);
            }
        } else if (name == "click") {
            const size_t end = doc.text.size(), back = static_cast<size_t>(n);
            moveCaret(back < end ? end - back : 0);
        } else if (name == "toggle") {
            if (vietnamese) s.flush(doc);
            else s.resetContext();
            vietnamese = !vietnamese;
        } else {
            fail("unknown action");
        }
    }
    void type(const std::u16string& script) {
        gLog = &log;
        for (size_t i = 0; i < script.size() && broken.empty(); ++i) {
            if (script[i] != u'{') {
                KeyInput k;
                k.kind = KeyKind::Char;
                k.ch = script[i];
                if (vietnamese) send(k);
                else appInsert(script[i]);
                continue;
            }
            const size_t close = script.find(u'}', i);
            if (close == std::u16string::npos) return fail("missing }");
            const std::string body = utf16ToUtf8(script.substr(i + 1, close - i - 1));
            const size_t sp = body.find(' ');
            action(body.substr(0, sp), sp == std::string::npos ? 1 : std::atoi(body.c_str() + sp + 1));
            i = close;
        }
    }
};

}  // namespace

TEST(tcvn3_person_typing_matches_unicode) {
    std::ifstream in(VTX_TYPING_SCRIPTS, std::ios::binary);
    CHECK(in.good());
    std::string line;
    int scripts = 0, wrong = 0, refused = 0;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> f(1);
        for (char c : line) {
            if (c == '\t') f.emplace_back();
            else f.back() += c;
        }
        CHECK_EQ(f.size(), size_t(4));
        if (f.size() != 4) return;
        ++scripts;
        const std::u16string script = utf8ToUtf16(f[2]);
        for (OutputMode m : {OutputMode::Composition, OutputMode::InPlace}) {
            Player unicode(m, f[0], f[1] == "1", false), legacy(m, f[0], f[1] == "1", true);
            unicode.type(script);
            legacy.type(script);
            bool ok = unicode.broken.empty() && legacy.broken.empty();
            if (ok && legacy.caseRefused()) {
                ++refused;  // a re-edit not made: the text may differ from here on, by design
                continue;
            }
            ok = ok && legacy.doc.text == tcvn3::encode(unicode.doc.text) && legacy.doc.caret == unicode.doc.caret;
            if (ok || ++wrong > 10) continue;
            std::printf("  [%s, %s] %s\n    unicode: %s (%s)\n    tcvn3 (decoded): %s (%s)\n", f[0].c_str(),
                        m == OutputMode::InPlace ? "in-place" : "composition", f[2].c_str(),
                        utf16ToUtf8(unicode.doc.text).c_str(), unicode.broken.c_str(),
                        utf16ToUtf8(tcvn3::decode(legacy.doc.text)).c_str(), legacy.broken.c_str());
        }
    }
    CHECK(scripts > 300);
    CHECK_EQ(wrong, 0);
    CHECK(refused <= 8);  // rare: a toned word whose case the screen does not show, re-edited
}
