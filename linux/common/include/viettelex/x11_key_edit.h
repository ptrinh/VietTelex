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
// Short form ([experimental] x11_edit = "short", #197; docs/NO-UNDERLINE-SPIKE.md §5.4): the
// injection is [S press, n × BackSpace, S release] and the text is committed with the first
// key event of any kind that arrives after the n-th BackSpace press — normally that
// BackSpace's own release. Same ordering argument as the bracket form, which only ever used
// "a later key event has reached the IM ⇒ the app has handled every key before it" (sync
// mode): the event that proves it no longer has to be a second sentinel. The opening S press
// stays: without it a user BackSpace already on its way would be counted as one of ours.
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
        CommitPass,  // short form: commit takeText() and let this key (a release) reach the app,
                     // then drain nextHeld()
    };
    enum class Form {
        Bracket,  // S, n × BackSpace, S (press + release each); commit at the second S press
        Short,    // S press, n × BackSpace, S release; commit at the first event after the n-th
                  // BackSpace press
    };

    // An edit was injected in `form`; `text` is committed when the Queue says so.
    void begin(int backspaces, std::string text, Form form = Form::Bracket);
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
    // characters are gone, the new ones must not be), held keys are dropped, and our keys still
    // travelling go to `orphans`.
    std::string abandon(Orphans &orphans);
    size_t heldCount() const { return held_.size(); }
    // An edit is on its way and every BackSpace press of it has passed to the app: until the
    // commit the old characters are gone and the new ones not there yet (debug log, #197).
    bool backspacesDone() const { return active_ && edit_ && inside_ && bsLeft_ == 0; }

private:
    Verdict onKeyShort(const Key &k, bool sentinel);
    bool active_ = false;
    bool inside_ = false;  // first sentinel seen
    bool edit_ = false;    // edit (BackSpaces + text) or replay (one key)
    bool short_ = false;   // the edit on its way uses Form::Short
    int bsLeft_ = 0;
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
