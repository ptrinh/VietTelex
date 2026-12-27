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

}  // namespace vtx::charset
