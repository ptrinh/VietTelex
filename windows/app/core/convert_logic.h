// convert_logic.h — "Chuyển mã" in VietTelex.exe (GitHub #235), the portable decisions
// (unit-tested on any OS): which direction is chosen, the optional hotkey, and what one
// clipboard conversion does with the text it was given. The tables are ime/core/
// charset_convert.h; the Win32 half (clipboard, hotkey, tray item) is app/src/
// convert_clipboard.cpp; the Settings rows are core/settings_pages.h (Expander::Convert).
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

#include "charset_convert.h"
#include "text_action_logic.h"

namespace vtx {

// ---- direction (settings convertFrom / convertTo; registry only, VietTelex.exe only) ------
// Ids as stored: "unicode" | "tcvn3" | "vni". The order of kEncodingOrder is the order of
// the two pickers.
constexpr charset::Encoding kEncodingOrder[charset::kEncodingCount] = {
    charset::Encoding::Unicode, charset::Encoding::Tcvn3, charset::Encoding::VniWindows};
const char* encodingId(charset::Encoding e);
// Position in kEncodingOrder; an unknown id -> -1.
int encodingIndex(const std::string& id);

struct ConvertDirection {
    charset::Encoding from = charset::Encoding::Unicode;
    charset::Encoding to = charset::Encoding::Tcvn3;
    bool operator==(const ConvertDirection& o) const { return from == o.from && to == o.to; }
};
// The stored pair; a missing / unknown id or the same encoding twice -> the default
// (Unicode -> TCVN3), never a direction that does nothing.
ConvertDirection convertDirection(const std::string& fromId, const std::string& toId);
ConvertDirection swapped(ConvertDirection d);
// A picker changed. Choosing what the OTHER picker shows swaps the two (the pickers never
// show the same encoding twice, and nothing has to be unpicked first).
ConvertDirection withSource(ConvertDirection d, charset::Encoding from);
ConvertDirection withTarget(ConvertDirection d, charset::Encoding to);

// What the caption under "Bảng mã đích" says: what the RESULT of this direction is like.
enum class ConvertNote {
    ToTcvn3,    // a capital with a tone mark is stored as its lowercase letter (.VnTimeH shows it)
    FromTcvn3,  // TCVN3 -> Unicode / VNI Windows: those capitals come out lowercase
    ToVni,      // Unicode -> VNI Windows: the fonts that show it
    ToUnicode,  // VNI Windows -> Unicode: nothing is lost, any current font shows it
};
ConvertNote convertNote(ConvertDirection d);

// ---- hotkey (settings convertHotkey, default "off") ---------------------------------------
// RegisterHotKey modifiers as in kAddTonesHotkeys (M = "mã"). The rules (convert_tests):
//   * never a choice of the Thêm dấu hotkey (text_action_logic.h) or of the Chế độ game
//     hotkey (game_logic.h);
//   * never with Shift: RegisterHotKey takes the key away from the app, so its text service
//     would see Ctrl+Shift pressed and released with nothing in between — the Việt/Anh
//     switch chord. (Thêm dấu's Ctrl+Shift+T is safe only because that tool sends the text
//     service a request, which disarms the chord; a clipboard conversion sends it nothing,
//     and the typing path is not to be touched for this.)
//   * never with Win: Win+Alt+letter belongs to Windows' Game Bar.
constexpr HotkeyChoice kConvertHotkeys[] = {
    {"off", 0, 0, nullptr},
    {"ctrl-alt-m", 0x2 | 0x1, 'M', L"Ctrl+Alt+M"},
    {"ctrl-alt-f9", 0x2 | 0x1, 0x78 /* VK_F9 */, L"Ctrl+Alt+F9"},
};
constexpr size_t kConvertHotkeyCount = sizeof(kConvertHotkeys) / sizeof(kConvertHotkeys[0]);
size_t convertHotkeyIndex(const std::string& id);  // unknown -> 0 ("off")
bool convertHotkeyKeys(const std::string& id, unsigned& mods, unsigned& vk);  // false = nothing to register

// ---- one clipboard conversion ---------------------------------------------------------------
// Longer text is refused, not truncated (16 MB of UTF-16: far beyond any drawing's text, and
// a bound on what one click may allocate).
constexpr size_t kConvertMaxUnits = size_t{8} << 20;

enum class ConvertStatus {
    Converted,       // `letters` letters changed encoding; the clipboard holds the result
    NoText,          // the clipboard holds no text (empty, a picture, files…)
    Unchanged,       // text, but no letter in it changes in this direction
    AlreadyUnicode,  // legacy source: every line that has Vietnamese is Unicode already
    OwnResult,       // the clipboard still holds what the last conversion wrote, in another encoding than the source asked for
    TooLarge,        // over kConvertMaxUnits
    Busy,            // another program kept the clipboard open
    Failed,          // the result could not be put on the clipboard (the old content is kept)
};
struct ConvertOutcome {
    ConvertStatus status = ConvertStatus::NoText;
    size_t letters = 0;
};

// ---- never convert our own result a second time -------------------------------------------
// Pressing the hotkey (or the button) twice would take the result of the first conversion
// for text in the source encoding again: "có" -> TCVN3 "cã" -> "c·", and it reports success.
// So the last write is remembered: the clipboard's sequence number right after it (Windows
// counts every change of the clipboard), the direction, and the text (its length and a hash:
// a change that slipped in between our write and our reading of the number is not ours).
// While the clipboard is still exactly that, its text is known to be in `dir.to`, and only a
// conversion FROM that encoding makes sense (back again after "Đảo chiều", or on to the third
// encoding). Any other source is refused with ConvertStatus::OwnResult and the clipboard is
// left alone. Copying anything — the same text too — changes the number: converted as usual.
struct ConvertMemory {
    uint32_t sequence = 0;  // 0 = nothing remembered (also what Windows answers when it cannot tell)
    ConvertDirection dir;
    size_t length = 0;
    uint64_t hash = 0;
};
ConvertMemory rememberConversion(uint32_t sequenceAfterWrite, ConvertDirection d, const std::u16string& written);
// The clipboard (sequence number `sequenceNow`, text `text`) is what `last` wrote.
bool holdsOwnResult(const ConvertMemory& last, uint32_t sequenceNow, const std::u16string& text);

// `in` = the clipboard's text. Converted: `out` is what to write back. Any other status:
// nothing is to be written (`out` is empty) — the clipboard stays as it is.
// `last` + `sequenceNow` (the clipboard's sequence number, read while it is open): the guard
// above; without them every text is converted.
ConvertOutcome convertClipboardText(const std::u16string& in, ConvertDirection d, std::u16string& out,
                                    const ConvertMemory* last = nullptr, uint32_t sequenceNow = 0);

// ---- saying how it ended ----------------------------------------------------------------------
// The result after the hotkey / the tray item stays this long in the floating indicator: a
// sentence, not the one letter of a Việt/Anh switch (game_logic.h kSwitchToastMs).
constexpr unsigned kConvertToastMs = 2000;
// 200000 -> "200.000" (separator '.', Vietnamese) / "200,000" (',').
std::wstring groupDigits(size_t n, wchar_t separator);

}  // namespace vtx
