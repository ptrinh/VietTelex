// convert_clipboard.cpp — see convert_clipboard.h.
#include "convert_clipboard.h"

#include <cstring>
#include <string>

#include "app.h"
#include "foreground.h"
#include "game_logic.h"
#include "game_mode.h"
#include "settings_text.h"
#include "strings.h"
#include "switch_toast.h"

namespace vtx::app {

namespace {

constexpr int kConvertHotkeyId = 0x5656;  // text_actions.cpp 0x5654, game_mode.cpp 0x5655
bool g_hotkeyOn = false;
// What the last conversion wrote (convert_logic.h ConvertMemory): the same key or button again
// must not convert that result as if it were the source. In memory only, gone with the app.
ConvertMemory g_last;

// Another program holds the clipboard for a moment (the one that just copied, a clipboard
// manager reading the new content): try again briefly — ~200 ms in all, on the UI thread.
bool openClipboardBriefly(HWND owner) {
    for (int i = 0; i < 10; ++i) {
        if (OpenClipboard(owner)) return true;
        Sleep(20);
    }
    return false;
}

const char* statusName(ConvertStatus s) {
    switch (s) {
        case ConvertStatus::Converted: return "converted";
        case ConvertStatus::NoText: return "no text";
        case ConvertStatus::Unchanged: return "nothing to convert";
        case ConvertStatus::AlreadyUnicode: return "already Unicode";
        case ConvertStatus::OwnResult: return "still the last result";
        case ConvertStatus::TooLarge: return "too long";
        case ConvertStatus::Busy: return "clipboard busy";
        case ConvertStatus::Failed: return "write failed";
        case ConvertStatus::AlreadyTarget: return "already the target encoding";
        case ConvertStatus::Unsure: return "source not recognised";
    }
    return "?";
}

}  // namespace

ConvertOutcome convertClipboardNow() {
    const ConvertChoice choice = convertChoice(g_settings.convertFrom, g_settings.convertTo);
    ConvertOutcome r;
    // The owner must be a window: SetClipboardData fails after EmptyClipboard without one.
    if (!g_mainWnd || !openClipboardBriefly(g_mainWnd)) {
        r.status = ConvertStatus::Busy;
    } else {
        // Open from the read to the write: no other program can change it in between — the
        // sequence number read here is the one of the text read here.
        const uint32_t sequence = GetClipboardSequenceNumber();
        std::u16string in, out;
        bool sized = true;
        if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
            const SIZE_T units = GlobalSize(h) / sizeof(char16_t);
            if (units > kConvertMaxUnits + 1) {  // + the terminator
                sized = false;
            } else if (const auto* p = static_cast<const char16_t*>(GlobalLock(h))) {
                size_t len = 0;
                while (len < units && p[len]) ++len;
                in.assign(p, len);
                GlobalUnlock(h);
            }
        }
        if (!sized) r.status = ConvertStatus::TooLarge;
        else r = convertClipboardText(in, choice, out, &g_last, sequence);
        if (r.status == ConvertStatus::Converted) {
            bool ok = false;
            // Allocated before the clipboard is emptied: out of memory leaves it as it was.
            if (HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (out.size() + 1) * sizeof(char16_t))) {
                if (auto* p = static_cast<char16_t*>(GlobalLock(g))) {
                    memcpy(p, out.data(), out.size() * sizeof(char16_t));
                    p[out.size()] = 0;
                    GlobalUnlock(g);
                    ok = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, g) != nullptr;
                }
                if (!ok) GlobalFree(g);  // (once SetClipboardData succeeds the clipboard owns it)
            }
            if (!ok) {
                r.status = ConvertStatus::Failed;
                r.letters = 0;
            }
        }
        CloseClipboard();
        // The number counts our own EmptyClipboard / SetClipboardData too: the one to remember
        // is the one after them. (Another program writing between CloseClipboard and this
        // line would be remembered instead — the text is compared as well, so it is not
        // taken for ours.) A write that failed may have emptied the clipboard: forget.
        // (With Tự nhận the direction remembered is the one that was run: from the encoding
        // recognised.)
        if (r.status == ConvertStatus::Converted) {
            ConvertDirection ran;
            ran.from = r.source;
            ran.to = choice.dir.to;
            g_last = rememberConversion(GetClipboardSequenceNumber(), ran, out);
        } else if (r.status == ConvertStatus::Failed) {
            g_last = ConvertMemory();
        }
    }
    // Never the text itself: the direction, how it ended, how many letters. Tự nhận:
    // "auto(tcvn3)" once an encoding was recognised.
    std::string from = convertSourceId(choice);
    if (choice.autoSource && (r.status == ConvertStatus::Converted || r.status == ConvertStatus::AlreadyTarget))
        from += std::string("(") + encodingId(r.source) + ")";
    appLog("convert", "clipboard " + from + " -> " + encodingId(choice.dir.to) + ": " + statusName(r.status) +
                          (r.letters ? ", " + std::to_string(r.letters) + " letters" : ""));
    return r;
}

void convertClipboardWithToast() {
    const ConvertOutcome r = convertClipboardNow();
    // Not over an exclusive-fullscreen game (a window on top would minimise some of them).
    if (currentNotificationState() == static_cast<int>(Quns::D3DFullScreen)) return;
    toastShow(convertOutcomeText(r).c_str(), kConvertToastMs);  // a sentence: longer than "V" / "E"
}

void convertConfigure() {
    if (!g_mainWnd) return;
    if (g_hotkeyOn) {
        UnregisterHotKey(g_mainWnd, kConvertHotkeyId);
        g_hotkeyOn = false;
    }
    unsigned mods = 0, vk = 0;
    if (!convertHotkeyKeys(g_settings.convertHotkey, mods, vk)) return;  // off: nothing at all
    g_hotkeyOn = RegisterHotKey(g_mainWnd, kConvertHotkeyId, mods | MOD_NOREPEAT, vk) != FALSE;
    if (!g_hotkeyOn) appLog("convert", "hotkey " + g_settings.convertHotkey + ": taken by another app");
}

void convertShutdown() {
    if (g_hotkeyOn && g_mainWnd) UnregisterHotKey(g_mainWnd, kConvertHotkeyId);
    g_hotkeyOn = false;
}

bool convertMessage(UINT msg, WPARAM wp, LPARAM, LRESULT& result) {
    if (msg != WM_HOTKEY || static_cast<int>(wp) != kConvertHotkeyId) return false;
    convertClipboardWithToast();
    result = 0;
    return true;
}

void appendConvertMenu(HMENU menu, UINT id) {
    std::wstring label = std::wstring(tr(S::MenuConvert)) + L": " +
                         convertDirectionText(convertChoice(g_settings.convertFrom, g_settings.convertTo));
    const HotkeyChoice& hk = kConvertHotkeys[convertHotkeyIndex(g_settings.convertHotkey)];
    if (hk.label) label += std::wstring(L"\t") + hk.label;
    AppendMenuW(menu, MF_STRING, id, label.c_str());
}

}  // namespace vtx::app
