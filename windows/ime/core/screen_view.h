// screen_view.h — what a Chromium address bar shows around its caret, for the keyboard hook
// (#207, Edge address bar).
//
// The address bar is typed by VietTelex.exe's hook (#173: the browser underlines any
// composition there), and the hook cannot read anything back. "Sửa dấu từ đã gõ" — a tone key
// or a / e / o right after a word reaches back into it ("tieng|" + e s -> "tiếng") — needs the
// word before the caret, so after a click, an arrow or a focus change the hook could only
// start a new word: "tieng|" + e s came out "tiengé" (1.3.49 fixed web pages only, where the
// TIP itself re-edits). Now the TIP, which reads the field's store, publishes its view on the
// focus root at every caret move it sees in that field (OnEndEdit), and the hook, at a word
// start, re-edits from it exactly as the TIP would (session.cpp tryReEdit, through a sink
// whose reEditContext() says it shows this view).
//
// A view is only as good as its moment: the browser may not have handled the keys / clicks
// the hook already let through. So the TIP stamps the view with the message time of the input
// the browser was handling when the store reported the move (GetMessageTime() in OnEndEdit:
// the WM_KEYDOWN of the arrow, the WM_LBUTTONDOWN / UP of the click), and the hook takes the
// view only when that stamp is its own LAST caret-moving input (InputMoment). An input the
// browser has not handled yet leaves an older stamp: no re-edit, the key starts a new word as
// before. Right after the hook engaged mid-focus (no input seen since), the view is the TIP's
// latest and is taken as is: the TIP asked for the hook while handling that very input.
//
// The props fit 32-bit values (x86 TIP / app): a header (length, selection, the unit after the
// caret, a write counter), 7 x 2 UTF-16 units of text, and the stamp, written last (0 = none).
// The reader checks the stamp and the header before and after the text (a seqlock).
// Pure, header-only; unit-tested on any OS.
#pragma once
#include <cstdint>
#include <string>

namespace vtx {

constexpr const wchar_t* kScreenViewStampProp = L"VietTelex.View";
constexpr const wchar_t* kScreenViewInfoProp = L"VietTelex.ViewInfo";
constexpr int kScreenViewTextProps = 7;
constexpr const wchar_t* kScreenViewTextProp[kScreenViewTextProps] = {
    L"VietTelex.View0", L"VietTelex.View1", L"VietTelex.View2", L"VietTelex.View3",
    L"VietTelex.View4", L"VietTelex.View5", L"VietTelex.View6"};
// session.cpp tryReEdit reads kMaxReEditWord + 1 = 13 units (a 13th letter = word too long).
constexpr int kScreenViewMaxBefore = 2 * kScreenViewTextProps - 1;

struct ScreenView {
    std::u16string before;   // up to kScreenViewMaxBefore units right before the caret
    char16_t after = 0;      // the unit right after the caret (0 = none)
    bool selection = false;  // a non-empty selection (inline autocomplete...)
    bool operator==(const ScreenView& o) const {
        return before == o.before && after == o.after && selection == o.selection;
    }
};

// Header: bits 0..3 = before length, bit 4 = selection, bits 5..15 = write counter,
// bits 16..31 = the unit after the caret.
struct ScreenViewProps {
    uint32_t info = 0;
    uint32_t text[kScreenViewTextProps] = {};
};

inline ScreenViewProps encodeScreenView(const ScreenView& v, uint32_t gen) {
    ScreenViewProps p;
    std::u16string b = v.before;
    if (b.size() > static_cast<size_t>(kScreenViewMaxBefore)) b.erase(0, b.size() - kScreenViewMaxBefore);
    p.info = static_cast<uint32_t>(b.size()) | (v.selection ? 0x10u : 0u) | ((gen & 0x7FFu) << 5) |
             (static_cast<uint32_t>(v.after) << 16);
    for (size_t i = 0; i < b.size(); ++i)
        p.text[i / 2] |= static_cast<uint32_t>(b[i]) << (16 * (i % 2));
    return p;
}

inline bool decodeScreenView(const ScreenViewProps& p, ScreenView& out) {
    const uint32_t len = p.info & 0xF;
    if (len > static_cast<uint32_t>(kScreenViewMaxBefore)) return false;
    out = ScreenView();
    out.selection = (p.info & 0x10) != 0;
    out.after = static_cast<char16_t>(p.info >> 16);
    for (uint32_t i = 0; i < len; ++i) {
        const char16_t c = static_cast<char16_t>(p.text[i / 2] >> (16 * (i % 2)));
        if (!c) return false;
        out.before.push_back(c);
    }
    return true;
}

// The hook's last caret-moving input (key down it let through or handled, mouse button),
// as message times — the clock GetMessageTime() reads in the app. A click may move the caret
// at the press or at the release (Chromium's select-all on a focusing click), so both count.
class InputMoment {
public:
    void key(uint32_t t) { down_ = up_ = t, seen_ = true; }
    void buttonDown(uint32_t t) { down_ = up_ = t, seen_ = true; }
    void buttonUp(uint32_t t) {
        if (seen_) up_ = t;
        else down_ = up_ = t, seen_ = true;
    }
    // The hook engaged here (or a new foreground window): nothing seen since.
    void reset() { seen_ = false, down_ = up_ = 0; }
    bool seen() const { return seen_; }
    // The view stamped `stamp` shows the field after the last input the hook saw (or no input
    // was seen since the hook engaged: the view is the TIP's latest). 0 = no view.
    bool viewIsCurrent(uint32_t stamp) const {
        if (!stamp) return false;
        return !seen_ || stamp == down_ || stamp == up_;
    }

private:
    uint32_t down_ = 0, up_ = 0;
    bool seen_ = false;
};

// Reads the props through `get(name)` (GetPropW on the focus root in the hook): the stamp,
// the header, the text, the header and the stamp again; false unless all of it is one write.
template <class Get>
bool readScreenView(Get&& get, uint32_t& stamp, ScreenView& out) {
    stamp = get(kScreenViewStampProp);
    if (!stamp) return false;
    ScreenViewProps p;
    p.info = get(kScreenViewInfoProp);
    const uint32_t len = p.info & 0xF;
    for (uint32_t i = 0; i < (len + 1) / 2 && i < static_cast<uint32_t>(kScreenViewTextProps); ++i)
        p.text[i] = get(kScreenViewTextProp[i]);
    if (get(kScreenViewInfoProp) != p.info || get(kScreenViewStampProp) != stamp) return false;
    return decodeScreenView(p, out);
}

// Writes through `set(name, value)` (SetPropW on the focus root in the TIP): the stamp goes
// to 0 first and is written last, after the header (whose counter changes every write).
template <class Set>
void writeScreenView(Set&& set, const ScreenView& v, uint32_t gen, uint32_t stamp) {
    const ScreenViewProps p = encodeScreenView(v, gen);
    set(kScreenViewStampProp, 0u);
    for (int i = 0; i < kScreenViewTextProps; ++i) set(kScreenViewTextProp[i], p.text[i]);
    set(kScreenViewInfoProp, p.info);
    set(kScreenViewStampProp, stamp);
}

}  // namespace vtx
