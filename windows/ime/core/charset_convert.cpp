#include "charset_convert.h"

#include "tcvn3.h"

namespace vtx::charset {

namespace {

// ---- Vietnamese letters in Unicode ------------------------------------------------------------
// A vowel letter = one of 12 forms x 6 tones x 2 cases; đ / Đ are handled on their own.
enum Tone : uint8_t { kNoTone, kGrave, kHook, kTilde, kAcute, kDot, kToneCount };
enum Form : uint8_t { kA, kABreve, kACirc, kE, kECirc, kI, kO, kOCirc, kOHorn, kU, kUHorn, kY, kFormCount };
enum Shape : uint8_t { kPlain, kCirc, kBreve, kHorn };

// Lowercase, [form][tone] (tone order: none, grave, hook above, tilde, acute, dot below).
constexpr char16_t kLetters[kFormCount][kToneCount] = {
    {0x0061, 0x00E0, 0x1EA3, 0x00E3, 0x00E1, 0x1EA1},  // a à ả ã á ạ
    {0x0103, 0x1EB1, 0x1EB3, 0x1EB5, 0x1EAF, 0x1EB7},  // ă ằ ẳ ẵ ắ ặ
    {0x00E2, 0x1EA7, 0x1EA9, 0x1EAB, 0x1EA5, 0x1EAD},  // â ầ ẩ ẫ ấ ậ
    {0x0065, 0x00E8, 0x1EBB, 0x1EBD, 0x00E9, 0x1EB9},  // e è ẻ ẽ é ẹ
    {0x00EA, 0x1EC1, 0x1EC3, 0x1EC5, 0x1EBF, 0x1EC7},  // ê ề ể ễ ế ệ
    {0x0069, 0x00EC, 0x1EC9, 0x0129, 0x00ED, 0x1ECB},  // i ì ỉ ĩ í ị
    {0x006F, 0x00F2, 0x1ECF, 0x00F5, 0x00F3, 0x1ECD},  // o ò ỏ õ ó ọ
    {0x00F4, 0x1ED3, 0x1ED5, 0x1ED7, 0x1ED1, 0x1ED9},  // ô ồ ổ ỗ ố ộ
    {0x01A1, 0x1EDD, 0x1EDF, 0x1EE1, 0x1EDB, 0x1EE3},  // ơ ờ ở ỡ ớ ợ
    {0x0075, 0x00F9, 0x1EE7, 0x0169, 0x00FA, 0x1EE5},  // u ù ủ ũ ú ụ
    {0x01B0, 0x1EEB, 0x1EED, 0x1EEF, 0x1EE9, 0x1EF1},  // ư ừ ử ữ ứ ự
    {0x0079, 0x1EF3, 0x1EF7, 0x1EF9, 0x00FD, 0x1EF5},  // y ỳ ỷ ỹ ý ỵ
};

// Capital of a lowercase Vietnamese letter: ASCII and Latin-1 pairs are 0x20 apart, every
// other pair (Latin Extended-A/B, Latin Extended Additional) is capital = lowercase - 1.
constexpr char16_t upperOf(char16_t lower) {
    return lower <= 0x00FF ? static_cast<char16_t>(lower - 0x20) : static_cast<char16_t>(lower - 1);
}

struct Letter {
    uint8_t form = 0;
    uint8_t tone = 0;
    bool upper = false;
};

constexpr char16_t kLatinFirst = 0x00C0, kLatinLast = 0x01B0;  // À … ư
constexpr char16_t kVietFirst = 0x1EA0, kVietLast = 0x1EF9;    // Ạ … ỹ

// A letter packed in a byte: (form + 1) | tone << 4 | upper << 7; 0 = not a Vietnamese vowel.
constexpr uint8_t pack(int form, int tone, bool upper) {
    return static_cast<uint8_t>((form + 1) | (tone << 4) | (upper ? 0x80 : 0));
}

struct Tables {
    uint8_t ascii[128] = {};
    uint8_t latin[kLatinLast - kLatinFirst + 1] = {};
    uint8_t viet[kVietLast - kVietFirst + 1] = {};
    constexpr void set(char16_t c, uint8_t v) {
        if (c < 0x80) ascii[c] = v;
        else if (c >= kVietFirst) viet[c - kVietFirst] = v;
        else latin[c - kLatinFirst] = v;
    }
};

constexpr Tables build() {
    Tables t;
    for (int f = 0; f < kFormCount; ++f)
        for (int n = 0; n < kToneCount; ++n) {
            t.set(kLetters[f][n], pack(f, n, false));
            t.set(upperOf(kLetters[f][n]), pack(f, n, true));
        }
    return t;
}

constexpr Tables kT = build();

inline uint8_t packedOf(char16_t c) {
    if (c < 0x80) return kT.ascii[c];
    if (c >= kVietFirst) return c <= kVietLast ? kT.viet[c - kVietFirst] : 0;
    return c >= kLatinFirst && c <= kLatinLast ? kT.latin[c - kLatinFirst] : 0;
}

inline bool letterOf(char16_t c, Letter& l) {
    const uint8_t p = packedOf(c);
    if (!p) return false;
    l.form = static_cast<uint8_t>((p & 0x0F) - 1);
    l.tone = static_cast<uint8_t>((p >> 4) & 0x07);
    l.upper = (p & 0x80) != 0;
    return true;
}

inline char16_t charOf(const Letter& l) {
    const char16_t lower = kLetters[l.form][l.tone];
    return l.upper ? upperOf(lower) : lower;
}

// The form a plain vowel takes with a shape mark; -1 = no such Vietnamese letter (also for a
// vowel that has a shape already).
inline int withShape(int form, Shape s) {
    switch (s) {
        case kCirc: return form == kA ? kACirc : form == kE ? kECirc : form == kO ? kOCirc : -1;
        case kBreve: return form == kA ? kABreve : -1;
        case kHorn: return form == kO ? kOHorn : form == kU ? kUHorn : -1;
        case kPlain: break;
    }
    return form;
}

// ---- Unicode combining marks ------------------------------------------------------------------
inline uint8_t toneOfCombining(char16_t c) {
    switch (c) {
        case 0x0300: return kGrave;
        case 0x0301: return kAcute;
        case 0x0303: return kTilde;
        case 0x0309: return kHook;
        case 0x0323: return kDot;
        default: return kNoTone;
    }
}
inline Shape shapeOfCombining(char16_t c) {
    return c == 0x0302 ? kCirc : c == 0x0306 ? kBreve : c == 0x031B ? kHorn : kPlain;
}
inline bool isVietnameseCombining(char16_t c) {
    return c >= 0x0300 && c <= 0x0323 && (toneOfCombining(c) != kNoTone || shapeOfCombining(c) != kPlain);
}

// ---- VNI Windows ------------------------------------------------------------------------------
// Source of every code below: the code chart "VNI 'ANSI' Encoding (Windows/Unix)" in
//   https://en.wikipedia.org/wiki/VNI#VNI_Encoding_(Windows/Unix)
// (read 2026-12-27), checked letter by letter against the decimal list of all 134 letters in
// the charset reference that chart cites. A vowel with a mark = its base letter followed by
// ONE mark character; a capital takes the mark of the 0xC0 row block, a lowercase letter the
// same mark + 0x20:
//                 none  grave hook  tilde acute dot
//   tone only      –    D8    DB    D5    D9    CF      a e o u y, ơ ư
//   circumflex    C2    C0    C5    C3    C1    C4      a e o      (â ê ô and their tones)
//   breve         CA    C8    DA    DC    C9    CB      a          (ă and its tones)
// Letters with a code of their own (capital / lowercase):
//   Đ D1/F1 · Ơ D4/F4 · Ư D6/F6 (bases for the tone-only marks: ớ = F4 F9)
//   Ì CC/EC · Í CD/ED · Ỉ C6/E6 · Ĩ D3/F3 · Ị D2/F2 (i never takes a mark character)
//   Ỵ CE/EE
// Ỵ is the one letter the two descriptions write in two ways: the chart gives it the code of
// its own (CE/EE), the reference's decimal list gives Y + dot (59 CF / 79 EF) while printing
// it as CE/EE. Written here as CE/EE (the glyph VNI fonts have for it); both are read.
constexpr uint8_t kVniTone[kToneCount] = {0, 0xD8, 0xDB, 0xD5, 0xD9, 0xCF};
constexpr uint8_t kVniCirc[kToneCount] = {0xC2, 0xC0, 0xC5, 0xC3, 0xC1, 0xC4};
constexpr uint8_t kVniBreve[kToneCount] = {0xCA, 0xC8, 0xDA, 0xDC, 0xC9, 0xCB};
constexpr uint8_t kVniI[kToneCount] = {0, 0xCC, 0xC6, 0xD3, 0xCD, 0xD2};
constexpr uint8_t kVniDStroke = 0xD1, kVniOHorn = 0xD4, kVniUHorn = 0xD6, kVniYDot = 0xCE;
constexpr uint8_t kVniLower = 0x20;  // capital code -> lowercase code

struct VniMark {
    uint8_t shape = kPlain;
    uint8_t tone = kNoTone;
    bool valid = false;
};
// [code - 0xC0] for the capital block 0xC0…0xDC; a lowercase mark is looked up as code - 0x20.
struct VniMarks {
    VniMark at[0xDC - 0xC0 + 1] = {};
};
constexpr VniMarks buildVniMarks() {
    VniMarks m;
    for (int n = 0; n < kToneCount; ++n) {
        if (kVniTone[n]) m.at[kVniTone[n] - 0xC0] = {kPlain, static_cast<uint8_t>(n), true};
        m.at[kVniCirc[n] - 0xC0] = {kCirc, static_cast<uint8_t>(n), true};
        m.at[kVniBreve[n] - 0xC0] = {kBreve, static_cast<uint8_t>(n), true};
    }
    return m;
}
constexpr VniMarks kVniMarks = buildVniMarks();

inline bool vniMarkOf(char16_t c, VniMark& m) {
    if (c < 0x00C0 || c > 0x00FC) return false;
    const unsigned code = c >= 0x00E0 ? static_cast<unsigned>(c) - kVniLower : static_cast<unsigned>(c);
    if (code > 0xDC) return false;
    m = kVniMarks.at[code - 0xC0];
    return m.valid;
}

// A VNI letter that is one character and not the Unicode letter of the same code point.
inline char16_t vniSingle(char16_t c) {
    switch (c) {
        case 0x00D1: return 0x0110;  // Đ
        case 0x00F1: return 0x0111;  // đ
        case 0x00D4: return 0x01A0;  // Ơ
        case 0x00F4: return 0x01A1;  // ơ
        case 0x00D6: return 0x01AF;  // Ư
        case 0x00F6: return 0x01B0;  // ư
        case 0x00C6: return 0x1EC8;  // Ỉ
        case 0x00E6: return 0x1EC9;  // ỉ
        case 0x00D3: return 0x0128;  // Ĩ
        case 0x00F3: return 0x0129;  // ĩ
        case 0x00D2: return 0x1ECA;  // Ị
        case 0x00F2: return 0x1ECB;  // ị
        case 0x00CE: return 0x1EF4;  // Ỵ
        case 0x00EE: return 0x1EF5;  // ỵ
        default: return c;           // Ì Í ì í are the same characters in Unicode
    }
}

// The vowel a VNI character is the base of (what a mark may follow); -1 = none.
inline int vniBaseForm(char16_t c, bool& upper) {
    switch (c) {
        case u'A': upper = true; return kA;
        case u'a': upper = false; return kA;
        case u'E': upper = true; return kE;
        case u'e': upper = false; return kE;
        case u'O': upper = true; return kO;
        case u'o': upper = false; return kO;
        case u'U': upper = true; return kU;
        case u'u': upper = false; return kU;
        case u'Y': upper = true; return kY;
        case u'y': upper = false; return kY;
        case 0x00D4: upper = true; return kOHorn;
        case 0x00F4: upper = false; return kOHorn;
        case 0x00D6: upper = true; return kUHorn;
        case 0x00F6: upper = false; return kUHorn;
        default: return -1;
    }
}

void decodeVni(const char16_t* p, size_t n, std::u16string& out, size_t& letters) {
    for (size_t i = 0; i < n;) {
        const char16_t c = p[i];
        if (c < u'A') {
            out.push_back(c);
            ++i;
            continue;
        }
        bool upper = false;
        const int base = vniBaseForm(c, upper);
        VniMark m;
        if (base >= 0 && i + 1 < n && vniMarkOf(p[i + 1], m)) {
            // The mark's own case is not looked at: the letter's case is its base's.
            const int form = withShape(base, static_cast<Shape>(m.shape));
            if (form >= 0) {
                Letter l;
                l.form = static_cast<uint8_t>(form);
                l.tone = m.tone;
                l.upper = upper;
                out.push_back(charOf(l));
                ++letters;
                i += 2;
                continue;
            }
        }
        const char16_t s = vniSingle(c);
        if (s != c) ++letters;
        out.push_back(s);
        ++i;
    }
}

void encodeVni(const std::u16string& in, std::u16string& out, size_t* letters) {
    for (const char16_t c : in) {
        char16_t v[2];
        const int k = c < 0x00C0 ? 0 : vniEncodeLetter(c, v);
        if (!k) {
            out.push_back(c);
            continue;
        }
        out.append(v, static_cast<size_t>(k));
        if (letters && (k != 1 || v[0] != c)) ++*letters;
    }
}

void decodeTcvn3(const char16_t* p, size_t n, std::u16string& out, size_t& letters) {
    for (size_t i = 0; i < n; ++i) {
        const char16_t c = p[i];
        const char16_t d = c < 0x00A1 ? c : tcvn3::decodeUnit(c);
        if (d != c) ++letters;
        out.push_back(d);
    }
}

void encodeTcvn3(const std::u16string& in, std::u16string& out, size_t* letters) {
    for (const char16_t c : in) {
        const char16_t e = c < 0x00C0 ? c : tcvn3::encodeUnit(c);
        if (letters && e != c) ++*letters;
        out.push_back(e);
    }
}

void encode(const std::u16string& unicode, Encoding to, std::u16string& out, size_t* letters) {
    if (to == Encoding::Tcvn3) encodeTcvn3(unicode, out, letters);
    else if (to == Encoding::VniWindows) encodeVni(unicode, out, letters);
    else out.append(unicode);
}

bool hasVietnameseCombining(const std::u16string& s) {
    for (const char16_t c : s)
        if (c >= 0x0300 && c <= 0x0323 && isVietnameseCombining(c)) return true;
    return false;
}

}  // namespace

bool isUnicodeOnlyVietnamese(char16_t c) {
    if (c < 0x0102) return false;
    if (c >= kVietFirst) return c <= kVietLast;
    if (c <= kLatinLast) return packedOf(c) != 0 || c == 0x0110 || c == 0x0111;  // ă ĩ ũ ơ ư đ and capitals
    return isVietnameseCombining(c);
}

std::u16string composeVietnamese(const std::u16string& text) {
    std::u16string out;
    out.reserve(text.size());
    const size_t n = text.size();
    for (size_t i = 0; i < n;) {
        const char16_t c = text[i];
        Letter l;
        if (i + 1 < n && text[i + 1] >= 0x0300 && text[i + 1] <= 0x0323 && letterOf(c, l)) {
            size_t j = i + 1;
            for (; j < n; ++j) {
                const char16_t m = text[j];
                if (const uint8_t tone = toneOfCombining(m)) {
                    if (l.tone) break;  // a second tone: not a Vietnamese letter, leave it
                    l.tone = tone;
                    continue;
                }
                const Shape shape = shapeOfCombining(m);
                if (shape == kPlain) break;  // some other character
                const int form = withShape(l.form, shape);
                if (form < 0) break;  // e + breve, a second shape…
                l.form = static_cast<uint8_t>(form);
            }
            if (j > i + 1) {
                out.push_back(charOf(l));
                i = j;
                continue;
            }
        }
        out.push_back(c);
        ++i;
    }
    return out;
}

int vniEncodeLetter(char16_t c, char16_t out[2]) {
    if (c == 0x0110 || c == 0x0111) {
        out[0] = static_cast<char16_t>(kVniDStroke + (c == 0x0111 ? kVniLower : 0));
        return 1;
    }
    Letter l;
    if (c < 0x0080 || !letterOf(c, l)) return 0;
    const unsigned lower = l.upper ? 0 : kVniLower;
    if (l.form == kI) {  // every i with a tone is one character
        out[0] = static_cast<char16_t>(kVniI[l.tone] + lower);
        return 1;
    }
    if (l.form == kY && l.tone == kDot) {
        out[0] = static_cast<char16_t>(kVniYDot + lower);
        return 1;
    }
    unsigned base = 0, mark = kVniTone[l.tone];
    switch (l.form) {
        case kA: base = 'A'; break;
        case kABreve: base = 'A', mark = kVniBreve[l.tone]; break;
        case kACirc: base = 'A', mark = kVniCirc[l.tone]; break;
        case kE: base = 'E'; break;
        case kECirc: base = 'E', mark = kVniCirc[l.tone]; break;
        case kO: base = 'O'; break;
        case kOCirc: base = 'O', mark = kVniCirc[l.tone]; break;
        case kOHorn: base = kVniOHorn; break;
        case kU: base = 'U'; break;
        case kUHorn: base = kVniUHorn; break;
        default: base = 'Y'; break;
    }
    out[0] = static_cast<char16_t>(base + lower);
    if (!mark) return 1;  // ơ / ư without a tone
    out[1] = static_cast<char16_t>(mark + lower);
    return 2;
}

std::u16string convert(const std::u16string& text, Encoding from, Encoding to, Stats* stats) {
    Stats st;
    if (from == to) {
        if (stats) *stats = st;
        return text;
    }
    std::u16string out;
    out.reserve(text.size() + (to == Encoding::VniWindows ? text.size() / 4 : 0));
    if (from == Encoding::Unicode) {
        if (hasVietnameseCombining(text)) encode(composeVietnamese(text), to, out, &st.letters);
        else encode(text, to, out, &st.letters);
    } else {
        // Line by line: one that is Unicode already is copied as it is (charset_convert.h).
        std::u16string line;
        const char16_t* const p = text.data();
        const size_t n = text.size();
        for (size_t start = 0; start < n;) {
            size_t end = start;
            bool unicode = false;
            for (; end < n && p[end] != u'\n'; ++end)
                if (p[end] >= 0x0102 && isUnicodeOnlyVietnamese(p[end])) unicode = true;
            if (end < n) ++end;  // the line break goes with its line
            if (unicode) {
                out.append(p + start, end - start);
                ++st.unicodeLines;
            } else {
                line.clear();
                if (from == Encoding::Tcvn3) decodeTcvn3(p + start, end - start, line, st.letters);
                else decodeVni(p + start, end - start, line, st.letters);
                encode(line, to, out, nullptr);
            }
            start = end;
        }
    }
    if (stats) *stats = st;
    return out;
}

}  // namespace vtx::charset
