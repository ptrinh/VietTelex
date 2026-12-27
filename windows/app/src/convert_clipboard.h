// convert_clipboard.h — "Chuyển mã" (GitHub #235), the Win32 half: the clipboard's text is
// read, converted (ime/core/charset_convert.h) and written back. Decisions and limits are
// app/core/convert_logic.h (unit-tested).
//
// What it touches: CF_UNICODETEXT is read (Windows makes it from CF_TEXT when a program put
// only that), and on success the clipboard is REPLACED by the converted text alone — every
// other format of the same copy (rich text, HTML, a picture of the cells…) still describes
// the old text and is dropped with it, so formatting is not kept. Legacy output is written
// as the characters U+00xx of its codes, which is what a legacy font draws when it is pasted.
// When nothing is converted (no text, nothing to change, the clipboard busy, too long, or the
// clipboard still holding the result of the last conversion — convert_logic.h ConvertMemory —
// or, with the source "Tự nhận", an encoding that could not be told from the text) the
// clipboard is not written at all.
//
// Entry points: the "Chuyển" button of Settings, the tray menu item, and the optional global
// hotkey (settings convertHotkey, default "off"). Off = nothing is registered: no hotkey, no
// hook, no timer, no thread — and with it on there is only the RegisterHotKey. One
// conversion runs on the UI thread, inside the call.
#pragma once
#include <windows.h>

#include "convert_logic.h"

namespace vtx::app {

// (Re)register the hotkey from g_settings (settingsChanged, startup).
void convertConfigure();
void convertShutdown();
// WM_HOTKEY of the conversion hotkey (main window).
bool convertMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result);

// Convert the clipboard's text in the direction of g_settings now (the source chosen there,
// or with "Tự nhận" the one recognised from the text: convert_logic.h ConvertChoice).
ConvertOutcome convertClipboardNow();
// The same, then say how it ended in the floating indicator for kConvertToastMs (hotkey, tray
// menu: there is no window to say it in).
void convertClipboardWithToast();

// Tray menu: "Chuyển mã clipboard: Tự nhận → TCVN3 (ABC)" (+ the hotkey).
void appendConvertMenu(HMENU menu, UINT id);

}  // namespace vtx::app
