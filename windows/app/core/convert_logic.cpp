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

ConvertNote convertNote(ConvertDirection d) {
    if (d.to == Encoding::Tcvn3) return ConvertNote::ToTcvn3;
    if (d.from == Encoding::Tcvn3) return ConvertNote::FromTcvn3;
    return ConvertNote::Vni;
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

ConvertOutcome convertClipboardText(const std::u16string& in, ConvertDirection d, std::u16string& out) {
    out.clear();
    ConvertOutcome r;
    if (in.empty()) return r;  // NoText
    if (in.size() > kConvertMaxUnits) {
        r.status = ConvertStatus::TooLarge;
        return r;
    }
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

}  // namespace vtx
