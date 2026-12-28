// The Ctrl+Shift watcher on Raw Input (core/chord_watch.h): no permanent keyboard hook on a
// default install. Raw keyboard events as Windows reports them (generic VKs, E0 / scan code
// for the right-hand keys), replayed through the watcher.
#include "chord_watch.h"
#include "input_switch.h"
#include "test.h"

using namespace vtx;

namespace {

// RAWKEYBOARD shapes.
const RawKey kLCtrl = classifyRawKey(0x11, 0x1D, false, false);
const RawKey kRCtrl = classifyRawKey(0x11, 0x1D, true, false);
const RawKey kLShift = classifyRawKey(0x10, 0x2A, false, false);
const RawKey kRShift = classifyRawKey(0x10, 0x36, false, false);
const RawKey kLAlt = classifyRawKey(0x12, 0x38, false, false);
const RawKey kRAlt = classifyRawKey(0x12, 0x38, true, false);
const RawKey kLWin = classifyRawKey(0x5B, 0x5B, true, false);
const RawKey kV = classifyRawKey('V', 0x2F, false, false);
const RawKey kFakeShift = classifyRawKey(0xFF, 0x2A, true, false);

// Events handled late (several queued): the system state is not consulted.
bool late(RawChordWatcher& w, const RawKey& k, bool down) { return w.key(k, down, false, false, 0).completed; }
// Handled at once: the system state already equals what the events say.
bool live(RawChordWatcher& w, const RawKey& k, bool down) {
    uint8_t sys = w.keys();
    if (k.kind == RawKeyKind::Modifier) sys = down ? (sys | k.key) : (sys & ~k.key);
    return w.key(k, down, false, true, sys).completed;
}

}  // namespace

TEST(raw_key_classification) {
    CHECK(kLCtrl.kind == RawKeyKind::Modifier && kLCtrl.key == kKeyLCtrl);
    CHECK(kRCtrl.key == kKeyRCtrl);
    CHECK(kLShift.key == kKeyLShift && kRShift.key == kKeyRShift);
    CHECK(kLAlt.key == kKeyLAlt && kRAlt.key == kKeyRAlt);
    CHECK(kLWin.key == kKeyLWin && classifyRawKey(0x5C, 0x5C, true, false).key == kKeyRWin);
    // Left/right VKs, should a driver report them.
    CHECK(classifyRawKey(0xA1, 0x36, false, false).key == kKeyRShift);
    CHECK(classifyRawKey(0xA3, 0x1D, true, false).key == kKeyRCtrl);
    CHECK(classifyRawKey(0xA4, 0x38, false, false).key == kKeyLAlt);
    CHECK(kV.kind == RawKeyKind::Other);
    // Fake shift around extended keys (VKey 0xFF) and "no key" are not key presses.
    CHECK(kFakeShift.kind == RawKeyKind::Ignore);
    CHECK(classifyRawKey(0, 0, false, false).kind == RawKeyKind::Ignore);
    // Pause = E1 1D 45: not a Ctrl press.
    CHECK(classifyRawKey(0x11, 0x1D, false, true).kind == RawKeyKind::Other);
    CHECK(modsOfKeys(kKeyLCtrl | kKeyRShift) == (kModCtrl | kModShift));
    CHECK(modsOfKeys(kKeyRAlt | kKeyLWin) == (kModAlt | kModWin));
}

TEST(raw_chord_ctrl_shift_toggles_once_on_release) {
    for (int order = 0; order < 2; ++order) {  // Ctrl first / Shift first
        RawChordWatcher w;
        CHECK(!live(w, order ? kLShift : kLCtrl, true));
        CHECK(!w.armed());
        CHECK(!live(w, order ? kLCtrl : kLShift, true));
        CHECK(w.armed());
        CHECK(live(w, kLShift, false));   // first release: the toggle
        CHECK(!w.armed());
        CHECK(!live(w, kLCtrl, false));   // second release: nothing more
        CHECK(w.keys() == 0);
    }
}

// The whole tap is already in the queue when the first event is handled: the system state
// (all released by now) must not be what the watcher goes by.
TEST(raw_chord_quick_tap_handled_late) {
    RawChordWatcher w;
    CHECK(!late(w, kLCtrl, true));
    CHECK(!late(w, kLShift, true));
    CHECK(late(w, kLShift, false));
    // Last event of the burst: caught up, everything is up.
    CHECK(!w.key(kLCtrl, false, false, true, 0).completed);
    CHECK(w.keys() == 0 && !w.armed());
}

TEST(raw_chord_left_and_right_keys) {
    const RawKey* ctrls[] = {&kLCtrl, &kRCtrl};
    const RawKey* shifts[] = {&kLShift, &kRShift};
    for (const RawKey* c : ctrls)
        for (const RawKey* s : shifts) {
            RawChordWatcher w;
            live(w, *c, true);
            live(w, *s, true);
            CHECK(w.armed());
            CHECK(live(w, *c, false));
            CHECK(!live(w, *s, false));
        }
    // Both Shifts with Ctrl: still Ctrl+Shift; releasing one Shift keeps the chord held.
    RawChordWatcher w;
    live(w, kLCtrl, true);
    live(w, kLShift, true);
    live(w, kRShift, true);
    CHECK(w.armed());
    CHECK(!live(w, kRShift, false));
    CHECK(w.armed());
    CHECK(live(w, kLShift, false));
}

TEST(raw_chord_shortcut_is_not_the_switch) {
    // Ctrl+Shift+V
    RawChordWatcher w;
    live(w, kLCtrl, true);
    live(w, kLShift, true);
    RawChordWatcher::Result r = w.key(kV, true, false, false, 0);
    CHECK(!r.completed && r.armedChanged && !w.armed());
    CHECK(!live(w, kV, false));
    CHECK(!live(w, kLShift, false));
    CHECK(!live(w, kLCtrl, false));
    // Shift+V, Ctrl+V alone, plain typing: nothing.
    live(w, kLShift, true);
    live(w, kV, true);
    live(w, kV, false);
    CHECK(!live(w, kLShift, false));
    // A third modifier (Ctrl+Shift+Alt, Ctrl+Shift+Win) is another chord.
    live(w, kLCtrl, true);
    live(w, kLShift, true);
    live(w, kLAlt, true);
    CHECK(!w.armed());
    CHECK(!live(w, kLAlt, false));  // back to Ctrl+Shift: armed again, like the hook / the TIP
    CHECK(w.armed());
    live(w, kLWin, true);
    CHECK(!live(w, kLWin, false));
    live(w, kV, true);
    CHECK(!live(w, kLShift, false));
    CHECK(!live(w, kLCtrl, false));
    // AltGr (fake left Ctrl + right Alt) then Shift: Ctrl+Alt+Shift, never the chord.
    live(w, kLCtrl, true);
    live(w, kRAlt, true);
    live(w, kLShift, true);
    CHECK(!w.armed());
    CHECK(!live(w, kLShift, false));
    CHECK(!live(w, kRAlt, false));
    CHECK(!live(w, kLCtrl, false));
}

TEST(raw_chord_key_repeat) {
    RawChordWatcher w;
    live(w, kLCtrl, true);
    live(w, kLShift, true);
    for (int i = 0; i < 30; ++i) {  // typematic repeat of the last modifier
        RawChordWatcher::Result r = w.key(kLShift, true, false, true, kKeyLCtrl | kKeyLShift);
        CHECK(!r.completed && !r.armedChanged);
    }
    CHECK(w.armed());
    CHECK(live(w, kLCtrl, false));
    // A held letter under Ctrl+Shift: disarmed at its first key-down, repeats change nothing.
    live(w, kLCtrl, true);
    live(w, kV, true);
    for (int i = 0; i < 5; ++i) CHECK(!w.key(kV, true, false, false, 0).armedChanged);
    CHECK(!live(w, kLCtrl, false));
    CHECK(!live(w, kLShift, false));
}

TEST(raw_chord_click_and_fake_shift) {
    RawChordWatcher w;
    live(w, kLCtrl, true);
    live(w, kLShift, true);
    w.click();  // Ctrl+Shift+click
    CHECK(!w.armed());
    CHECK(!live(w, kLShift, false));
    CHECK(!live(w, kLCtrl, false));
    // Ctrl+Shift+Left: fake-shift events come with the arrow; the arrow cancels.
    live(w, kLCtrl, true);
    live(w, kLShift, true);
    RawChordWatcher::Result r = w.key(kFakeShift, false, false, false, 0);
    CHECK(!r.completed && !r.armedChanged && w.armed());
    live(w, classifyRawKey(0x25, 0x4B, true, false), true);
    CHECK(!w.armed());
    w.key(kFakeShift, true, false, false, 0);
    CHECK(!live(w, kLShift, false));
    CHECK(!live(w, kLCtrl, false));
}

// SendInput (no device behind the event): ours or another program's, never the user's chord —
// what the hook did with LLKHF_INJECTED.
TEST(raw_chord_ignores_injected_input) {
    RawChordWatcher w;
    CHECK(!w.key(kLCtrl, true, true, true, 0).completed);
    CHECK(!w.key(kLShift, true, true, true, 0).completed);
    CHECK(!w.armed() && w.keys() == 0);
    CHECK(!w.key(kLShift, false, true, true, 0).completed);
    // Our own Backspaces / text while the user holds the chord do not cancel it either.
    live(w, kLCtrl, true);
    live(w, kLShift, true);
    CHECK(!w.key(classifyRawKey(0x08, 0x0E, false, false), true, true, false, 0).armedChanged);
    CHECK(live(w, kLShift, false));
}

// A release the watcher never got (Ctrl+Alt+Del, Win+L, UAC desktop, an elevated window):
// the key must not stay "held" and turn the next lone Shift into a chord.
TEST(raw_chord_drops_keys_released_unseen) {
    RawChordWatcher w;
    live(w, kLCtrl, true);
    live(w, kLAlt, true);  // Ctrl+Alt+Del: both releases happen on the secure desktop
    CHECK(w.keys() == (kKeyLCtrl | kKeyLAlt));
    // Back: Shift alone. The system says only Shift is down.
    CHECK(!w.key(kLShift, true, false, true, kKeyLShift).completed);
    CHECK(w.keys() == kKeyLShift && !w.armed());
    CHECK(!w.key(kLShift, false, false, true, 0).completed);

    // Ctrl released unseen, then Shift tapped: no toggle.
    live(w, kLCtrl, true);
    CHECK(!w.key(kLShift, true, false, true, kKeyLShift).completed);
    CHECK(!w.armed());
    CHECK(!w.key(kLShift, false, false, true, 0).completed);

    // The event's own key is kept even if the system state does not show it yet.
    CHECK(!w.key(kLCtrl, true, false, true, 0).completed);
    CHECK(w.keys() == kKeyLCtrl);
    CHECK(!w.key(kLShift, true, false, true, kKeyLCtrl).completed);
    CHECK(w.armed());
    CHECK(w.key(kLShift, false, false, true, kKeyLCtrl).completed);

    // Armed, then Ctrl turns out to be up (released unseen): the Shift release is no toggle.
    RawChordWatcher w2;
    live(w2, kLCtrl, true);
    live(w2, kLShift, true);
    CHECK(w2.armed());
    CHECK(!w2.key(kLShift, true, false, true, kKeyLShift).completed);  // repeat, Ctrl gone
    CHECK(!w2.armed());
    CHECK(!w2.key(kLShift, false, false, true, 0).completed);
}

TEST(raw_chord_start_mid_hold) {
    // Watching (re)starts while Ctrl is held (resume from game mode): Shift completes it.
    RawChordWatcher w;
    w.start(kKeyLCtrl);
    CHECK(!w.armed());
    live(w, kLShift, true);
    CHECK(w.armed());
    CHECK(live(w, kLShift, false));
    // Restart while both are held: not armed by that, the releases toggle nothing.
    w.start(kKeyLCtrl | kKeyLShift);
    CHECK(!w.armed());
    CHECK(!live(w, kLShift, false));
    CHECK(!live(w, kLCtrl, false));
}

// The point of the change: a default install (Ctrl+Shift, nothing to type by hook) keeps
// NO keyboard hook; it is in only while the hook types.
TEST(watch_needs_no_keyboard_hook_unless_typing) {
    WatchNeeds n = watchNeeds(false, true, false, false, true);  // default install, normal app
    CHECK(!n.keyboard && !n.mouse && n.rawInput);
    n = watchNeeds(false, true, true, false, true);              // Ctrl+Shift held: a click cancels
    CHECK(!n.keyboard && n.mouse && n.rawInput);
    n = watchNeeds(true, true, false, false, true);              // terminal / hook app in front
    CHECK(n.keyboard && n.mouse && n.rawInput);
    n = watchNeeds(true, false, false, false, true);             // Alt+Z / Win+Space user, hook app
    CHECK(n.keyboard && n.mouse && n.rawInput);                  // raw input: the hook watchdog
    n = watchNeeds(false, false, false, false, true);            // Alt+Z / Win+Space user, normal app
    CHECK(!n.keyboard && !n.mouse && !n.rawInput);
    n = watchNeeds(true, true, true, true, true);                // game / fullscreen
    CHECK(!n.keyboard && !n.mouse && !n.rawInput);
    // chordWatch = "hook": exactly input_switch.h hookNeeds, raw input with the keyboard hook.
    for (int bits = 0; bits < 16; ++bits) {
        const bool typing = bits & 1, watch = bits & 2, armed = bits & 4, suspended = bits & 8;
        const WatchNeeds w = watchNeeds(typing, watch, armed, suspended, false);
        const HookNeeds hk = hookNeeds(typing, watch, armed, suspended);
        CHECK(w.keyboard == hk.keyboard && w.mouse == hk.mouse && w.rawInput == hk.keyboard);
    }
    CHECK(chordWatchUsesRawInput("raw") && chordWatchUsesRawInput("") && chordWatchUsesRawInput("?"));
    CHECK(!chordWatchUsesRawInput("hook"));
}

// #225 (portable): nothing was composed in our own windows — Settings' search box kept
// "a6n", the welcome's try box kept the raw keys — while the same build typed in every other
// app. Field log: under "foreground viettelex.exe class VietTelexSettings -> hook" the
// watchdog reinstalled the hook again and again and no edit was ever sent: Raw Input saw the
// keys, the keyboard hook did not. Windows does not call a process's low-level keyboard hook
// for keys to its own window while that process reads Raw Input from the keyboard.
TEST(watch_needs_no_raw_input_while_typing_in_our_own_window) {
    // The hook types in a window of ours (portable): keyboard hook, no Raw Input.
    WatchNeeds n = watchNeeds(true, true, false, false, true, true);
    CHECK(n.keyboard && n.mouse && !n.rawInput);
    n = watchNeeds(true, false, false, false, true, true);  // Alt+Z / Win+Space user
    CHECK(n.keyboard && n.mouse && !n.rawInput);
    // The Ctrl+Shift watcher reads the hook's keys there, Raw Input everywhere else.
    CHECK(!chordReadsRawInput(true, true, true));
    CHECK(chordReadsRawInput(true, true, false));
    CHECK(chordReadsRawInput(true, false, true));
    CHECK(!chordReadsRawInput(false, true, false));  // chordWatch = "hook"
    // Before the fix (and still, in every other app): Raw Input beside the hook.
    n = watchNeeds(true, true, false, false, true, false);
    CHECK(n.keyboard && n.rawInput);
    // Our own window in front and the hook NOT typing there (installed build: the TIP types
    // in our windows; the hook stays out): exactly as in any other app.
    for (int bits = 0; bits < 16; ++bits) {
        const bool watch = bits & 1, armed = bits & 2, suspended = bits & 4, raw = bits & 8;
        const WatchNeeds own = watchNeeds(false, watch, armed, suspended, raw, true);
        const WatchNeeds other = watchNeeds(false, watch, armed, suspended, raw, false);
        CHECK(own.keyboard == other.keyboard && own.mouse == other.mouse && own.rawInput == other.rawInput);
        CHECK(!own.keyboard || !raw);  // no keyboard hook there unless chordWatch = "hook"
    }
    // Suspended (game / fullscreen): nothing, as everywhere.
    n = watchNeeds(true, true, true, true, true, true);
    CHECK(!n.keyboard && !n.mouse && !n.rawInput);
}
