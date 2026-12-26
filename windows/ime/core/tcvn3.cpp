#include "tcvn3.h"

namespace vtx::tcvn3 {

namespace {

struct Pair {
    char16_t letter;
    uint8_t code;
};

// TCVN 5712:1993 VN3, the lowercase letters (checked against the TCVN5712-1 charmap, which
// has the same lowercase positions).
constexpr Pair kLower[] = {
    {0x00E0, 0xB5}, {0x1EA3, 0xB6}, {0x00E3, 0xB7}, {0x00E1, 0xB8}, {0x1EA1, 0xB9},                  // à ả ã á ạ
    {0x0103, 0xA8}, {0x1EB1, 0xBB}, {0x1EB3, 0xBC}, {0x1EB5, 0xBD}, {0x1EAF, 0xBE}, {0x1EB7, 0xC6},  // ă ằ ẳ ẵ ắ ặ
    {0x00E2, 0xA9}, {0x1EA7, 0xC7}, {0x1EA9, 0xC8}, {0x1EAB, 0xC9}, {0x1EA5, 0xCA}, {0x1EAD, 0xCB},  // â ầ ẩ ẫ ấ ậ
    {0x0111, 0xAE},                                                                                  // đ
    {0x00E8, 0xCC}, {0x1EBB, 0xCE}, {0x1EBD, 0xCF}, {0x00E9, 0xD0}, {0x1EB9, 0xD1},                  // è ẻ ẽ é ẹ
    {0x00EA, 0xAA}, {0x1EC1, 0xD2}, {0x1EC3, 0xD3}, {0x1EC5, 0xD4}, {0x1EBF, 0xD5}, {0x1EC7, 0xD6},  // ê ề ể ễ ế ệ
    {0x00EC, 0xD7}, {0x1EC9, 0xD8}, {0x0129, 0xDC}, {0x00ED, 0xDD}, {0x1ECB, 0xDE},                  // ì ỉ ĩ í ị
    {0x00F2, 0xDF}, {0x1ECF, 0xE1}, {0x00F5, 0xE2}, {0x00F3, 0xE3}, {0x1ECD, 0xE4},                  // ò ỏ õ ó ọ
    {0x00F4, 0xAB}, {0x1ED3, 0xE5}, {0x1ED5, 0xE6}, {0x1ED7, 0xE7}, {0x1ED1, 0xE8}, {0x1ED9, 0xE9},  // ô ồ ổ ỗ ố ộ
    {0x01A1, 0xAC}, {0x1EDD, 0xEA}, {0x1EDF, 0xEB}, {0x1EE1, 0xEC}, {0x1EDB, 0xED}, {0x1EE3, 0xEE},  // ơ ờ ở ỡ ớ ợ
    {0x00F9, 0xEF}, {0x1EE7, 0xF1}, {0x0169, 0xF2}, {0x00FA, 0xF3}, {0x1EE5, 0xF4},                  // ù ủ ũ ú ụ
    {0x01B0, 0xAD}, {0x1EEB, 0xF5}, {0x1EED, 0xF6}, {0x1EEF, 0xF7}, {0x1EE9, 0xF8}, {0x1EF1, 0xF9},  // ư ừ ử ữ ứ ự
    {0x1EF3, 0xFA}, {0x1EF7, 0xFB}, {0x1EF9, 0xFC}, {0x00FD, 0xFD}, {0x1EF5, 0xFE},                  // ỳ ỷ ỹ ý ỵ
};
// The only capitals with a code of their own.
constexpr Pair kUpper[] = {
    {0x0102, 0xA1}, {0x00C2, 0xA2}, {0x00CA, 0xA3}, {0x00D4, 0xA4}, {0x01A0, 0xA5}, {0x01AF, 0xA6}, {0x0110, 0xA7},
};  // Ă Â Ê Ô Ơ Ư Đ

// Capital of a lowercase Vietnamese letter: Latin-1 pairs are 0x20 apart, every other pair
// (Latin Extended-A/B, Latin Extended Additional) is capital = lowercase - 1.
constexpr char16_t upperOf(char16_t lower) {
    return lower >= 0x00E0 && lower <= 0x00FF ? static_cast<char16_t>(lower - 0x20) : static_cast<char16_t>(lower - 1);
}

constexpr char16_t kLatinFirst = 0x00C0, kLatinLast = 0x01B0;  // À … ư
constexpr char16_t kVietFirst = 0x1EA0, kVietLast = 0x1EF9;    // Ạ … ỹ

struct Tables {
    uint8_t latin[kLatinLast - kLatinFirst + 1] = {};
    uint8_t viet[kVietLast - kVietFirst + 1] = {};
    char16_t letter[256] = {};
    constexpr void set(char16_t c, uint8_t code) {
        if (c >= kVietFirst) viet[c - kVietFirst] = code;
        else latin[c - kLatinFirst] = code;
    }
};

constexpr Tables build() {
    Tables t;
    for (const Pair& p : kLower) {
        t.set(p.letter, p.code);
        t.set(upperOf(p.letter), p.code);  // a toned capital: the lowercase code...
        t.letter[p.code] = p.letter;
    }
    for (const Pair& p : kUpper) {  // ...unless the capital has its own
        t.set(p.letter, p.code);
        t.letter[p.code] = p.letter;
    }
    return t;
}

constexpr Tables kT = build();

enum class Case : uint8_t { None, Lower, Upper, Open };

// The case a unit of a decoded word shows. Open = a toned lowercase letter: its code is also
// the capital's.
Case caseOf(char16_t c) {
    if (c >= u'a' && c <= u'z') return Case::Lower;
    if (c >= u'A' && c <= u'Z') return Case::Upper;
    const uint8_t code = codeOf(c);
    if (!code) return Case::None;
    if (code <= 0xA7 || kT.letter[code] != c) return Case::Upper;  // Ă…Đ, or a toned capital in Unicode
    return code <= 0xAE ? Case::Lower : Case::Open;                // ă â ê ô ơ ư đ have a capital code
}

}  // namespace

uint8_t codeOf(char16_t c) {
    if (c >= kVietFirst) return c <= kVietLast ? kT.viet[c - kVietFirst] : 0;
    return c >= kLatinFirst && c <= kLatinLast ? kT.latin[c - kLatinFirst] : 0;
}

char16_t letterOf(uint8_t code) { return kT.letter[code]; }

bool sharesLowercaseCode(char16_t c) {
    const uint8_t code = codeOf(c);
    return code != 0 && kT.letter[code] != c;
}

char16_t encodeUnit(char16_t c) {
    const uint8_t code = codeOf(c);
    return code ? static_cast<char16_t>(code) : c;
}

char16_t decodeUnit(char16_t c) {
    if (c < 0x00A1 || c > 0x00FE) return c;
    const char16_t l = kT.letter[c];
    return l ? l : c;
}

// Exactly what a unit reads back as after it was sent: also true of a character that is not
// a Vietnamese letter but sits on a TCVN3 code ("©" U+00A9 reads back as "â").
char16_t foldUnit(char16_t c) { return decodeUnit(encodeUnit(c)); }

void encodeInPlace(std::u16string& s) {
    for (char16_t& c : s)
        if (c >= kLatinFirst) c = encodeUnit(c);
}

void decodeInPlace(std::u16string& s) {
    for (char16_t& c : s)
        if (c >= 0x00A1) c = decodeUnit(c);
}

void foldInPlace(std::u16string& s) {
    for (char16_t& c : s)
        if (c >= 0x00A1) c = foldUnit(c);
}

std::u16string encode(std::u16string s) {
    encodeInPlace(s);
    return s;
}

std::u16string decode(std::u16string s) {
    decodeInPlace(s);
    return s;
}

std::u16string fold(std::u16string s) {
    foldInPlace(s);
    return s;
}

bool resolveCase(std::u16string& word) {
    bool open = false, openFirst = false, lowerLater = false, upperLater = false;
    Case first = Case::None;
    bool seen = false;  // a cased letter was seen: `first` is set
    for (char16_t c : word) {
        const Case k = caseOf(c);
        if (k == Case::None) continue;
        if (!seen) {
            seen = true;
            first = k;
            if (k == Case::Open) open = openFirst = true;
            continue;
        }
        if (k == Case::Open) open = true;
        else if (k == Case::Lower) lowerLater = true;
        else upperLater = true;
    }
    if (!open) return true;                 // every letter shows its case
    if (first == Case::Lower) return true;  // "việt": lowercase throughout
    if (lowerLater == upperLater) return false;  // nothing to go by ("Từ", "ở"), or mixed case
    if (lowerLater) return !openFirst;      // "Việt" is certain; "ấn" may be "Ấn"
    for (char16_t& c : word)                // "VIỆT", "ÁO"
        if (caseOf(c) == Case::Open) c = upperOf(c);
    return true;
}

}  // namespace vtx::tcvn3
