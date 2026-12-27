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
// Ids as stored: "unicode" | "tcvn3" | "vni" (convertFrom also "auto": ConvertChoice below).
// The order of kEncodingOrder is the order of the two pickers.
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
// Two encodings as stored; a missing / unknown id or the same encoding twice -> Unicode ->
// TCVN3, never a direction that does nothing. (What Settings stores: convertChoice.)
ConvertDirection convertDirection(const std::string& fromId, const std::string& toId);
ConvertDirection swapped(ConvertDirection d);
// A picker changed. Choosing what the OTHER picker shows swaps the two (the pickers never
// show the same encoding twice, and nothing has to be unpicked first).
ConvertDirection withSource(ConvertDirection d, charset::Encoding from);
ConvertDirection withTarget(ConvertDirection d, charset::Encoding to);

// ---- the source: one encoding, or "Tự nhận" (the default) -----------------------------------
// convertFrom also takes "auto": the source is worked out from the clipboard's text at each
// conversion (charset::detectEncoding) and only the target is chosen. The pickers then:
//   * "Bảng mã nguồn" lists Tự nhận, then kEncodingOrder; "Bảng mã đích" lists kEncodingOrder,
//     all three selectable while the source is Tự nhận;
//   * Tự nhận -> an encoding: that encoding becomes the source; if it is the one the target
//     shows, the target moves to Unicode (to TCVN3 when the source picked is Unicode) — there
//     is no old source to swap with;
//   * an encoding -> Tự nhận: the target stays;
//   * "Đảo chiều" has nothing to swap while the source is Tự nhận: its row is not shown
//     (settings_pages.cpp) and swappedChoice() changes nothing.
// Between two encodings everything is as before (withSource / withTarget / swapped).
constexpr const char* kConvertAutoId = "auto";
struct ConvertChoice {
    bool autoSource = true;
    // autoSource: only dir.to counts (dir.from is left at its default and never read).
    ConvertDirection dir;
    bool operator==(const ConvertChoice& o) const {
        return autoSource == o.autoSource && dir.to == o.dir.to && (autoSource || dir.from == o.dir.from);
    }
};
// The stored pair. "auto" + any encoding; two different encodings; anything else (missing,
// unknown, the same encoding twice) -> the default: Tự nhận -> TCVN3.
ConvertChoice convertChoice(const std::string& fromId, const std::string& toId);
const char* convertSourceId(const ConvertChoice& c);  // "auto" or encodingId(dir.from)
// The source picker: 0 = Tự nhận, 1 + i = kEncodingOrder[i].
constexpr int kConvertSourceCount = 1 + charset::kEncodingCount;
int convertSourceIndex(const ConvertChoice& c);
ConvertChoice withSourceIndex(ConvertChoice c, int index);
ConvertChoice withTargetChoice(ConvertChoice c, charset::Encoding to);
ConvertChoice swappedChoice(ConvertChoice c);

// A store written before "Tự nhận" existed has convertFrom but no convertSource (the name the
// source is stored under since): what the source starts as. That version wrote "unicode"
// for everybody who never opened the picker — its default — so "unicode" cannot be told from
// a choice and becomes Tự nhận (which reads Unicode text as Unicode); "tcvn3" / "vni" can
// only have been picked and are kept. No value at all (a new install): Tự nhận.
std::string migratedConvertSource(const std::string& legacyFrom);

// What the caption under "Bảng mã đích" says: what the RESULT of this direction is like.
enum class ConvertNote {
    ToTcvn3,    // a capital with a tone mark is stored as its lowercase letter (.VnTimeH shows it)
    FromTcvn3,  // TCVN3 -> Unicode / VNI Windows: those capitals come out lowercase
    ToVni,      // Unicode -> VNI Windows: the fonts that show it
    ToUnicode,  // VNI Windows -> Unicode: nothing is lost, any current font shows it
    AutoToUnicode,  // Tự nhận -> Unicode: any current font shows it; from TCVN3 those capitals come out lowercase
};
ConvertNote convertNote(ConvertDirection d);
// Tự nhận: by the target alone (ToTcvn3, ToVni, AutoToUnicode).
ConvertNote convertNote(const ConvertChoice& c);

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
    // Tự nhận only:
    AlreadyTarget,   // the text is in the target encoding already (`source` = that encoding)
    Unsure,          // the source could not be told from the text: nothing is guessed
};
struct ConvertOutcome {
    ConvertStatus status = ConvertStatus::NoText;
    size_t letters = 0;
    // The source the text was read as: the one chosen, or with Tự nhận (`detected`) the one
    // recognised — set for Converted and AlreadyTarget (and whenever a conversion was run).
    bool detected = false;
    charset::Encoding source = charset::Encoding::Unicode;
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

// The same with the source chosen in Settings: an encoding (exactly the function above) or
// Tự nhận. Tự nhận:
//   * the clipboard still holds our own last result: its encoding is KNOWN (last->dir.to),
//     nothing is detected. The target asked for is that encoding -> OwnResult, as ever;
//     another target -> converted from it (back to the original after the target was
//     changed, even for a text too short to recognise);
//   * otherwise charset::detectEncoding. Not sure -> Unsure, nothing written (plain ASCII:
//     Unchanged — no direction changes it). Sure and equal to the target -> AlreadyTarget.
//     Sure, a legacy encoding, with Unicode lines among the legacy ones (Detection::mixed):
//     converted only when the target is Unicode — the legacy lines become Unicode, the others
//     are Unicode already; towards a legacy target -> Unsure (the result would still be two
//     encodings);
//   * then as above, from the recognised encoding. `detected` and `source` say which.
// Remember a Converted outcome with rememberConversion(…, {outcome.source, c.dir.to}, …).
ConvertOutcome convertClipboardText(const std::u16string& in, const ConvertChoice& c, std::u16string& out,
                                    const ConvertMemory* last = nullptr, uint32_t sequenceNow = 0);

// ---- saying how it ended ----------------------------------------------------------------------
// The result after the hotkey / the tray item stays this long in the floating indicator: a
// sentence, not the one letter of a Việt/Anh switch (game_logic.h kSwitchToastMs).
constexpr unsigned kConvertToastMs = 2000;
// 200000 -> "200.000" (separator '.', Vietnamese) / "200,000" (',').
std::wstring groupDigits(size_t n, wchar_t separator);

}  // namespace vtx
