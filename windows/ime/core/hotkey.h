// hotkey.h — Vietnamese/English switch hotkey (settings key `switchHotkey`).
//
// Choices (user-selectable, spec "Quyết định đã chốt" #2):
//   "ctrl-shift"  (default)  modifier-only chord handled inside the TIP: press Ctrl+Shift,
//                            release, with no other key or click in between -> toggle.
//   "win-space"               the system input switcher. The TIP registers no hotkey;
//                            the user flips between VietTelex and an English keyboard
//                            with Win+Space (Windows remembers it per app window if the
//                            user enables that in Settings > Time & language > Typing).
//   "alt-z"                   common habit: Alt+Z toggles inside the TIP (PreserveKey).
//   "off"                     no hotkey; the tray / language-bar button still toggles.
// Unknown / corrupt values fall back to the default rather than disabling switching.
#pragma once
#include <cstdint>
#include <string>

namespace vtx {

enum class SwitchHotkey : uint8_t { CtrlShift, WinSpace, AltZ, Off };

SwitchHotkey parseSwitchHotkey(const std::string& s);
const char* switchHotkeyName(SwitchHotkey h);

// Modifier bitmask for the chord recognizer.
enum : uint8_t { kModCtrl = 1, kModShift = 2, kModAlt = 4, kModWin = 8 };

// Pure state machine, port of macOS ModifierChordRecognizer. Feed every modifier
// key down/up (the current held set after the event) and every non-modifier key
// down / mouse click (disarm). Returns true exactly once when the chord completes.
class ModifierChord {
public:
    explicit ModifierChord(uint8_t target = kModCtrl | kModShift) : target_(target) {}
    void setTarget(uint8_t t) { target_ = t; armed_ = false; }
    // `held` = modifiers held AFTER this event.
    bool note(uint8_t held) {
        if (held == target_) { armed_ = true; return false; }
        bool fire = armed_ && (held & ~target_) == 0;
        armed_ = false;
        return fire;
    }
    void disarm() { armed_ = false; }
    bool armed() const { return armed_; }

private:
    uint8_t target_;
    bool armed_ = false;
};

// Ctrl+Shift seen twice (#225). Chromium hosts (Edge 159, Electron) hand a text service only
// the FIRST modifier's key-down and the LAST one's key-up, straight to OnKeyDown / OnKeyUp:
// from in there Ctrl+Shift looks like a lone Ctrl or Shift, so the chord never toggled.
// VietTelex.exe's watcher (app/core/chord_watch.h) sees every key and relays the chord to the
// TIP of the window in front (kTipChordMsg). Elsewhere (Notepad, Word) the TIP sees the same
// chord itself, and either report may come first (a posted message overtakes input):
//   * a report toggles, and leaves the other source one "same chord" credit for kEchoMs;
//   * a report that finds such a credit uses it up and does nothing.
// So each press toggles once, also for quick presses in a row and where only one source sees it.
enum class ChordSource : uint8_t { Tip, App };
class ChordEcho {
public:
    static constexpr uint64_t kEchoMs = 1000;
    // True = toggle now.
    bool report(ChordSource from, uint64_t now) {
        Credit& mine = credit_[static_cast<int>(from)];
        if (mine.count > 0 && now - mine.at <= kEchoMs) {
            --mine.count;
            return false;
        }
        mine.count = 0;
        Credit& other = credit_[from == ChordSource::Tip ? 1 : 0];
        if (now - other.at > kEchoMs) other.count = 0;
        ++other.count;
        other.at = now;
        return true;
    }
    void reset() { credit_[0] = credit_[1] = Credit{}; }

private:
    struct Credit {  // reports of this source that only repeat a chord already acted on
        unsigned count = 0;
        uint64_t at = 0;
    };
    Credit credit_[2];
};

// Alt+Z held down: the keyboard auto-repeats Z and TSF calls OnPreservedKey for every
// repeat, which used to flip Viet/Anh several times a second. One toggle per press: the
// first call latches, repeats are swallowed, and any other key event (Z or Alt released,
// another key or a fresh Alt pressed) re-arms it. Re-arming on more than Z/Alt key-up
// means a key-up the TIP never saw (focus moved mid-press) cannot block the next press.
class PressLatch {
public:
    explicit PressLatch(uint32_t vk = 'Z') : vk_(vk) {}
    // The preserved key fired. True = act on it (first of this press).
    bool fire() {
        if (latched_) return false;
        latched_ = true;
        return true;
    }
    // Every key event the TIP's key sinks see (test and real, down and up). Only a
    // key-down of the latched key itself (auto-repeat) keeps the latch.
    void noteKey(uint32_t vk, bool down) {
        if (!(down && vk == vk_)) latched_ = false;
    }
    void reset() { latched_ = false; }
    bool latched() const { return latched_; }

private:
    uint32_t vk_;
    bool latched_ = false;
};

}  // namespace vtx
