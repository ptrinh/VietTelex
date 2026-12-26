// tcvn3.h — "Bảng mã: TCVN3 (ABC)" (Windows only; docs/WINDOWS-SPEC.md §6.1).
//
// Old Vietnamese apps and games draw text with the ".Vn" fonts (.VnTime, .VnArial…): one
// byte per letter, TCVN 5712:1993 (VN3). A Unicode "ệ" shows as two wrong glyphs there. With
// the setting on, every Vietnamese letter VietTelex types leaves as the character whose code
// point IS that byte (U+00A1…U+00FE) — what such a font draws, and what an ANSI window gets
// as the byte itself. ASCII is untouched and the mapping is one unit per letter, so lengths,
// Backspace counts and every "N units before the caret" stay what they are in Unicode.
//
// The table has 67 lowercase letters and seven capitals: Ă Â Ê Ô Ơ Ư Đ (0xA1…0xA7). A capital
// that carries a tone mark has NO code: the convention of the standard and of those fonts is
// to type the lowercase code and pick an all-caps font (.VnTimeH), where that code draws the
// capital. So 60 capitals share the code of their lowercase letter — typing is exact, reading
// back is not ("Ấ" and "ấ" are the same byte).
//
// The typing session keeps working in Unicode. Tcvn3Sink (tcvn3_sink.h) converts at the edge:
// what the session writes is encoded, what it reads back is decoded. For that to be exact the
// session only ever holds FOLDED text while the setting is on (fold: a toned capital becomes
// the lowercase letter its code reads back as), so encode / decode are inverse on everything
// it compares. Where the letter case matters and cannot be read back (seeding the engine with
// the word before the caret, "Sửa dấu từ đã gõ"), resolveCase() says whether the word's case
// is certain; when it is not, that edit is not made.
//
// Pure, no Win32; unit-tested on any OS (tests/tcvn3_tests.cpp).
#pragma once
#include <cstdint>
#include <string>

namespace vtx::tcvn3 {

// The TCVN3 code (0xA1…0xFE) of a precomposed Vietnamese letter; 0 = none (ASCII, any other
// character). A capital with a tone mark answers the code of its lowercase letter.
uint8_t codeOf(char16_t c);
// The letter a code reads back as (lowercase for every toned letter); 0 = not in the table.
char16_t letterOf(uint8_t code);
// A capital with a tone mark: it has no code of its own (codeOf answers the lowercase one).
bool sharesLowercaseCode(char16_t c);

// One unit: a Vietnamese letter -> U+00xx (xx = its code); anything else unchanged.
char16_t encodeUnit(char16_t c);
// One unit: U+00xx with xx in the table -> the letter; anything else unchanged.
char16_t decodeUnit(char16_t c);
// One unit: decodeUnit(encodeUnit(c)), what it reads back as once sent — a toned capital
// becomes its lowercase letter (and a non-Vietnamese character on a TCVN3 code, that letter).
char16_t foldUnit(char16_t c);

void encodeInPlace(std::u16string& s);
void decodeInPlace(std::u16string& s);
void foldInPlace(std::u16string& s);
std::u16string encode(std::u16string s);
std::u16string decode(std::u16string s);
std::u16string fold(std::u16string s);

// A word read back from the screen (decoded): its toned letters came back lowercase whatever
// was typed. Works out their case from the letters whose case IS on screen (ASCII, ă â ê ô ơ
// ư đ and their capitals):
//   first letter lowercase                         -> everything is lowercase ("việt")
//   first letter a capital, a later one lowercase  -> toned letters lowercase ("Việt")
//   first letter a capital, the later ones capital -> toned letters capital ("VIỆT")
//   first letter toned, a later one capital        -> toned letters capital ("ÁO")
// and puts the capitals back in `word`. False = cannot tell ("Từ" / "TỪ", "ấn" / "Ấn", "ở" /
// "Ở", mixed case): `word` is left as read and must not seed an edit that depends on case.
bool resolveCase(std::u16string& word);

// ---- ANSI windows -------------------------------------------------------------------------
// A window that is not Unicode gets every typed character converted to an ANSI code page: the
// one of the keyboard LAYOUT its thread types with — not of the input language, not the
// system's. Measured on Windows 11 (2026-12, an ANSI Edit, the same eight characters sent as
// Unicode packets under four keyboards):
//   04090409  English, US layout                      -> 1252
//   0409042A  Vietnamese, US layout (VietTelex's own) -> 1252 (U+01A0 arrives as "O")
//   042A042A  Vietnamese, Vietnamese layout           -> 1258 (U+00E3 arrives as "?")
//   04190419  Russian                                 -> 1251
// A character that code page lacks is lost ("O", "a", "?"). The hook therefore sends, for
// byte xx, the character THAT code page decodes xx to — the window then receives exactly byte
// xx. `to[xx]` = that character (0 = unknown: send U+00xx as it is). Filled by the caller from
// the code page (Win32 MultiByteToWideChar); only 0xA1…0xFE are ever looked up.
//
// The language of the layout behind a keyboard handle (`hkl`: its low 32 bits; the caller
// takes that language's default ANSI code page):
//   high word 0                    -> the low word (nothing else is known);
//   high word Exxx (an IME)        -> the low word (an IME's handle is its own layout);
//   high word Fxxx (a layout with a "Layout Id": Dvorak, US-International…)
//                                  -> `specialLayoutLanguage(xxx)`, the language of the layout
//                                     registered under that id, 0 = unknown -> the low word;
//   any other high word            -> the high word (a plain layout: its language id).
template <class F>
inline uint16_t ansiLanguageOfKeyboard(uint32_t hkl, F specialLayoutLanguage) {
    const uint16_t low = static_cast<uint16_t>(hkl & 0xFFFFu);
    const uint16_t high = static_cast<uint16_t>(hkl >> 16);
    if (high == 0 || (high & 0xF000u) == 0xE000u) return low;
    if ((high & 0xF000u) == 0xF000u) {
        const uint16_t lang = specialLayoutLanguage(static_cast<uint16_t>(high & 0x0FFFu));
        return lang ? lang : low;
    }
    return high;
}
struct AnsiMap {
    char16_t to[256] = {};
};
// `decodeByte(byte)` = the one UTF-16 unit the code page gives for that byte, 0 = none / more
// than one unit.
template <class F>
inline AnsiMap makeAnsiMap(F decodeByte) {
    AnsiMap m;
    for (int b = 0xA1; b <= 0xFE; ++b) m.to[b] = decodeByte(static_cast<uint8_t>(b));
    return m;
}
// The unit to send for `c` (already encoded) into an ANSI window; `map` null = a Unicode
// window: `c` itself.
inline char16_t unitForWindow(char16_t c, const AnsiMap* map) {
    if (!map || c < 0x00A1 || c > 0x00FE) return c;
    return map->to[c] ? map->to[c] : c;
}

// ---- VietTelex's own windows ----------------------------------------------------------------
// Settings (the search box, the shortcut table, the app list) is a Unicode window like any
// other, but what is typed there is kept and used by VietTelex itself: a shortcut typed in
// TCVN3 codes would be stored as codes and encoded a second time when it expands, and a
// search for "bảng mã" would find nothing. Hands-on (2026-12): "notepad.exe" typed into the
// app list came out "notepad.Ô". Own windows stay Unicode whatever the setting says.
inline bool appliesTo(bool setting, bool ownWindow) { return setting && !ownWindow; }
// The installed app's process, by its lowercase exe name — all the text service knows of the
// process it is loaded into. (The portable build has no text service: its hook compares
// process ids.)
inline bool isOwnExe(const std::string& exeLower) { return exeLower == "viettelex.exe"; }

// ---- what stays on --------------------------------------------------------------------------
// While TCVN3 is on, text read from the screen is byte codes, not Unicode. The typing session
// decodes what it reads; these do not, so they are off:
//   caret hints (math, numbers, typo, tone, date) and word prediction — they read the text
//     around the caret and insert Unicode;
//   "Tự sửa từ phía trước" / "Đoán từ trùng theo tần suất" — rewrite several earlier words.
// Text tools work on a selection and stay Unicode (a global setting cannot know which
// encoding a selection in another app is in).
struct Features {
    bool caretHints = true;
    bool wordPrediction = true;
    bool retroEnglish = true;
};
inline Features featuresFor(bool tcvn3) {
    Features f;
    f.caretHints = f.wordPrediction = f.retroEnglish = !tcvn3;
    return f;
}

}  // namespace vtx::tcvn3
