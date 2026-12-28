// x11_key_edit.h — [experimental] no_underline = "forward-keys" on an X11 session: Chromium /
// Electron through the fcitx5-gtk module in SYNC mode (docs/NO-UNDERLINE-SPIKE.md §5.3).
//
// The Session runs in Direct mode there. Text goes out as commits; a change before the caret
// (tone, ơ/ư, ...) is n BackSpace keys + one "sentinel" key injected through the X server
// (XTest), and the new text is committed only when the sentinel comes back through the app and
// the IM. Measured on Chrome 159 (X11, fcitx5-gtk 5.1.1): with the module in sync mode the
// app handles every key the IM lets pass before the next key reaches the IM, so the injected
// BackSpaces are applied before the commit — ordered by construction, no timer. In the default
// async mode the module re-queues passed keys (gdk_event_put) behind later commits: not usable.
//
// Pure logic (no X, no Fcitx5): the frontend injects, this class decides what each key that
// comes back means. Every injection is bracketed by the sentinel: [S, payload, S]. Keys that come
// back before the first S were typed by the user before the injection reached the X server:
// they are held (BackSpace included — a user BackSpace is never taken for one of ours) and
// handed back in order once the second S is in. Between the two S only the payload is expected;
// a user key there would have to reach the X server between two of our fake events.
//
// The order needs no timer, but the WAIT is bounded (#197, docs/NO-UNDERLINE-SPIKE.md §5.6): if
// our keys never come back — something took them on the way — the user's keys must not be held
// until the next focus change. stalled() / Queue::giveUp() below.
//
// What is injected for an edit is editWire(): the bracket form above, or the short form
// ([experimental] x11_edit = "short", #197, docs/NO-UNDERLINE-SPIKE.md §5.4) that closes the
// bracket with the PRESS of a second marker key right behind the last BackSpace press. The
// Queue is the same for both: it only looks at marker presses, and both markers look alike to
// it (markerCode()).
//
// Keys and commits (docs/NO-UNDERLINE-SPIKE.md §5.5). The client takes text from us on two
// channels that are not ordered with each other. A key the IM does not take is applied inside
// fcitx5-gtk's blocking call, at once. A commit is a D-Bus signal: the client applies it on a
// later turn of its main loop. Two things decide how much later (both measured, Chrome 159 +
// fcitx5-gtk 5.1.1 + Fcitx5 5.1.7):
//   - Fcitx5 holds back what an engine sends during ProcessKeyEvent until the reply to that
//     call is out (InputContextEventBlocker, for clients with KeyEventOrderFix). The client's
//     main thread then wakes on the reply while another thread of it is still reading the
//     signal: any number of X events can be handled before the text (idle machine: one; busy
//     machine: two and more — "às " came out " às", and with letters as keys "án" came out
//     "ná"). So a commit from a key event is sent AHEAD of the reply (the frontend lifts the
//     block around it). The client reads its D-Bus socket in order: the signal is queued in its
//     main loop before the blocking call returns.
//   - The main loop then runs the X source (ONE event per turn in Chromium) and the queued
//     signal in the same turn, X first. So exactly one X event can still get in front of the
//     text ("b" committed, then 1 2 3 rolled over → "1b23").
// If that event is a key press, it lands BEFORE the committed text: "sinh " → "sin h", Enter
// sends the line without its last letter, ⌫ deletes the wrong character. And filtering that
// key instead does not help for a key that types nothing: Chromium hands the last filtered key
// press to the page as the keydown of a one-character commit that arrives later (measured: a
// filtered ⌫ deleted anyway and the letter was lost). So the order is kept by never having a
// commit in flight when a user key can arrive:
//   1. a letter the Session types unchanged goes to the app as the key itself (ownKey): no
//      commit at all, the common case;
//   2. any other text of a key event is committed at a marker press, like an edit with no
//      BackSpace (Queue::begin(0, …)): the X event right behind that press is the marker's own
//      release, and user keys that arrive before the marker are held and handed on after it;
//   3. what is left (text committed outside a key event; a user key the X server slipped
//      between two of our fake events): Queue::commitInFlight() — a character typed then is
//      text for a marker too (textBehindCommit), never a key in front of the text on its way.
//      Not covered: a key that types nothing while commitInFlight().
#pragma once

#include "viettelex/app.h"

#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace viettelex::x11edit {

// fcitx5-gtk sync mode, from a client's environment block ("K=V\0K=V\0…", as in
// /proc/<pid>/environ): Yes when FCITX_ENABLE_SYNC_MODE or IBUS_ENABLE_SYNC_MODE is set to
// anything but "", "0" or "false" (any case); else No. Unknown when the block is not an
// environment at all: empty, or any entry that is not NAME=VALUE with a shell-style name, or an
// empty entry. Chromium and Electron overwrite their environment area with the process title:
// Chrome leaves "7/" then NULs, an Electron child leaves a piece of its command line
// ("ash-count=0 --ozone-platform=x11 …", measured #197) — read as variables that was "No". The
// per-app list FCITX_SYNC_MODE_APPS is not read: a miss only keeps the preedit.
ClientSyncMode syncModeFromEnviron(const std::string &environ);

// The X11 window tree as the frontend reads it (XQueryTree + properties). Window 0 = none.
struct WindowTree {
    std::function<unsigned long(unsigned long)> parent;  // 0 for a top-level (parent is the root) or on error
    std::function<std::vector<unsigned long>(unsigned long)> children;
    std::function<bool(unsigned long)> isClient;  // has WM_STATE: the WM sets it on every client window it manages (ICCCM)
    std::function<long(unsigned long)> pid;       // _NET_WM_PID, 0 = none
};

struct FocusOwner {
    enum class Via {
        None,     // nothing found
        Focus,    // the focus window or an ancestor up to the client window (WM_STATE)
        Frame,    // focus was in a WM-side window (frame) with no client above it: the client inside
                  // that top-level (GNOME 44+: frames are drawn by the separate mutter-x11-frames
                  // process, which may hold the X focus)
        Active,   // _NET_ACTIVE_WINDOW, a client window, when the frame holds none
        NoWm,     // no client window and no _NET_ACTIVE_WINDOW (no WM): first _NET_WM_PID from the focus up
    };
    long pid = 0;
    Via via = Via::None;
};

// Process that owns the client window behind the X input focus. `activeWindow` = the root's
// _NET_ACTIVE_WINDOW (0 = none). Structural (no process names): the client is the window with
// WM_STATE at or above the focus; if there is none up to the top-level, the focus is in a window
// the WM put around the client (a frame, owned by the WM or its frames helper), and the client is
// the first WM_STATE window inside that top-level, else the active window if it is a client.
// Still nothing: with no _NET_ACTIVE_WINDOW (bare X server, no WM) the first _NET_WM_PID from
// the focus up, as before; with one, unknown (that pid may be the frame's own process).
FocusOwner focusOwner(unsigned long focus, unsigned long activeWindow, const WindowTree &tree);

// Atom ids of one X connection, by name. The frontend looks the focus owner up at every focus
// change into a field that could use key edits, and each XInternAtom is a round trip to the X
// server; an atom keeps its id for as long as the server runs (our open connection keeps the
// server from resetting), so an id found once is never asked again. Invalidation: a name the
// server does not know yet (0 — the lookup is "only if exists", e.g. _NET_ACTIVE_WINDOW before
// a window manager starts) is NOT remembered and is asked again next time; a lost connection
// ends the injector that owns the cache.
class AtomCache {
public:
    using Lookup = std::function<unsigned long(const char *)>;  // XInternAtom(…, only_if_exists)
    unsigned long get(const char *name, const Lookup &lookup);

private:
    std::vector<std::pair<std::string, unsigned long>> known_;  // a handful of names
};

struct Key {
    uint32_t sym = 0;     // keysym (0 = none)
    int code = 0;         // X keycode
    uint32_t states = 0;  // frontend modifier bits, opaque here
    bool release = false;
    bool raw = false;     // from passAfter(): goes to the app as is, not to the Session
};

constexpr uint32_t kBackSpace = 0xff08;

// One fake key event of an injection, in the order they are sent (one flush).
struct Fake {
    int code = 0;
    bool press = false;
    bool operator==(const Fake &o) const { return code == o.code && press == o.press; }
};

enum class Wire {
    // S↓ S↑, n × (⌫↓ ⌫↑), S↓ S↑ — the text is committed at the second S↓: the 5th key event to
    // come back for n = 1, two events after the last ⌫↓.
    Bracket,
    // S↓, (n−1) × (⌫↓ ⌫↑), ⌫↓, T↓, ⌫↑, S↑, T↑ — T is a second marker key. The text is committed
    // at T↓: the 3rd event for n = 1, the very next one after the last ⌫↓. Still six events in
    // all; the three that follow the commit are releases.
    Short,
};

// The fake key events of an edit with `backspaces` (≥ 1) BackSpaces. `sentinel2` 0 (the keyboard
// map has only one unused keycode) or equal to `sentinel`: Short is not possible, Bracket it is.
//
// Why Short is still ordered (same argument as Bracket, x11_key_edit.h top): in sync mode the
// client handles each key the IM lets pass before it gives the IM the next one, so when T↓
// reaches us the app has applied every ⌫↓ — and T↓ is right behind the last of them. ⌫↑ changes
// no text, so it may come after the commit. Both markers are key PRESSES that we filter, as in
// Bracket: Chromium applies a commit made on a filtered key press in line with the keys around
// it, while a commit made on a key release (filtered or not) was measured to land after the
// user's next key press (#197: 2 wrong words in 200 at 4 ms per key). So no release — not ⌫↑,
// not a marker's — is ever the event the text goes out with. What trails the commit (⌫↑, S↑,
// T↑) are releases: they cannot open or close a later edit.
std::vector<Fake> editWire(Wire wire, int backspaces, int backspaceCode, int sentinel, int sentinel2);

// Both marker keys are "the sentinel" to Queue and Orphans: `code` if it is neither.
inline int markerCode(int code, int sentinel, int sentinel2) {
    return sentinel2 > 0 && code == sentinel2 ? sentinel : code;
}

// Shift, Control, Alt, Super, the locks and level / group shifts: a press changes no text.
bool isModifierSym(uint32_t sym);

// Rule 1: the Session answered a key PRESS with exactly `text` and nothing else. True = let
// the key itself reach the app instead of committing: `text` is the one character that key
// types (`unicode`, 0 = none), no Ctrl / Alt / Super is held, and nothing of ours is on its way
// (`busy`: injected keys; `commitInFlight`: a commit — the key would overtake it).
bool ownKey(const Key &k, uint32_t unicode, bool ctrlAltSuper, const std::string &text, bool busy,
            bool commitInFlight);

// Rule 3: a key PRESS the Session leaves to the app while a commit may not be applied yet.
// True = its character is committed at a marker instead (ordered behind that text, and what
// follows it is held until the marker is back). False = it stays a key: modifier keys, anything
// with Ctrl / Alt / Super, and keys that type nothing (Enter, Tab, ⌫, arrows … — those cannot
// be made safe at that point, see above; rules 1 and 2 keep a commit from being in flight).
bool textBehindCommit(const Key &k, uint32_t unicode, bool ctrlAltSuper);

// A held key press the Session did not take is typed again through the X server, between two
// markers (Queue::replayInjected) — but never a modifier or lock key. Its real press already
// changed the server's modifier state and the user may still be holding it: releasing it (a
// fake press of a key that is down is a repeat, so the frontend lifts it first) and tapping it
// ends Shift / Ctrl / Alt under the user's finger — the next key arrives without it (Ctrl+Enter
// became Enter, a capital a small letter) — and toggles Caps Lock back. Nothing is lost by not
// typing it again: every later key event carries the modifier state from the server.
inline bool replayable(const Key &k) { return !k.release && !isModifierSym(k.sym); }

// How long user keys are held for keys of ours that do not come back (#197). Our keys are in
// the client's X queue ahead of every key typed after them and the client hands its queue over
// in order, so a user key waits for one round of ours: milliseconds. When ours are lost on the
// way (a keyboard grab took them, the server dropped them — bounce / slow keys —, the client
// handled them without its IM) nothing used to end the wait but a focus change or a reset: every
// key typed in that field was filtered and kept, the keyboard was dead there.
//   `waitedMs`: since the injection was sent.
//   `quietMs`: since the last key event of this client (or the injection, if none came) — the
//   client was silent that long, so its queue was empty: our keys were not in it, and the key
//   now in our hands was typed after them.
// Both, so that an edit that is merely late is not ended: a long backlog of keys typed ahead of
// ours keeps events coming (never quiet), a short hang of the client between two events it
// already had has not waited long enough. What is left is a client that hangs for a second and
// more with a user key ahead of ours in its queue: that edit is dropped (our late keys are
// swallowed as orphans). Checked only when a user key press is held (Queue::onKey → Hold): no
// timer, nothing on the path of a key that is not held — so a field that lost our keys comes
// back at the first key pressed after a short pause, a second after the edit at the earliest.
// Measured (§5.6): 1 272 keys sent at once kept 1 283 key events ahead of one edit's markers for
// 727 ms, 0.6 ms apart — the reason for `quietMs`.
constexpr long long kStallWaitMs = 1000;
constexpr long long kStallQuietMs = 200;
inline bool stalled(long long waitedMs, long long quietMs) {
    return waitedMs >= kStallWaitMs && quietMs >= kStallQuietMs;
}

class Orphans;

class Queue {
public:
    enum class Verdict {
        NotMine,  // nothing on its way: process the key normally
        Pass,     // one of our payload keys, or a key release: let it reach the app untouched
        Swallow,  // filter it, nothing else
        Hold,     // a user key typed while ours travel: filtered, kept for nextHeld()
        Commit,   // an edit's closing sentinel: commit takeText(), then drain nextHeld()
        Done,     // a replay's closing sentinel: drain nextHeld()
    };

    // An edit was injected: S, `backspaces` × BackSpace, S. `text` is committed at the second S.
    // `backspaces` 0: only text, committed at a marker press (rule 2 at the top of this file).
    void begin(int backspaces, std::string text);
    // A held key the Session did not take was injected again: S, the key, S.
    void replayInjected(int code);
    // The Session started an edit while handling `k` but did not take `k` (a space that
    // restores the word): `k` must reach the app after the edit, not before it. Filter it and
    // call this; nextHeld() returns it first, with `raw` set.
    void passAfter(const Key &k);
    // Something injected has not fully come back yet.
    bool busy() const { return active_; }
    Verdict onKey(const Key &k, int sentinelCode);
    std::string takeText();
    // Next held key press to hand to the Session. False when none is left or something new is on
    // its way (the rest then waits for it).
    bool nextHeld(Key &out);
    // Focus moved / reset while busy: what is still on its way is no longer ours to apply. The
    // caller gets the text to commit (only if every BackSpace already reached the app: the old
    // characters are gone, the new ones must not be — so always for an edit without BackSpaces),
    // held keys are dropped, and our keys still travelling go to `orphans`.
    std::string abandon(Orphans &orphans);
    // Our keys are not coming back in this field (stalled()): stop waiting. As abandon() for
    // what is ours — the text is the caller's to commit only if every BackSpace reached the app,
    // our keys still out go to `orphans` (swallowed if they turn up late) — but the user's held
    // keys are KEPT: nextHeld() hands them on, in order. Nothing the user typed is dropped here.
    std::string giveUp(Orphans &orphans);
    size_t heldCount() const { return held_.size(); }
    // The two times of stalled(), in milliseconds of any monotonic clock. What is on its way
    // now was sent at `nowMs` …
    void sentAt(long long nowMs) {
        sentMs_ = lastMs_ = nowMs;
        timed_ = true;
    }
    // … and a key event of this client arrived: call before onKey() while busy(). True = if
    // onKey() then holds the key, the wait is over: giveUp(). An injection nobody put a time on
    // (begun outside a key event) starts its wait at the first event that meets it.
    bool waitedTooLong(long long nowMs) {
        if (!active_) return false;
        if (!timed_) {
            sentAt(nowMs);
            return false;
        }
        const bool over = stalled(nowMs - sentMs_, nowMs - lastMs_);
        lastMs_ = nowMs;
        return over;
    }
    long long sentMs() const { return sentMs_; }
    // What is still out, for the log line of a stall (counts only): the opening marker is back,
    // BackSpaces not back yet, and what was injected ("edit": BackSpaces + text, "text": a
    // marker pair for text alone, "replay": a held key typed again).
    bool opened() const { return active_ && inside_; }
    int backspacesLeft() const { return active_ ? bsLeft_ : 0; }
    const char *kind() const { return !active_ ? "none" : !edit_ ? "replay" : bsTotal_ > 0 ? "edit" : "text"; }
    // An edit is on its way and every BackSpace press of it has passed to the app: from here to
    // the commit the old characters are gone and the new ones not there yet (debug log, #197).
    bool backspacesDone() const { return active_ && edit_ && inside_ && bsLeft_ == 0; }

    // ---- commits on their way (rule 3 at the top of this file) ----
    // A key event of this client arrived: call first, before anything else is done with it …
    void keyEvent() {
        appliedSeq_ = eventSeq_;
        eventSeq_ = commitSeq_;
        if (outside_) ++commitSeq_;  // counts as sent during this event, see commitInFlight()
        outside_ = false;
        inEvent_ = true;
    }
    // … and this when the frontend is done with it.
    void keyEventDone() { inEvent_ = false; }
    bool inKeyEvent() const { return inEvent_; }
    // Text was sent to the client as an IM commit.
    void committed() {
        if (inEvent_) ++commitSeq_;
        else outside_ = true;
    }
    // The client may not have applied a commit yet when it handles the key now in our hands.
    // Sent during key event n, ahead of its reply: queued in the client before n returns, applied
    // behind the X event of the next turn — so n (the rest of it) and n + 1. Sent outside a key
    // event: the client may read it as late as the reply to the next key event K, so K and K + 1.
    bool commitInFlight() const { return outside_ || commitSeq_ != appliedSeq_; }

private:
    uint64_t commitSeq_ = 0;   // commits sent so far (all of one key event count as one)
    uint64_t eventSeq_ = 0;    // … when the current key event arrived
    uint64_t appliedSeq_ = 0;  // … when the previous one arrived: those are applied by now
    bool inEvent_ = false;     // between keyEvent() and keyEventDone()
    bool outside_ = false;     // a commit was sent since the last key event ended

    bool active_ = false;
    bool inside_ = false;  // first sentinel seen
    bool edit_ = false;    // edit (BackSpaces + text) or replay (one key)
    int bsLeft_ = 0;
    int bsTotal_ = 0;      // BackSpaces of the edit on its way (kind())
    bool timed_ = false;   // sentMs_ / lastMs_ belong to what is on its way now
    long long sentMs_ = 0, lastMs_ = 0;
    int replayCode_ = 0;   // 0 = the replayed key went through
    std::string text_;
    std::deque<Key> held_;
};

// Our keys still travelling after an abandon(): swallowed wherever they arrive, so a BackSpace
// meant for the old field never deletes in the new one (if that one also types through us).
class Orphans {
public:
    void add(int backspaces, int sentinels, int replayCode);
    bool empty() const { return bs_ == 0 && sentinels_ == 0 && replays_.empty() && releases_.empty(); }
    // True = swallow this key (a press we sent, or the release of one swallowed before). The
    // first press that is not ours ends the watch: ours went elsewhere (no IM there).
    bool take(const Key &k, int sentinelCode);

private:
    int bs_ = 0, sentinels_ = 0;
    std::deque<int> replays_, releases_;
};

}  // namespace viettelex::x11edit
