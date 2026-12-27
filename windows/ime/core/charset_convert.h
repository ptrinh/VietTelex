// charset_convert.h — "Chuyển mã": text between Unicode and the two legacy Vietnamese
// encodings still used with old fonts in CAD software (GitHub #235; docs/WINDOWS-SPEC.md §6.2).
// Windows only; VietTelex.exe's clipboard action (app/src/convert_clipboard.cpp) is the caller.
//
//   Unicode      precomposed letters (what every current app uses);
//   TCVN3 (ABC)  one code per letter, fonts .VnTime / .VnArial… — the table of tcvn3.h, the
//                same one typing uses ("Bảng mã: TCVN3"), not a second copy;
//   VNI Windows  a base letter followed by a mark character, fonts VNI-Times… (below).
//
// Legacy text is held the way a Unicode app holds it: every byte xx as the character U+00xx
// (all codes of both encodings are 0xA1…0xFE, where Windows-1252 and Latin-1 agree). That is
// what a clipboard gives for such text and what a legacy font draws when it is pasted.
//
// All six directions; legacy to legacy goes through Unicode. Rules:
//   * Unicode input may be precomposed or decomposed (base + combining marks, any order the
//     marks can come in, "â" + combining acute included): Vietnamese letters are composed
//     first. Unicode output is always precomposed. Other combining sequences are not touched.
//   * A character with no code in the target passes through unchanged. Nothing is ever
//     dropped: the result holds every unit of the input, converted or as it was.
//   * TCVN3 has no code for a capital that carries a tone mark (tcvn3.h): to TCVN3 such a
//     capital takes the code of its lowercase letter — exactly what typing does — and shows as
//     a capital in an all-caps font (.VnTimeH). From TCVN3 those codes read back lowercase:
//     "VIỆT" comes back "VIệT". Ă Â Ê Ô Ơ Ư Đ have their own codes and keep their case.
//   * Legacy to Unicode, the wrong source: a line that holds a character only Unicode
//     Vietnamese has (ă đ ơ ư…, any letter of U+1EA0…U+1EF9, a combining tone mark) is
//     already Unicode — neither encoding can produce one — and is left exactly as it is
//     (Stats::unicodeLines). A line without one cannot be told apart from legacy text
//     ("có" is "cú" read as TCVN3): it is converted, and the result is wrong but complete.
//     ASCII is never changed by any direction.
//
// Pure, no Win32, no table built at run time (constexpr data: nothing is initialised until
// convert() is called, and a binary that never calls it does not link it). Unit-tested on
// any OS (tests/charset_convert_tests.cpp).
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace vtx::charset {

enum class Encoding : uint8_t { Unicode, Tcvn3, VniWindows };
constexpr int kEncodingCount = 3;

struct Stats {
    size_t letters = 0;       // Vietnamese letters that changed encoding
    size_t unicodeLines = 0;  // legacy source: lines left alone because they are Unicode already
};

// `text` from one encoding to another. from == to: `text` itself.
std::u16string convert(const std::u16string& text, Encoding from, Encoding to, Stats* stats = nullptr);

// ---- the steps, for the tests ---------------------------------------------------------------
// Decomposed Vietnamese letters -> precomposed; everything else unchanged.
std::u16string composeVietnamese(const std::u16string& text);
// One precomposed letter -> its VNI Windows form in `out` (1 or 2 units); the count, 0 = `c`
// is not a Vietnamese letter with a VNI code (plain ASCII included).
int vniEncodeLetter(char16_t c, char16_t out[2]);
// A character only Unicode Vietnamese text has (see "the wrong source" above).
bool isUnicodeOnlyVietnamese(char16_t c);

// ---- "Tự nhận": which encoding is this text in? ----------------------------------------------
// From the content alone (docs/WINDOWS-SPEC.md §6.2 has the reasoning and the measured rates).
// The contract: a wrong encoding is never given as sure; when the text does not say, the
// answer is "not sure" and nothing is converted.
//
// The text is cut into words — runs of ASCII letters and of the characters U+00A1…U+00FF, the
// only ones a legacy code can be. A word is judged when it holds such a character and is
// more than one character long; it is then read three ways, as Unicode, as TCVN3 and as VNI
// Windows. A reading is
//   good     the word is well formed in that encoding AND is one Vietnamese syllable there
//            (isVietnameseSyllable below);
//   bad      it cannot be that encoding (a code the encoding does not have, a VNI mark with
//            no vowel it can sit on before it) or is no syllable in it;
//   neutral  no evidence: an all-capitals abbreviation with Đ ("ĐH", "QĐ"); as Unicode, a
//            word of notation ("µm", "°C", "m²", "N·m", "m×n").
// Not judged at all: ASCII-only words (no encoding changes them) and one character standing
// alone, a symbol as often as a word ("Ø" in "Ø100", "×", "°", but also TCVN3 "ë" = ở).
//
// The verdict, in this order:
//   1. A legacy encoding, sure — over the lines that are not proven Unicode (2.) — when all
//      of this holds for it and not for the other legacy encoding:
//        * its bad words are at most a quarter of its good ones, and so are the words that
//          are bad in it and good in the other legacy encoding;
//        * one word at least is good in it and bad in the other legacy encoding;
//        * the evidence against Unicode is enough: ONE word that is bad as Unicode and holds
//          two Vietnamese letters or more ("®­êng" = đường), or TWO good words, one at
//          least bad as Unicode, with two different codes between them and two letters
//          beyond the first in the ones bad as Unicode ("Tû lÖ" = Tỷ lệ). One accented
//          letter in one word ("ViÖt", French "où") is never enough.
//   2. A line that holds a character only Unicode Vietnamese has (isUnicodeOnlyVietnamese)
//      is Unicode whatever else the text holds, and is no evidence for the rest. With 1.
//      true for the other lines the text is MIXED: the answer is the legacy encoding and
//      `mixed` is set (convert() leaves the Unicode lines alone). Otherwise: Unicode, sure.
//   3. Unicode, sure, when every word judged is good or neutral as Unicode, one at least
//      good, and neither legacy encoding is a live alternative — one that reads every word
//      and reads one differently from the text as it stands. ("bà": TCVN3 has no code E0,
//      and in VNI E0 is a mark with nothing before it. "quý": the same letters in TCVN3.)
//   4. Otherwise NOT sure — `encoding` is then only the likelier one: text that reads as well
//      in a legacy encoding as in Unicode ("có" is TCVN3 "cú" and VNI "cĩ"; "chó ý" is TCVN3
//      "chú ý"), both legacy encodings in one text, other languages ("déjà vu", "Größe"),
//      symbols, plain ASCII, nothing at all.
//
// Linear in the text, no heap, no table built at run time. Only the first kDetectMaxUnits
// units are looked at (cut back to the last word boundary).
struct Detection {
    Encoding encoding = Encoding::Unicode;
    bool sure = false;
    bool mixed = false;          // sure + a legacy encoding: there are Unicode lines too
    // The evidence (tests, the log) — indices are static_cast<int>(Encoding).
    uint32_t unicodeLines = 0;   // lines with a character only Unicode Vietnamese has
    uint32_t words = 0;          // words judged (two characters or more, one of U+00A1…U+00FF)
    uint32_t good[kEncodingCount] = {};
    uint32_t bad[kEncodingCount] = {};
};
constexpr size_t kDetectMaxUnits = size_t{1} << 18;  // 262 144 UTF-16 units
Detection detectEncoding(const char16_t* text, size_t length);
inline Detection detectEncoding(const std::u16string& text) { return detectEncoding(text.data(), text.size()); }

// `word` (precomposed Unicode letters, at most 8) is one Vietnamese syllable as it is written:
//   * onset, rhyme and tone go together — the typing engine's own table
//     (SyllableValidator, standard spelling), called read-only: nothing on the typing path
//     is touched;
//   * the tone mark sits on the letter the spelling puts it on, old style or new ("hòa" and
//     "hoà", "thủy" and "thuỷ"; never "maù", "toaí"): a word read in the wrong encoding has
//     its mark on the wrong letter more often than not;
//   * its capitals make sense: all lowercase, a capital first, or all capitals ("Việt",
//     "VIỆT"; never "viỆt"). `tonedLettersCaseless`: text read from TCVN3, where a capital
//     with a tone mark comes back lowercase ("VIệT") — those letters are not looked at.
bool isVietnameseSyllable(const char16_t* word, size_t length, bool tonedLettersCaseless = false);

}  // namespace vtx::charset
