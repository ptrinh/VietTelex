// chord_watch.h — the Ctrl+Shift watcher without a permanent keyboard hook (2026-12).
//
// The watcher (input_switch.h: Ctrl+Shift while ANOTHER keyboard is the window's input
// method) only ever OBSERVED keys, yet it kept WH_KEYBOARD_LL installed on every default
// install: each key anywhere on the system made a synchronous round trip through
// VietTelex.exe's hook thread before the app got it. It now reads the same keys from Raw
// Input (RIDEV_INPUTSINK): Windows posts WM_INPUT to the hook thread's window and does not
// wait for it. The keyboard hook is installed only while the hook really types (hook /
// Direct app in the foreground).
//
// Raw Input differs from the hook in one way that matters: WM_INPUT is handled AFTER the
// key, possibly several keys late, so the modifiers held "after this event" cannot be read
// from GetAsyncKeyState (a quick Ctrl+Shift tap would already read as all released). The
// held set is therefore tracked from the events themselves, per physical key, and only
// corrected against the system state when no further key is waiting (a release that was
// never delivered: lock screen, UAC desktop, an elevated window).
// Pure; unit-tested (tests/chord_watch_tests.cpp). The Win32 side is hook_fallback.cpp.
#pragma once
#include <cstdint>
#include <string>

#include "hotkey.h"

namespace vtx {

// Settings value `chordWatch` (registry only, no UI): how the Ctrl+Shift watcher sees keys.
//   "raw"  (default, anything unknown)  Raw Input, no permanent keyboard hook;
//   "hook"                              the pre-2026-12 observe-only WH_KEYBOARD_LL.
inline bool chordWatchUsesRawInput(const std::string& setting) { return setting != "hook"; }

// One bit per physical modifier key.
enum : uint8_t {
    kKeyLShift = 1, kKeyRShift = 2, kKeyLCtrl = 4, kKeyRCtrl = 8,
    kKeyLAlt = 16, kKeyRAlt = 32, kKeyLWin = 64, kKeyRWin = 128,
};

// hotkey.h kMod* set of a physical-key set.
inline uint8_t modsOfKeys(uint8_t keys) {
    uint8_t m = 0;
    if (keys & (kKeyLShift | kKeyRShift)) m |= kModShift;
    if (keys & (kKeyLCtrl | kKeyRCtrl)) m |= kModCtrl;
    if (keys & (kKeyLAlt | kKeyRAlt)) m |= kModAlt;
    if (keys & (kKeyLWin | kKeyRWin)) m |= kModWin;
    return m;
}

enum class RawKeyKind : uint8_t {
    Ignore,    // not a key press of the user's: fake shift (VKey 0xFF), no key at all
    Modifier,
    Other,     // any other key: a key-down cancels an armed chord
};

struct RawKey {
    RawKeyKind kind = RawKeyKind::Ignore;
    uint8_t key = 0;  // kKey* bit for a Modifier
};

// A RAWKEYBOARD event -> what it is. `vk` = VKey, `makeCode` = MakeCode, `e0` / `e1` =
// RI_KEY_E0 / RI_KEY_E1. Raw Input reports Shift / Ctrl / Alt with the generic VK: right
// Shift is scan code 0x36, right Ctrl / Alt carry E0. The left/right VKs are accepted too.
inline RawKey classifyRawKey(unsigned vk, unsigned makeCode, bool e0, bool e1) {
    RawKey r;
    if (vk == 0 || vk >= 0xFF) return r;  // 0xFF: fake shift around extended keys / overrun
    r.kind = RawKeyKind::Other;
    if (e1) return r;  // Pause (E1 1D 45): its first half is not a Ctrl press
    uint8_t key = 0;
    switch (vk) {
        case 0x10: key = makeCode == 0x36 ? kKeyRShift : kKeyLShift; break;  // VK_SHIFT
        case 0xA0: key = kKeyLShift; break;
        case 0xA1: key = kKeyRShift; break;
        case 0x11: key = e0 ? kKeyRCtrl : kKeyLCtrl; break;                  // VK_CONTROL
        case 0xA2: key = kKeyLCtrl; break;
        case 0xA3: key = kKeyRCtrl; break;
        case 0x12: key = e0 ? kKeyRAlt : kKeyLAlt; break;                    // VK_MENU
        case 0xA4: key = kKeyLAlt; break;
        case 0xA5: key = kKeyRAlt; break;
        case 0x5B: key = kKeyLWin; break;
        case 0x5C: key = kKeyRWin; break;
        default: return r;
    }
    r.kind = RawKeyKind::Modifier;
    r.key = key;
    return r;
}

// The watcher's state on the hook thread: which modifier keys are held (from the events)
// and the chord recognizer (hotkey.h ModifierChord, the TIP's own).
class RawChordWatcher {
public:
    struct Result {
        bool completed = false;     // the chord completed on this event (a release)
        bool armedChanged = false;  // armed() changed: the mouse hook joins / leaves
    };

    // One raw keyboard event, in order. `injected` (no device: SendInput, ours included)
    // is not the user's chord and changes nothing — like the hook's LLKHF_INJECTED test.
    // `caughtUp` = no further raw key is waiting; `systemKeys` = the modifier keys the
    // system reports held right now (GetAsyncKeyState), read only when caughtUp: tracked
    // keys it reports up are dropped, except this event's own key (the system state may
    // not include this event yet).
    Result key(const RawKey& k, bool down, bool injected, bool caughtUp, uint8_t systemKeys) {
        Result r;
        if (injected || k.kind == RawKeyKind::Ignore) return r;
        const bool wasArmed = chord_.armed();
        if (k.kind == RawKeyKind::Other) {
            if (down) chord_.disarm();  // Ctrl+Shift+V is a shortcut, not the switch
            r.armedChanged = wasArmed != chord_.armed();
            return r;
        }
        if (down) keys_ = static_cast<uint8_t>(keys_ | k.key);
        else keys_ = static_cast<uint8_t>(keys_ & ~k.key);
        if (caughtUp) keys_ = static_cast<uint8_t>(keys_ & (systemKeys | k.key));
        r.completed = chord_.note(modsOfKeys(keys_)) && !down;
        r.armedChanged = wasArmed != chord_.armed();
        return r;
    }
    // A mouse button went down between press and release: not a toggle.
    void click() { chord_.disarm(); }
    // (Re)start watching: `systemKeys` = the modifier keys held right now. Never armed by
    // this — a chord starts with a key press the watcher saw.
    void start(uint8_t systemKeys) {
        keys_ = systemKeys;
        chord_.disarm();
    }
    bool armed() const { return chord_.armed(); }
    uint8_t keys() const { return keys_; }

private:
    uint8_t keys_ = 0;
    ModifierChord chord_;
};

// Which low-level hooks / raw input the hook thread keeps (replaces input_switch.h
// hookNeeds when the watcher reads Raw Input):
//   keyboard hook: only while the hook types;
//   mouse hook:    typing, or — for the watcher — only while Ctrl+Shift are held together;
//   raw input:     the watcher, and the hook watchdog's second key signal while typing;
//   suspended (game / fullscreen / Chế độ game): nothing.
struct WatchNeeds {
    bool keyboard = false;
    bool mouse = false;
    bool rawInput = false;
};
// (#225) Windows stops calling a process's low-level keyboard hook for keys that go to that
// process's OWN window while the process reads Raw Input from the keyboard. Portable build:
// the hook is what types in our own windows (Settings' search box, the welcome's try box —
// there is no TIP), and Raw Input was registered whenever the hook typed (the watchdog's
// second signal), so nothing was composed there: the keys stayed as typed, and the watchdog
// "reinstalled" the hook every second (field log: "keyboard hook installed (typing)" again
// and again under VietTelexSettings, never a SendInput line). While the hook has to type in
// a window of ours: no Raw Input. The Ctrl+Shift watcher reads the hook's keys there, the
// watchdog has no second signal there. Not typing there (installed build: the TIP types in
// our windows) = nothing changes.
inline bool ownWindowNeedsHookAlone(bool typing, bool ownWindowInFront) { return typing && ownWindowInFront; }
// The Ctrl+Shift watcher reads Raw Input (`rawChord`: the chordWatch setting) — except where
// Raw Input is off for the reason above.
inline bool chordReadsRawInput(bool rawChord, bool typing, bool ownWindowInFront) {
    return rawChord && !ownWindowNeedsHookAlone(typing, ownWindowInFront);
}
inline WatchNeeds watchNeeds(bool typing, bool watchChord, bool chordArmed, bool suspended, bool rawChord,
                             bool ownWindowInFront = false) {
    WatchNeeds n;
    if (suspended) return n;
    const bool hookAlone = ownWindowNeedsHookAlone(typing, ownWindowInFront);
    n.keyboard = typing || (watchChord && !chordReadsRawInput(rawChord, typing, ownWindowInFront));
    n.mouse = typing || (watchChord && chordArmed);
    n.rawInput = !hookAlone && (n.keyboard || watchChord);
    return n;
}

}  // namespace vtx
