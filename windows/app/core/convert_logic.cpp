#include "convert_logic.h"

namespace vtx {

using charset::Encoding;

const char* encodingId(Encoding e) {
    switch (e) {
        case Encoding::Unicode: return "unicode";
        case Encoding::Tcvn3: return "tcvn3";
        case Encoding::VniWindows: return "vni";
    }
    return "unicode";
}

int encodingIndex(const std::string& id) {
    for (int i = 0; i < charset::kEncodingCount; ++i)
        if (id == encodingId(kEncodingOrder[i])) return i;
    return -1;
}

ConvertDirection convertDirection(const std::string& fromId, const std::string& toId) {
    const int f = encodingIndex(fromId), t = encodingIndex(toId);
    if (f < 0 || t < 0 || f == t) return ConvertDirection();
    ConvertDirection d;
    d.from = kEncodingOrder[f];
    d.to = kEncodingOrder[t];
    return d;
}

ConvertDirection swapped(ConvertDirection d) {
    ConvertDirection s;
    s.from = d.to;
    s.to = d.from;
    return s;
}

ConvertDirection withSource(ConvertDirection d, Encoding from) {
    if (from == d.to) return swapped(d);
    d.from = from;
    return d;
}

ConvertDirection withTarget(ConvertDirection d, Encoding to) {
    if (to == d.from) return swapped(d);
    d.to = to;
    return d;
}

ConvertChoice convertChoice(const std::string& fromId, const std::string& toId) {
    ConvertChoice c;  // Tự nhận -> TCVN3
    const int f = encodingIndex(fromId), t = encodingIndex(toId);
    if (fromId == kConvertAutoId) {
        if (t >= 0) c.dir.to = kEncodingOrder[t];
        return c;
    }
    if (f < 0 || t < 0 || f == t) return c;
    c.autoSource = false;
    c.dir.from = kEncodingOrder[f];
    c.dir.to = kEncodingOrder[t];
    return c;
}

const char* convertSourceId(const ConvertChoice& c) { return c.autoSource ? kConvertAutoId : encodingId(c.dir.from); }

int convertSourceIndex(const ConvertChoice& c) { return c.autoSource ? 0 : 1 + encodingIndex(encodingId(c.dir.from)); }

ConvertChoice withSourceIndex(ConvertChoice c, int index) {
    if (index < 0 || index >= kConvertSourceCount) return c;
    if (index == 0) {
        c.autoSource = true;
        c.dir.from = ConvertDirection().from;
        return c;
    }
    const Encoding from = kEncodingOrder[index - 1];
    if (!c.autoSource) {
        c.dir = withSource(c.dir, from);
        return c;
    }
    c.autoSource = false;
    c.dir.from = from;
    if (c.dir.to == from) c.dir.to = from == Encoding::Unicode ? Encoding::Tcvn3 : Encoding::Unicode;
    return c;
}

ConvertChoice withTargetChoice(ConvertChoice c, Encoding to) {
    if (c.autoSource) c.dir.to = to;
    else c.dir = withTarget(c.dir, to);
    return c;
}

ConvertChoice swappedChoice(ConvertChoice c) {
    if (!c.autoSource) c.dir = swapped(c.dir);
    return c;
}

std::string migratedConvertSource(const std::string& legacyFrom) {
    return legacyFrom == "tcvn3" || legacyFrom == "vni" ? legacyFrom : std::string(kConvertAutoId);
}

ConvertNote convertNote(const ConvertChoice& c) {
    if (!c.autoSource) return convertNote(c.dir);
    if (c.dir.to == Encoding::Tcvn3) return ConvertNote::ToTcvn3;
    return c.dir.to == Encoding::VniWindows ? ConvertNote::ToVni : ConvertNote::AutoToUnicode;
}

ConvertNote convertNote(ConvertDirection d) {
    if (d.to == Encoding::Tcvn3) return ConvertNote::ToTcvn3;
    if (d.from == Encoding::Tcvn3) return ConvertNote::FromTcvn3;
    return d.to == Encoding::VniWindows ? ConvertNote::ToVni : ConvertNote::ToUnicode;
}

size_t convertHotkeyIndex(const std::string& id) {
    for (size_t i = 0; i < kConvertHotkeyCount; ++i)
        if (id == kConvertHotkeys[i].id) return i;
    return 0;
}

bool convertHotkeyKeys(const std::string& id, unsigned& mods, unsigned& vk) {
    const HotkeyChoice& c = kConvertHotkeys[convertHotkeyIndex(id)];
    mods = c.mods;
    vk = c.vk;
    return c.vk != 0;
}

namespace {
uint64_t hashOf(const std::u16string& s) {  // FNV-1a over the UTF-16 units
    uint64_t h = 1469598103934665603ull;
    for (const char16_t c : s) {
        h ^= static_cast<uint8_t>(c & 0xFF);
        h *= 1099511628211ull;
        h ^= static_cast<uint8_t>(c >> 8);
        h *= 1099511628211ull;
    }
    return h;
}
}  // namespace

ConvertMemory rememberConversion(uint32_t sequenceAfterWrite, ConvertDirection d, const std::u16string& written) {
    ConvertMemory m;
    m.sequence = sequenceAfterWrite;
    m.dir = d;
    m.length = written.size();
    m.hash = hashOf(written);
    return m;
}

bool holdsOwnResult(const ConvertMemory& last, uint32_t sequenceNow, const std::u16string& text) {
    return last.sequence != 0 && sequenceNow == last.sequence && text.size() == last.length &&
           hashOf(text) == last.hash;
}

std::wstring groupDigits(size_t n, wchar_t separator) {
    std::wstring s = std::to_wstring(n);
    for (size_t at = s.size(); at > 3;) {
        at -= 3;
        s.insert(at, 1, separator);
    }
    return s;
}

ConvertOutcome convertClipboardText(const std::u16string& in, ConvertDirection d, std::u16string& out,
                                    const ConvertMemory* last, uint32_t sequenceNow) {
    out.clear();
    ConvertOutcome r;
    if (in.empty()) return r;  // NoText
    if (in.size() > kConvertMaxUnits) {
        r.status = ConvertStatus::TooLarge;
        return r;
    }
    // Still our own result, and not asked to be read as what it is: not a second time.
    if (last && d.from != last->dir.to && holdsOwnResult(*last, sequenceNow, in)) {
        r.status = ConvertStatus::OwnResult;
        return r;
    }
    r.source = d.from;
    charset::Stats st;
    out = charset::convert(in, d.from, d.to, &st);
    r.letters = st.letters;
    if (st.letters > 0 && out != in) {
        r.status = ConvertStatus::Converted;
        return r;
    }
    out.clear();
    r.letters = 0;
    r.status = st.unicodeLines > 0 ? ConvertStatus::AlreadyUnicode : ConvertStatus::Unchanged;
    return r;
}

ConvertOutcome convertClipboardText(const std::u16string& in, const ConvertChoice& c, std::u16string& out,
                                    const ConvertMemory* last, uint32_t sequenceNow) {
    if (!c.autoSource) return convertClipboardText(in, c.dir, out, last, sequenceNow);
    out.clear();
    ConvertOutcome r;
    r.detected = true;
    if (in.empty()) return r;  // NoText
    if (in.size() > kConvertMaxUnits) {
        r.status = ConvertStatus::TooLarge;
        return r;
    }
    ConvertDirection d;
    d.to = c.dir.to;
    if (last && holdsOwnResult(*last, sequenceNow, in)) {
        // Our own last result: what it is in is known, not guessed.
        d.from = last->dir.to;
        if (d.from == d.to) {
            r.status = ConvertStatus::OwnResult;
            return r;
        }
    } else {
        const charset::Detection found = charset::detectEncoding(in);
        if (!found.sure || (found.mixed && d.to != Encoding::Unicode)) {
            r.status = ConvertStatus::Unsure;
            if (!found.sure) {
                // Plain ASCII: there is nothing to recognise and nothing any direction changes.
                bool ascii = true;
                for (const char16_t u : in)
                    if (u >= 0x0080) {
                        ascii = false;
                        break;
                    }
                if (ascii) r.status = ConvertStatus::Unchanged;
            }
            return r;
        }
        d.from = found.encoding;
        if (d.from == d.to) {
            r.status = ConvertStatus::AlreadyTarget;
            r.source = d.from;
            return r;
        }
    }
    // From here on exactly a conversion between two encodings (the guard has been answered).
    r = convertClipboardText(in, d, out);
    r.detected = true;
    return r;
}

}  // namespace vtx
