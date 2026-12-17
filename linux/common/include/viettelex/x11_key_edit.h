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
// comes back means. Keys the user typed while an edit is on its way are held and handed back
// in order once it lands. All BackSpace presses are alike: counting them in arrival order is
// enough (a user BackSpace that reached the X server before ours passes in place of one of
// ours, and our last one is then held as the user's — same keys, same order).
#pragma once

#include <cstdint>
#include <deque>
#include <string>

namespace viettelex::x11edit {

// fcitx5-gtk sync mode, from a client's environment block ("K=V\0K=V\0…", as in
// /proc/<pid>/environ): FCITX_ENABLE_SYNC_MODE or IBUS_ENABLE_SYNC_MODE set to anything but
// "", "0" or "false" (any case). The per-app list FCITX_SYNC_MODE_APPS is not read: a miss
// only keeps the preedit.
bool syncModeFromEnviron(const std::string &environ);

struct Key {
    uint32_t sym = 0;     // keysym (0 = none)
    int code = 0;         // X keycode
    uint32_t states = 0;  // frontend modifier bits, opaque here
    bool release = false;
};

constexpr uint32_t kBackSpace = 0xff08;

class Queue {
public:
    enum class Verdict {
        NotMine,  // nothing pending: process the key normally
        Pass,     // one of our own keys: let it reach the app untouched
        Swallow,  // filter it, nothing else
        Commit,   // the sentinel is back: commit takeText(), then drain the held keys
        Hold,     // a user key typed while an edit is on its way: filtered, kept for later
    };

    // An edit was injected: `backspaces` BackSpace presses + one sentinel, in this order.
    void begin(int backspaces, std::string text);
    // Waiting for injected keys to come back (an edit or replayed keys).
    bool busy() const { return active_ || !replay_.empty(); }
    Verdict onKey(const Key &k, int sentinelCode);
    std::string takeText();
    // Next held key to hand to the Session (releases are dropped). False when none is left or
    // something new is on its way (then the rest waits for it).
    bool nextHeld(Key &out);
    // A held key the Session did not take was injected again: it passes when it comes back.
    void replayInjected(int code) { replay_.push_back(code); }
    // Focus moved / reset while busy: what is still on its way is no longer ours to apply. The
    // caller gets the text to commit (only if every BackSpace already reached the app: the old
    // characters are gone, the new ones must not be), held keys are dropped, and our keys still
    // travelling go to `orphans`.
    std::string abandon(Orphans &orphans);
    size_t heldCount() const { return held_.size(); }

private:
    bool active_ = false;
    int bsLeft_ = 0;
    std::string text_;
    std::deque<Key> held_;
    std::deque<int> replay_;
};

// Our keys still travelling after an abandon(): swallowed wherever they arrive, so a BackSpace
// meant for the old field never deletes in the new one (if that one also types through us).
class Orphans {
public:
    void add(int backspaces, int sentinels, const std::deque<int> &replays);
    bool empty() const { return bs_ == 0 && sentinels_ == 0 && replays_.empty() && releases_.empty(); }
    // True = swallow this key (a press we sent, or the release of one swallowed before). The
    // first press that is not ours ends the watch: ours went elsewhere (no IM there).
    bool take(const Key &k, int sentinelCode);

private:
    int bs_ = 0, sentinels_ = 0;
    std::deque<int> replays_, releases_;
};

}  // namespace viettelex::x11edit
