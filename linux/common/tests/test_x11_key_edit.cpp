// test_x11_key_edit — x11_key_edit.h: the ordering queue for no_underline = "forward-keys" on
// X11 (Chromium through fcitx5-gtk in sync mode) and the sync-mode check. Pure: no X, no
// frontend. A model app applies keys in the order they reach it, like the measured client.
// Builds on macOS too:
//   c++ -std=c++17 -Ilinux/common/include linux/common/tests/test_x11_key_edit.cpp
//       linux/common/src/x11_key_edit.cpp -o /tmp/t && /tmp/t

#include "viettelex/x11_key_edit.h"

#include <cstdio>
#include <deque>
#include <map>
#include <random>
#include <string>
#include <vector>

using namespace viettelex::x11edit;

static int g_fail = 0, g_pass = 0;
#define CHECK(x)                                                                    \
    do {                                                                            \
        if (x) ++g_pass;                                                            \
        else {                                                                      \
            ++g_fail;                                                               \
            std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #x); \
        }                                                                           \
    } while (0)

static std::string env(std::initializer_list<const char *> entries) {
    std::string s;
    for (const char *e : entries) {
        s += e;
        s.push_back('\0');
    }
    return s;
}

static void testSyncModeFromEnviron() {
    using M = viettelex::ClientSyncMode;
    CHECK(syncModeFromEnviron("") == M::Unknown);
    // Chrome: the environment area overwritten by the process title (measured: 1255 bytes,
    // "7/" then NULs)
    CHECK(syncModeFromEnviron(std::string("7/") + std::string(300, '\0')) == M::Unknown);
    CHECK(syncModeFromEnviron(env({"HOME=/home/u", "GTK_IM_MODULE=fcitx"})) == M::No);
    CHECK(syncModeFromEnviron(env({"HOME=/home/u", "FCITX_ENABLE_SYNC_MODE=1"})) == M::Yes);
    CHECK(syncModeFromEnviron(env({"IBUS_ENABLE_SYNC_MODE=true"})) == M::Yes);
    CHECK(syncModeFromEnviron(env({"FCITX_ENABLE_SYNC_MODE=yes"})) == M::Yes);
    CHECK(syncModeFromEnviron(env({"FCITX_ENABLE_SYNC_MODE=0"})) == M::No);
    CHECK(syncModeFromEnviron(env({"FCITX_ENABLE_SYNC_MODE=FALSE"})) == M::No);
    CHECK(syncModeFromEnviron(env({"FCITX_ENABLE_SYNC_MODE="})) == M::No);
    CHECK(syncModeFromEnviron(env({"XFCITX_ENABLE_SYNC_MODE=1", "FCITX_ENABLE_SYNC_MODEX=1"})) == M::No);
    CHECK(syncModeFromEnviron(env({"FCITX_SYNC_MODE_APPS=chrome"})) == M::No);  // not read: preedit, safe
    // last entry without its NUL
    CHECK(syncModeFromEnviron(std::string("A=1\0FCITX_ENABLE_SYNC_MODE=1", 28)) == M::Yes);
}

// #197: an Electron app overwrites its environment area with its process title. A piece of the
// command line left there (measured on a child process: "ash-count=0 --ozone-platform=x11 …"
// after the title) was read as variables ⇒ No ⇒ preedit even with "forward-keys-x11-sync". Not
// an environment ⇒ Unknown.
static void testSyncModeClobberedEnviron() {
    using M = viettelex::ClientSyncMode;
    CHECK(syncModeFromEnviron(std::string("ash-count=0 --ozone-platform=x11 --enable-crash-reporter=c0,no_channel") +
                              std::string(40, '\0')) == M::Unknown);
    // the main process title with arguments
    CHECK(syncModeFromEnviron(std::string("/opt/app/app --enable-features=X --ozone-platform=x11") + '\0') ==
          M::Unknown);
    // a fragment that starts like a name: the NULs the title leaves after it are empty entries
    CHECK(syncModeFromEnviron(std::string("count=0 --ozone-platform=x11") + std::string(8, '\0')) == M::Unknown);
    // all NULs (Electron main process, measured 485 bytes)
    CHECK(syncModeFromEnviron(std::string(485, '\0')) == M::Unknown);
    // names: shell style only
    CHECK(syncModeFromEnviron(env({"HOME=/h", "1X=1"})) == M::Unknown);
    CHECK(syncModeFromEnviron(env({"HOME=/h", "=1"})) == M::Unknown);
    CHECK(syncModeFromEnviron(env({"HOME=/h", "A B=1"})) == M::Unknown);
    CHECK(syncModeFromEnviron(env({"_X=1", "a1=2", "HOME=/h"})) == M::No);
    // values may hold anything
    CHECK(syncModeFromEnviron(env({"PS1=a b = c", "FCITX_ENABLE_SYNC_MODE=1"})) == M::Yes);
}

// #197: GNOME 44+ draws window frames in a separate process (mutter-x11-frames); the frame is a
// top-level owned by that process, the client window its child. Measured tree (GNOME Shell
// 46 X11, an Electron window with a server-side frame):
//   frame 0x600004  pid=frames  no WM_STATE  _MUTTER_FRAME_FOR=0x800003
//     0x600005      no pid      no WM_STATE  (frame's own child)
//     0x800003      pid=app     WM_STATE     (client; _NET_ACTIVE_WINDOW)
// The focus on the frame used to give the frames process's pid ⇒ its environment ⇒ No.
namespace {
struct FakeWin {
    unsigned long parent = 0;  // 0 = top-level
    std::vector<unsigned long> children;
    bool client = false;
    long pid = 0;
};
struct FakeTree {
    std::map<unsigned long, FakeWin> w;
    WindowTree tree() {
        WindowTree t;
        t.parent = [this](unsigned long x) { auto it = w.find(x); return it == w.end() ? 0UL : it->second.parent; };
        t.children = [this](unsigned long x) {
            auto it = w.find(x);
            return it == w.end() ? std::vector<unsigned long>{} : it->second.children;
        };
        t.isClient = [this](unsigned long x) { auto it = w.find(x); return it != w.end() && it->second.client; };
        t.pid = [this](unsigned long x) { auto it = w.find(x); return it == w.end() ? 0L : it->second.pid; };
        return t;
    }
    void add(unsigned long id, unsigned long parent, bool client, long pid) {
        w[id].parent = parent;
        w[id].client = client;
        w[id].pid = pid;
        if (parent) w[parent].children.push_back(id);
    }
};
constexpr long kFrames = 100, kApp = 200;
FakeTree gnomeFramed() {
    FakeTree f;
    f.add(0x600004, 0, false, kFrames);
    f.add(0x600005, 0x600004, false, 0);
    f.add(0x800003, 0x600004, true, kApp);
    return f;
}
}  // namespace

static void testFocusOwnerGnomeFrame() {
    using Via = FocusOwner::Via;
    FakeTree f = gnomeFramed();
    const WindowTree t = f.tree();
    // focus on the client (the usual case, measured)
    FocusOwner o = focusOwner(0x800003, 0x800003, t);
    CHECK(o.pid == kApp && o.via == Via::Focus);
    // focus on the frame window: the client inside it, not the frames process
    o = focusOwner(0x600004, 0x800003, t);
    CHECK(o.pid == kApp && o.via == Via::Frame);
    // on the frame's own child window (no pid there; its parent is the frame)
    o = focusOwner(0x600005, 0x800003, t);
    CHECK(o.pid == kApp && o.via == Via::Frame);
    // same without _NET_ACTIVE_WINDOW: the tree alone decides
    o = focusOwner(0x600004, 0, t);
    CHECK(o.pid == kApp && o.via == Via::Frame);
    // focus in a child window of the client (toolkit subwindow without pid)
    f.add(0x800010, 0x800003, false, 0);
    o = focusOwner(0x800010, 0x800003, f.tree());
    CHECK(o.pid == kApp && o.via == Via::Focus);
}

static void testFocusOwnerFallbacks() {
    using Via = FocusOwner::Via;
    // client window without _NET_WM_PID inside a frame: unknown — never the frame's process
    {
        FakeTree f;
        f.add(0x10, 0, false, kFrames);
        f.add(0x11, 0x10, true, 0);
        CHECK(focusOwner(0x11, 0x11, f.tree()).pid == 0);
        CHECK(focusOwner(0x10, 0x11, f.tree()).pid == 0);
    }
    // frame that does not contain the client (WM design without reparenting): the active window
    {
        FakeTree f;
        f.add(0x10, 0, false, kFrames);
        f.add(0x20, 0, true, kApp);
        FocusOwner o = focusOwner(0x10, 0x20, f.tree());
        CHECK(o.pid == kApp && o.via == Via::Active);
        // active window that is not a client is not trusted; with a WM present ⇒ unknown
        CHECK(focusOwner(0x10, 0x10, f.tree()).pid == 0);
    }
    // bare X server, no WM: no WM_STATE anywhere, no _NET_ACTIVE_WINDOW ⇒ first pid up (as before)
    {
        FakeTree f;
        f.add(0x30, 0, false, kApp);
        f.add(0x31, 0x30, false, 0);
        FocusOwner o = focusOwner(0x31, 0, f.tree());
        CHECK(o.pid == kApp && o.via == Via::NoWm);
    }
    // nothing at all; None / PointerRoot focus (0 / 1)
    {
        FakeTree f;
        f.add(0x40, 0, false, 0);
        CHECK(focusOwner(0x40, 0, f.tree()).via == Via::None);
        CHECK(focusOwner(0, 0, f.tree()).pid == 0);
        CHECK(focusOwner(1, 0, f.tree()).pid == 0);
    }
    // a parent cycle (corrupt answers) or a very deep tree ends
    {
        FakeTree f;
        f.add(0x50, 0, false, 0);
        f.w[0x50].parent = 0x51;
        f.add(0x51, 0x50, false, 0);
        CHECK(focusOwner(0x50, 0, f.tree()).pid == 0);
    }
}

constexpr int kSentinel = 248;
static Key press(uint32_t sym, int code) { return Key{sym, code, 0, false}; }
static Key release(uint32_t sym, int code) { return Key{sym, code, 0, true}; }
static Key bs() { return press(kBackSpace, 22); }
static Key sentinel() { return press(0, kSentinel); }

using V = Queue::Verdict;

static void testEditRoundTrip() {
    Queue q;
    CHECK(!q.busy());
    CHECK(q.onKey(press('a', 38), kSentinel) == V::NotMine);
    q.begin(2, "ấn");
    CHECK(q.busy());
    CHECK(q.onKey(sentinel(), kSentinel) == V::Swallow);
    CHECK(q.onKey(release(0, kSentinel), kSentinel) == V::Swallow);
    CHECK(q.onKey(bs(), kSentinel) == V::Pass);
    CHECK(q.onKey(release(kBackSpace, 22), kSentinel) == V::Pass);
    CHECK(q.onKey(bs(), kSentinel) == V::Pass);
    CHECK(q.onKey(sentinel(), kSentinel) == V::Commit);
    CHECK(q.takeText() == "ấn");
    CHECK(!q.busy());
    // the sentinel's release (and a stray late one) never reaches the app
    CHECK(q.onKey(release(0, kSentinel), kSentinel) == V::Swallow);
    CHECK(q.onKey(sentinel(), kSentinel) == V::Swallow);
    Key k;
    CHECK(!q.nextHeld(k));
}

static void testUserKeysHeldInOrder() {
    Queue q;
    q.begin(1, "á");
    // keys the user typed before our injection reached the X server come back first — a
    // BackSpace among them is the user's, never one of ours
    CHECK(q.onKey(bs(), kSentinel) == V::Hold);
    CHECK(q.onKey(press(' ', 65), kSentinel) == V::Hold);
    CHECK(q.onKey(release(' ', 65), kSentinel) == V::Pass);
    CHECK(q.onKey(sentinel(), kSentinel) == V::Swallow);
    CHECK(q.onKey(bs(), kSentinel) == V::Pass);
    Key k;
    CHECK(!q.nextHeld(k));  // still waiting for the closing sentinel
    CHECK(q.onKey(sentinel(), kSentinel) == V::Commit);
    CHECK(q.nextHeld(k) && k.sym == kBackSpace);
    CHECK(q.nextHeld(k) && k.sym == ' ');
    CHECK(!q.nextHeld(k));
    // more ⌫ inside the brackets than we sent: not ours, held
    q.begin(1, "ợ");
    CHECK(q.onKey(sentinel(), kSentinel) == V::Swallow);
    CHECK(q.onKey(bs(), kSentinel) == V::Pass);
    CHECK(q.onKey(bs(), kSentinel) == V::Hold);
    CHECK(q.onKey(sentinel(), kSentinel) == V::Commit);
    CHECK(q.takeText() == "ợ");
    CHECK(q.nextHeld(k) && k.sym == kBackSpace);
}

static void testReplayedKeys() {
    Queue q;
    q.begin(1, "à");
    CHECK(q.onKey(press(0xff0d, 36), kSentinel) == V::Hold);  // Enter
    CHECK(q.onKey(press('x', 53), kSentinel) == V::Hold);
    CHECK(q.onKey(sentinel(), kSentinel) == V::Swallow);
    CHECK(q.onKey(bs(), kSentinel) == V::Pass);
    CHECK(q.onKey(sentinel(), kSentinel) == V::Commit);
    Key k;
    CHECK(q.nextHeld(k) && k.code == 36);
    q.replayInjected(36);  // the Session did not take Enter: injected again, S Enter S
    CHECK(q.busy());
    CHECK(!q.nextHeld(k));  // 'x' waits behind the replayed Enter
    CHECK(q.onKey(press('y', 29), kSentinel) == V::Hold);  // typed later, before our S
    CHECK(q.onKey(sentinel(), kSentinel) == V::Swallow);
    CHECK(q.onKey(press(0xff0d, 36), kSentinel) == V::Pass);
    CHECK(q.onKey(sentinel(), kSentinel) == V::Done);
    CHECK(!q.busy());
    CHECK(q.nextHeld(k) && k.sym == 'x');
    CHECK(q.nextHeld(k) && k.sym == 'y');
}

// A space that restores the word starts an edit but is the app's: it must land after the edit
// (measured before the fix: "chuyeenj⌫␣" → "chuyệeej", the injected ⌫ ate the space).
static void testPassAfter() {
    Queue q;
    q.begin(1, "eej");
    q.passAfter(press(' ', 65));
    CHECK(q.onKey(press('n', 57), kSentinel) == V::Hold);  // typed after the space
    CHECK(q.onKey(sentinel(), kSentinel) == V::Swallow);
    CHECK(q.onKey(bs(), kSentinel) == V::Pass);
    Key k;
    CHECK(!q.nextHeld(k));
    CHECK(q.onKey(sentinel(), kSentinel) == V::Commit);
    CHECK(q.takeText() == "eej");
    CHECK(q.nextHeld(k) && k.sym == ' ' && k.raw);
    CHECK(q.nextHeld(k) && k.sym == 'n' && !k.raw);
    CHECK(!q.nextHeld(k));
}

static void testAbandon() {
    Orphans o;
    Queue q;
    q.begin(2, "ế");
    CHECK(q.onKey(sentinel(), kSentinel) == V::Swallow);
    CHECK(q.onKey(bs(), kSentinel) == V::Pass);
    CHECK(q.onKey(press('a', 38), kSentinel) == V::Hold);
    CHECK(q.abandon(o).empty());  // one ⌫ still out: the old text is not gone, no commit
    CHECK(!q.busy() && q.heldCount() == 0);
    CHECK(!o.empty());
    // the travelling ⌫ and sentinel show up in another field: swallowed, releases too
    CHECK(o.take(bs(), kSentinel));
    CHECK(o.take(release(kBackSpace, 22), kSentinel));
    CHECK(o.take(sentinel(), kSentinel));
    CHECK(o.take(release(0, kSentinel), kSentinel));
    CHECK(o.empty());
    CHECK(!o.take(bs(), kSentinel));  // a real ⌫ later is the user's
    // every ⌫ through: the new text is due
    Queue q2;
    q2.begin(1, "ở");
    CHECK(q2.onKey(sentinel(), kSentinel) == V::Swallow);
    CHECK(q2.onKey(bs(), kSentinel) == V::Pass);
    Orphans o2;
    CHECK(q2.abandon(o2) == "ở");
    CHECK(o2.take(sentinel(), kSentinel));
    CHECK(!o2.empty());  // its release is still due
    CHECK(o2.take(release(0, kSentinel), kSentinel));
    CHECK(o2.empty());
    // nothing back yet: both sentinels and all ⌫ are orphans; ours went somewhere without the
    // IM: the first foreign key ends the watch
    Orphans o3;
    Queue q3;
    q3.begin(3, "ữ");
    CHECK(q3.abandon(o3).empty());
    CHECK(!o3.take(press('k', 45), kSentinel));
    CHECK(o3.empty());
    CHECK(!o3.take(bs(), kSentinel));
    // a replay abandoned: its key is an orphan too
    Orphans o4;
    Queue q4;
    q4.replayInjected(36);
    q4.abandon(o4);
    CHECK(o4.take(sentinel(), kSentinel));
    CHECK(o4.take(press(0xff0d, 36), kSentinel));
    CHECK(o4.take(sentinel(), kSentinel));
    CHECK(o4.empty() == false);  // releases still expected
}

// Random X orders: the user's keys reach the X server before our injection, or after it (never
// inside: that would take a real key event landing between two fake events of one batch). The
// model app applies what passes, in order; the Session hands held keys on in order (letters are
// committed, ⌫ replayed through the server). The result must equal applying the edit, then the
// user keys — whatever the split.
static void testRandomOrders() {
    std::mt19937 rng(197);
    for (int round = 0; round < 20000; ++round) {
        Queue q;
        std::string screen = "abcdef";
        const int n = 1 + int(rng() % 3);
        const std::string text = std::string(size_t(n), 'X');
        q.begin(n, text);
        std::vector<Key> user;
        for (int i = int(rng() % 5); i > 0; --i) user.push_back(rng() % 3 ? press('p' + uint32_t(rng() % 5), 30) : bs());
        size_t cut = rng() % (user.size() + 1);
        std::deque<Key> wire(user.begin(), user.begin() + long(cut));
        auto inject = [&](std::vector<Key> payload) {
            wire.push_back(sentinel());
            for (auto &k : payload) wire.push_back(k);
            wire.push_back(sentinel());
        };
        inject(std::vector<Key>(size_t(n), bs()));
        wire.insert(wire.end(), user.begin() + long(cut), user.end());
        auto apply = [&](const Key &k) {
            if (k.sym == kBackSpace) {
                if (!screen.empty()) screen.pop_back();
            } else {
                screen.push_back(char(k.sym));
            }
        };
        auto drain = [&]() {
            Key h;
            while (q.nextHeld(h)) {
                if (h.sym == kBackSpace) {
                    q.replayInjected(h.code);  // not taken by the Session: typed again, behind all
                    inject({h});  // behind everything already on the wire
                } else {
                    apply(h);  // committed by the Session
                }
            }
        };
        int guard = 0;
        while (!wire.empty() && ++guard < 1000) {
            Key k = wire.front();
            wire.pop_front();
            switch (q.onKey(k, kSentinel)) {
            case V::Pass:
            case V::NotMine: apply(k); break;
            case V::Commit:
                screen += q.takeText();
                drain();
                break;
            case V::Done: drain(); break;
            default: break;
            }
        }
        std::string expect = "abcdef";
        expect.resize(expect.size() - size_t(n));
        expect += text;
        for (const Key &k : user) {
            if (k.sym == kBackSpace) {
                if (!expect.empty()) expect.pop_back();
            } else {
                expect.push_back(char(k.sym));
            }
        }
        CHECK(screen == expect);
        CHECK(!q.busy() && q.heldCount() == 0);
        if (screen != expect) break;
    }
}

// MARK: - keys and commits (docs/NO-UNDERLINE-SPIKE.md §5.5)

static void testOwnKey() {
    const Key b = press('b', 56), B = press('B', 56), space = press(' ', 65);
    // the Session typed exactly what the key types: the key itself goes to the app
    CHECK(ownKey(b, 'b', false, "b", false, false));
    CHECK(ownKey(B, 'B', false, "B", false, false));  // Shift / Caps Lock: the keysym already says so
    CHECK(ownKey(press('1', 10), '1', false, "1", false, false));
    CHECK(ownKey(press(0xe9, 38), 0xe9, false, "é", false, false));      // a layout with é on a key
    CHECK(ownKey(press(0x1001ea1, 38), 0x1ea1, false, "ạ", false, false));
    CHECK(ownKey(press(0x1000000 | 0x1f600, 38), 0x1f600, false, "\xf0\x9f\x98\x80", false, false));
    // anything else it typed is a commit: another letter, more than one, nothing
    CHECK(!ownKey(b, 'b', false, "B", false, false));   // capitalised by the Session
    CHECK(!ownKey(press('w', 25), 'w', false, "ư", false, false));
    CHECK(!ownKey(b, 'b', false, "bb", false, false));
    CHECK(!ownKey(b, 'b', false, "", false, false));
    CHECK(!ownKey(space, ' ', false, "“", false, false));
    // never while something of ours is on its way: the key would overtake it
    CHECK(!ownKey(b, 'b', false, "b", true, false));
    CHECK(!ownKey(b, 'b', false, "b", false, true));
    // never a shortcut, a release, a key that types nothing
    CHECK(!ownKey(b, 'b', true, "b", false, false));
    CHECK(!ownKey(release('b', 56), 'b', false, "b", false, false));
    CHECK(!ownKey(press(0xff0d, 36), 0x0d, false, "\r", false, false));
    CHECK(!ownKey(press(0xff09, 23), 0x09, false, "\t", false, false));
    CHECK(!ownKey(press(0xffff, 119), 0x7f, false, "\x7f", false, false));
    CHECK(!ownKey(press(0xffe1, 50), 0, false, "", false, false));
    CHECK(!ownKey(b, 0, false, "b", false, false));
    CHECK(!ownKey(b, 0xd800, false, "b", false, false));
    CHECK(!ownKey(b, 0x110000, false, "b", false, false));
}

static void testTextBehindCommit() {
    const Key space = press(' ', 65), comma = press(',', 59), one = press('1', 10);
    // a character is committed, with or without Shift
    CHECK(textBehindCommit(space, ' ', false));
    CHECK(textBehindCommit(comma, ',', false));
    CHECK(textBehindCommit(one, '1', false));
    CHECK(textBehindCommit(one, '!', false));
    CHECK(textBehindCommit(press(0xff80, 65), ' ', false));  // KP_Space
    CHECK(textBehindCommit(press(0x1001ea1, 38), 0x1ea1, false));
    // Enter, Tab, ⌫, Delete, Escape, arrows, F-keys stay keys — always
    CHECK(!textBehindCommit(press(0xff0d, 36), 0x0d, false));
    CHECK(!textBehindCommit(press(0xff8d, 104), 0x0d, false));  // KP_Enter
    CHECK(!textBehindCommit(press(0xff09, 23), 0x09, false));
    CHECK(!textBehindCommit(bs(), 0x08, false));
    CHECK(!textBehindCommit(press(0xffff, 119), 0x7f, false));
    CHECK(!textBehindCommit(press(0xff1b, 9), 0x1b, false));
    CHECK(!textBehindCommit(press(0xff51, 113), 0, false));
    CHECK(!textBehindCommit(press(0xffc2, 71), 0, false));
    // shortcuts are never turned into text
    CHECK(!textBehindCommit(press('v', 55), 'v', true));
    CHECK(!textBehindCommit(space, ' ', true));
    // modifier keys, releases
    for (uint32_t sym : {0xffe1u, 0xffe2u, 0xffe3u, 0xffe4u, 0xffe5u, 0xffe9u, 0xffeau, 0xffebu, 0xffecu, 0xfe03u,
                         0xfe11u, 0xff7eu, 0xff7fu})
        CHECK(isModifierSym(sym) && !textBehindCommit(press(sym, 50), 0, false));
    for (uint32_t sym : {uint32_t(' '), uint32_t('a'), 0xff0du, 0xff08u, 0xff09u, 0xff1bu, 0xff51u, 0xffffu, 0xffc2u, 0u})
        CHECK(!isModifierSym(sym));
    CHECK(!textBehindCommit(release(' ', 65), ' ', false));
}

static void testCommitInFlight() {
    Queue q;
    auto event = [&q] {  // a key event in which nothing is committed
        q.keyEvent();
        const bool f = q.commitInFlight();
        q.keyEventDone();
        return f;
    };
    CHECK(!q.commitInFlight() && !q.inKeyEvent());
    CHECK(!event());
    // sent while handling event n, ahead of its reply …
    q.keyEvent();
    CHECK(q.inKeyEvent() && !q.commitInFlight());
    q.committed();
    CHECK(q.commitInFlight());  // … a key passed on in that same event would be ahead of it
    q.committed();              // (a second one in the same event changes nothing)
    q.keyEventDone();
    CHECK(q.commitInFlight());
    CHECK(event());   // n + 1: the one X event the client handles before the text
    CHECK(!event());  // n + 2: applied
    CHECK(!event());
    // sent outside a key event (a picked suggestion, a text tool): the client may read it as
    // late as the reply to the next key event K — K and K + 1
    q.committed();
    CHECK(q.commitInFlight());
    CHECK(event());   // K
    CHECK(event());   // K + 1
    CHECK(!event());  // K + 2
    // every commit starts the count again
    q.keyEvent();
    q.committed();
    q.keyEventDone();
    q.keyEvent();
    CHECK(q.commitInFlight());
    q.committed();
    q.keyEventDone();
    CHECK(event());
    CHECK(!event());
    // outside, then one more in the next event
    q.committed();
    q.keyEvent();
    q.committed();
    q.keyEventDone();
    CHECK(event());
    CHECK(!event());
    // an edit or its abandon does not touch it
    q.committed();
    q.begin(1, "á");
    Orphans o;
    q.abandon(o);
    CHECK(q.commitInFlight());
}

// Text alone at a marker: an edit without BackSpaces.
static void testTextAtMarker() {
    Queue q;
    q.begin(0, "W");
    CHECK(q.busy() && q.backspacesDone() == false);
    CHECK(q.onKey(press(0xff0d, 36), kSentinel) == V::Hold);  // typed before our markers reached the server
    CHECK(q.onKey(bs(), kSentinel) == V::Hold);               // the user's: we sent none
    CHECK(q.onKey(sentinel(), kSentinel) == V::Swallow);
    CHECK(q.onKey(release(0, kSentinel), kSentinel) == V::Swallow);
    CHECK(q.onKey(sentinel(), kSentinel) == V::Commit);
    CHECK(q.takeText() == "W");
    Key k;
    CHECK(q.nextHeld(k) && k.code == 36);
    CHECK(q.nextHeld(k) && k.sym == kBackSpace);
    CHECK(q.onKey(release(0, kSentinel), kSentinel) == V::Swallow);
    // focus moves before the markers are back: nothing was deleted, so the text is still due
    // (an edit WITH BackSpaces is dropped unless all of them are through — testAbandon)
    Queue q2;
    Orphans o;
    q2.begin(0, "ư");
    CHECK(q2.onKey(press('x', 53), kSentinel) == V::Hold);
    CHECK(q2.abandon(o) == "ư");
    CHECK(!q2.busy() && q2.heldCount() == 0);
    CHECK(o.take(sentinel(), kSentinel) && o.take(release(0, kSentinel), kSentinel));
    CHECK(o.take(sentinel(), kSentinel) && o.take(release(0, kSentinel), kSentinel));
    CHECK(o.empty());
    Queue q3;
    Orphans o3;
    q3.begin(0, "ơ");
    CHECK(q3.onKey(sentinel(), kSentinel) == V::Swallow);
    CHECK(q3.abandon(o3) == "ơ");
    CHECK(o3.take(sentinel(), kSentinel));
    CHECK(!o3.take(bs(), kSentinel));  // no BackSpace of ours is out
}

// The client as measured (Chrome 159 + fcitx5-gtk 5.1.1 in sync mode, Fcitx5 5.1.7, §5.5): each
// turn of its main loop hands ONE X event to the IM — a key the IM lets pass is applied at once
// — and then applies the commits that are queued in the loop by then, in the order sent.
//   - A commit sent during a key event AHEAD of its reply is queued before that turn ends: it
//     is applied in the next turn, behind that turn's X event.
//   - The way Fcitx5 sends it by itself — behind the reply — the client's main thread and the
//     thread that reads the signal race: `lag` more turns go by (0 on an idle machine; 1 and
//     more were measured on a busy one).
//   - A commit sent outside a key event is read some time before the reply to the next key
//     event K: applied at once, behind K, or behind K + 1 (`outsideLag` 0, 1, 2).
// And a one-character commit takes the last filtered key press with it as its keydown: a
// filtered ⌫ then deletes after all and the character is lost (measured).
// The IM below is the frontend's keyEvent(): a–e are typed unchanged, 'w' types "W" (the
// Session changed the letter, nothing to delete), 'z' is an edit (⌫ + "Z"), every other key is
// left to the app. kOutside is not a key: text committed outside a key event (a suggestion).
constexpr uint32_t kOutside = 1;
struct Client {
    bool ordered = true;  // false = up to 1.0.46: letters committed, other keys passed at once
    int lag = 0;          // !ordered: turns a commit loses to the reply it is sent behind
    int outsideLag = 2;   // 0 … 2, see above
    Queue q;
    std::deque<Key> wire;  // X events that reached the client, in X order
    struct Sent {
        std::string text;
        long ready;  // applied at the end of the first turn ≥ this
    };
    std::deque<Sent> queued;  // commits (D-Bus signals) not applied yet
    long turnNo = 0;
    bool inEvent = false;
    std::string screen;
    bool filteredPress = false;  // the last key press was filtered …
    Key lastFiltered;            // … and this is it
    int rawLetters = 0, markers = 0, texts = 0, replays = 0;

    static bool letter(const Key &k) { return k.sym >= 'a' && k.sym <= 'e'; }
    static void applyKey(std::string &s, const Key &k) {
        if (k.release || isModifierSym(k.sym) || k.code == kSentinel) return;
        if (k.sym == kBackSpace) {
            if (!s.empty()) s.pop_back();
        } else if (k.sym == 0xff0d) {
            s.push_back('\n');
        } else if (k.sym >= 0x20 && k.sym < 0x7f) {
            s.push_back(char(k.sym));
        }
    }
    void commit(const std::string &t) {
        queued.push_back({t, inEvent ? turnNo + 1 + (ordered ? 0 : lag) : turnNo + outsideLag});
        q.committed();
    }
    void applyReady() {
        while (!queued.empty() && queued.front().ready <= turnNo) {
            const std::string t = queued.front().text;
            queued.pop_front();
            if (filteredPress && lastFiltered.sym == kBackSpace && t.size() == 1) {
                applyKey(screen, lastFiltered);  // the filtered ⌫ as the commit's keydown; the char is lost
            } else {
                screen += t;
            }
            filteredPress = false;
        }
    }
    void inject(const std::vector<Key> &payload) {  // behind everything already on the wire
        wire.push_back(sentinel());
        wire.push_back(release(0, kSentinel));
        for (const Key &k : payload) {
            wire.push_back(k);
            wire.push_back(release(k.sym, k.code));
        }
        wire.push_back(sentinel());
        wire.push_back(release(0, kSentinel));
    }
    // The Session's answer to a key press it takes: BackSpaces + text (FcitxClient::x11Edit).
    void typed(const Key &k, int backspaces, const std::string &text, bool live, bool &ownKeyOut) {
        ownKeyOut = false;
        if (backspaces > 0) {
            q.begin(backspaces, text);
            inject(std::vector<Key>(size_t(backspaces), bs()));
        } else if (!ordered || !live) {
            commit(text);  // 1.0.46, and held keys handed on at a marker
        } else if (ownKey(k, k.sym, false, text, q.busy(), q.commitInFlight())) {
            ownKeyOut = true;
            ++rawLetters;
        } else {
            q.begin(0, text);
            inject({});
            ++markers;
        }
    }
    bool session(const Key &k, bool live, bool &ownKeyOut) {  // true = the Session took the key
        ownKeyOut = false;
        if (letter(k)) typed(k, 0, std::string(1, char(k.sym)), live, ownKeyOut);
        else if (k.sym == 'w') typed(k, 0, "W", live, ownKeyOut);
        else if (k.sym == 'z') typed(k, 1, "Z", live, ownKeyOut);
        else return false;
        return true;
    }
    void drain() {
        Key h;
        bool own = false;
        while (q.nextHeld(h)) {
            if (!h.raw && session(h, false, own)) continue;
            if (h.sym >= 0x20 && h.sym < 0x7f) {
                commit(std::string(1, char(h.sym)));
            } else if (replayable(h)) {
                q.replayInjected(h.code);
                inject({h});
                ++replays;
            }
        }
    }
    // True = the key goes on to the app as a key.
    bool im(const Key &k) {
        q.keyEvent();
        inEvent = true;
        const bool passed = handle(k);
        inEvent = false;
        q.keyEventDone();
        return passed;
    }
    bool handle(const Key &k) {
        switch (q.onKey(k, kSentinel)) {
        case V::NotMine: break;
        case V::Pass: return true;
        case V::Commit:
            commit(q.takeText());
            drain();
            return false;
        case V::Done:
            drain();
            return false;
        default: return false;
        }
        if (k.release) return true;
        bool own = false;
        if (session(k, true, own)) return own;
        if (ordered && q.commitInFlight() && textBehindCommit(k, k.sym >= 0x20 && k.sym < 0x7f ? k.sym : 0, false)) {
            q.begin(0, std::string(1, char(k.sym)));  // its character, at a marker like any other text
            inject({});
            ++texts;
            return false;
        }
        return true;
    }
    void turn() {
        if (!wire.empty() && wire.front().sym == kOutside) {  // between two turns
            wire.pop_front();
            commit("#");
            applyReady();
            return;
        }
        ++turnNo;
        if (!wire.empty()) {
            const Key k = wire.front();
            wire.pop_front();
            const bool passed = im(k);
            if (passed) applyKey(screen, k);
            if (!k.release) {
                filteredPress = !passed;
                lastFiltered = k;
            }
        }
        applyReady();
    }
    // Keys that are all on the wire already (typed faster than the client reads).
    std::string type(const std::vector<Key> &keys) {
        feed(keys);
        return settle();
    }
    // Keys that reach the X server only now: after everything before them was handled, but not
    // waiting for commits still on their way.
    void feed(const std::vector<Key> &keys) {
        wire.insert(wire.end(), keys.begin(), keys.end());
        for (int n = 0; n < 10000 && !wire.empty(); ++n) turn();
    }
    std::string settle() {
        for (int n = 0; n < 10000 && (!wire.empty() || !queued.empty()); ++n) turn();
        return screen;
    }
};

static int codeOf(uint32_t sym) { return sym == kBackSpace ? 22 : sym == 0xff0d ? 36 : sym == 0xffe1 ? 50 : int(sym); }
static Key down(uint32_t sym) { return press(sym, codeOf(sym)); }
static Key up(uint32_t sym) { return release(sym, codeOf(sym)); }

// The measured failures, key for key (rolled-over keys: the next one is down before the last is
// up), and the same keys with the release in between, which were never wrong.
static void testKeyOvertakesCommit() {
    auto run = [](bool ordered, std::vector<Key> keys) {
        Client c;
        c.ordered = ordered;
        return c.type(keys);
    };
    const uint32_t enter = 0xff0d, shift = 0xffe1, out = kOutside;
    // up to 1.0.46: "sinh mềm" → "sin hmềm", Enter ahead of the last letter, ⌫ deleting the
    // wrong character, and exactly one key getting ahead (measured "b123" → "1b23")
    CHECK(run(false, {down('b'), down(' '), up('b'), up(' ')}) == " b");
    CHECK(run(false, {down('b'), down('1'), down('2'), down('3')}) == "1b23");
    CHECK(run(false, {down('b'), down(enter), up('b'), up(enter)}) == "\nb");
    CHECK(run(false, {down('a'), up('a'), down('b'), down(kBackSpace), up('b'), up(kBackSpace)}) == "b");
    CHECK(run(false, {down('d'), up('d'), down('e'), up('e'), down('c'), up('c'), down('a'), down(' '), up('a'),
                      up(' '), down('b')}) == "dec ab");
    // the same keys now
    CHECK(run(true, {down('b'), down(' '), up('b'), up(' ')}) == "b ");
    CHECK(run(true, {down('b'), down('1'), down('2'), down('3')}) == "b123");
    CHECK(run(true, {down('b'), down(enter), up('b'), up(enter)}) == "b\n");
    CHECK(run(true, {down('a'), up('a'), down('b'), down(kBackSpace), up('b'), up(kBackSpace)}) == "a");
    CHECK(run(true, {down('d'), up('d'), down('e'), up('e'), down('c'), up('c'), down('a'), down(' '), up('a'),
                     up(' '), down('b')}) == "deca b");
    // a letter the Session changed (no BackSpace), rolled over into Enter / ⌫ / space
    CHECK(run(false, {down('w'), down(enter)}) == "\nW");
    CHECK(run(true, {down('w'), down(enter)}) == "W\n");
    CHECK(run(true, {down('a'), down('w'), down(kBackSpace), down('b')}) == "ab");
    CHECK(run(true, {down('w'), down(' '), down('w')}) == "W W");
    // an edit rolled over into Enter, and the letter behind it
    CHECK(run(true, {down('a'), down('z'), down(enter), down('b')}) == "Z\nb");
    // a release or a modifier press in between is the one event a commit needs: right before too
    for (bool ordered : {false, true}) {
        CHECK(run(ordered, {down('b'), up('b'), down(' '), up(' ')}) == "b ");
        CHECK(run(ordered, {down('b'), up('b'), down(enter), up(enter)}) == "b\n");
        CHECK(run(ordered, {down('b'), down(shift), down('1'), up('b')}) == "b1");
        CHECK(run(ordered, {down(' '), down(','), down(enter), down('1')}) == " ,\n1");  // no commit at all
    }
    // text committed outside a key event, then keys at once: characters wait their turn — also
    // the second one (the client may read the signal as late as the first one's reply)
    CHECK(run(false, {down(out), down(' ')}) == " #");
    CHECK(run(false, {down(out), down(shift), down(' ')}) == " #");
    CHECK(run(true, {down(out), down(' ')}) == "# ");
    CHECK(run(true, {down(out), down(shift), down(' ')}) == "# ");
    CHECK(run(true, {down(out), up('x'), down('a'), down(enter)}) == "#a\n");
    CHECK(run(true, {down(out), down('a'), down(enter)}) == "#a\n");
    for (int outsideLag : {0, 1, 2}) {
        Client c;
        c.outsideLag = outsideLag;
        CHECK(c.type({down(out), down('a'), down(' '), down('w'), down(enter)}) == "#a W\n");
    }
    // The machine is busy (measured with 3 busy loops on 4 cores): a commit that Fcitx5 sends
    // behind the key's reply loses one more turn. The edit is complete — both markers are back —
    // when the next key arrives, and that key still lands in front of the text: "às " came out
    // " às" up to 1.0.46, and with letters as keys but the commit still behind the reply "án"
    // came out "ná". Ahead of the reply the marker's own release is all that can get in front.
    for (int lag : {0, 1, 2}) {
        Client old;
        old.ordered = false;
        old.lag = lag;
        old.feed({down('a'), up('a'), down('z'), up('z')});
        old.feed({down(' '), up(' ')});
        CHECK(old.settle() == (lag == 0 ? "Z " : " Z"));
        Client now;
        now.feed({down('a'), up('a'), down('z'), up('z')});
        now.feed({down('b'), up('b'), down(enter)});
        CHECK(now.settle() == "Zb\n");
        CHECK(now.rawLetters == 2);  // a and b went as keys
    }
    // what travels how
    {
        Client c;  // plain letters: keys, no commit, nothing injected
        CHECK(c.type({down('a'), down('b'), down(' '), down('c'), down(enter)}) == "ab c\n");
        CHECK(c.rawLetters == 3 && c.markers == 0 && c.texts == 0);
    }
    {
        Client c;  // a changed letter: text at a marker; the keys behind it are held, then handed on
        CHECK(c.type({down('w'), down('a'), down(' ')}) == "Wa ");
        CHECK(c.rawLetters == 0 && c.markers == 1 && c.texts == 0);
    }
    {
        Client c;  // behind a commit from outside: a letter and a character go to a marker
        CHECK(c.type({down(out), down('a')}) == "#a");
        CHECK(c.rawLetters == 0 && c.markers == 1);
        Client d;
        CHECK(d.type({down(out), down(','), down('1'), up(','), down(',')}) == "#,1,");
        CHECK(d.texts == 1 && d.markers == 0);  // the comma; what follows waits for its marker
        Client e;  // and a key that types nothing right behind that character is in order too,
        e.outsideLag = 1;  // once the client has read the commit (not covered before that)
        CHECK(e.type({down(out), down(' '), down(kBackSpace), down('a')}) == "#a");
    }
    {
        Client c;  // the old way never passes a letter as a key
        c.ordered = false;
        CHECK(c.type({down('a'), up('a'), down('b'), up('b')}) == "ab" && c.rawLetters == 0 && c.markers == 0);
    }
}

// Random typing against that client: letters, changed letters, edits, keys left to the app,
// releases, modifier presses and commits from outside (at a moment when nothing of ours is on
// its way), arriving in any rhythm. The text must be the keys applied in the order typed. What
// is not covered by construction is left out: Enter / ⌫ as one of the two key events right
// behind a commit from outside a key event, or between a marker's press and its release. With the old
// way the same model shows the bug (so the test can fail).
static void testKeysAndCommitsRandom() {
    std::mt19937 rng(1975);
    int wrongBefore = 0;
    for (int round = 0; round < 20000; ++round) {
        std::vector<Key> user;
        std::string expect;
        std::vector<uint32_t> downKeys;
        long outsideAt = -10;  // index in `user` of the first event behind a commit from outside
        const int n = 1 + int(rng() % 12);
        for (int i = 0; i < n; ++i) {
            const unsigned r = rng() % 24;
            uint32_t sym = r < 9    ? 'a' + uint32_t(rng() % 5)
                           : r < 11 ? 'z'
                           : r < 13 ? 'w'
                           : r < 16 ? ' '
                           : r < 17 ? ','
                           : r < 18 ? '1'
                           : r < 19 ? 0xff0d
                           : r < 21 ? kBackSpace
                           : r < 22 ? 0xffe1
                                    : kOutside;
            if (sym == kOutside) {
                user.push_back(down(sym));
                expect.push_back('#');
                outsideAt = long(user.size());
                continue;
            }
            if (rng() % 2)  // release what is down first; else the keys roll over
                while (!downKeys.empty()) {
                    user.push_back(up(downKeys.back()));
                    downKeys.pop_back();
                }
            if (long(user.size()) - outsideAt < 2 && (sym == 0xff0d || sym == kBackSpace)) sym = ' ';
            user.push_back(down(sym));
            downKeys.push_back(sym);
            if (sym == 'z') {
                if (!expect.empty()) expect.pop_back();
                expect.push_back('Z');
            } else if (sym == 'w') {
                expect.push_back('W');
            } else {
                Client::applyKey(expect, down(sym));
            }
        }
        for (bool ordered : {true, false}) {
            Client c;
            c.ordered = ordered;
            std::deque<Key> future(user.begin(), user.end());
            std::mt19937 arrive{uint32_t(round)};
            c.outsideLag = int(arrive() % 3);
            c.lag = int(arrive() % 2);
            for (int t = 0; t < 10000 && (!future.empty() || !c.wire.empty() || !c.queued.empty()); ++t) {
                while (!future.empty() && (arrive() % 3 || (c.wire.empty() && c.queued.empty()))) {
                    // text from outside comes at a quiet moment: not while keys of ours travel
                    // (where it lands among keys still held is not defined)
                    const Key f = future.front();
                    if (f.sym == kOutside && !c.wire.empty()) break;
                    // now and then the X server takes a user key between a marker's press and its
                    // release (two fake events of one request buffer); ⌫ and Enter there are the
                    // part that is not covered
                    const size_t w = c.wire.size();
                    if (ordered && w >= 2 && c.wire[w - 1].code == kSentinel && c.wire[w - 1].release &&
                        c.wire[w - 2].code == kSentinel && !c.wire[w - 2].release && f.sym != kOutside &&
                        f.sym != 0xff0d && f.sym != kBackSpace && arrive() % 6 == 0)
                        c.wire.insert(c.wire.end() - 1, f);
                    else
                        c.wire.push_back(f);
                    future.pop_front();
                }
                c.turn();
            }
            if (ordered) {
                CHECK(c.screen == expect);
                CHECK(!c.q.busy() && c.q.heldCount() == 0);
                if (c.screen != expect) {
                    std::fprintf(stderr, "round %d: want [%s] got [%s]\n", round, expect.c_str(), c.screen.c_str());
                    for (const Key &k : user) std::fprintf(stderr, " %s%x", k.release ? "-" : "+", k.sym);
                    std::fprintf(stderr, "\n");
                    return;
                }
            } else if (c.screen != expect) {
                ++wrongBefore;
            }
        }
    }
    CHECK(wrongBefore > 1000);
}

// MARK: - editWire: what is injected for an edit ([experimental] x11_edit, #197)
constexpr int kBs = 22, kSentinel2 = 247;
static std::string wireText(const std::vector<Fake> &w) {
    std::string s;
    for (const Fake &f : w) {
        s += f.code == kBs ? "B" : f.code == kSentinel ? "S" : f.code == kSentinel2 ? "T" : "?";
        s += f.press ? "+" : "-";
        s += ' ';
    }
    return s;
}

static void testEditWire() {
    // the default: exactly what the frontend has always sent
    CHECK(wireText(editWire(Wire::Bracket, 1, kBs, kSentinel, kSentinel2)) == "S+ S- B+ B- S+ S- ");
    CHECK(wireText(editWire(Wire::Bracket, 3, kBs, kSentinel, 0)) == "S+ S- B+ B- B+ B- B+ B- S+ S- ");
    // short: T↓ right behind the last ⌫↓, then only releases
    CHECK(wireText(editWire(Wire::Short, 1, kBs, kSentinel, kSentinel2)) == "S+ B+ T+ B- S- T- ");
    CHECK(wireText(editWire(Wire::Short, 2, kBs, kSentinel, kSentinel2)) == "S+ B+ B- B+ T+ B- S- T- ");
    CHECK(wireText(editWire(Wire::Short, 3, kBs, kSentinel, kSentinel2)) == "S+ B+ B- B+ B- B+ T+ B- S- T- ");
    // no second unused keycode (or the same one): the default form
    CHECK(editWire(Wire::Short, 2, kBs, kSentinel, 0) == editWire(Wire::Bracket, 2, kBs, kSentinel, 0));
    CHECK(editWire(Wire::Short, 1, kBs, kSentinel, kSentinel) == editWire(Wire::Bracket, 1, kBs, kSentinel, 0));
    for (Wire wire : {Wire::Bracket, Wire::Short}) {
        for (int n = 1; n <= 6; ++n) {
            const std::vector<Fake> w = editWire(wire, n, kBs, kSentinel, kSentinel2);
            // every key that goes down comes up again, and is never pressed while down (a press
            // of a key that is down is a repeat to the X server)
            std::map<int, int> down;
            int bsPresses = 0, markerPresses = 0, lastBsPress = -1, closing = -1;
            bool ok = true;
            for (size_t i = 0; i < w.size(); ++i) {
                int &d = down[w[i].code];
                ok = ok && (w[i].press ? d == 0 : d == 1);
                d = w[i].press ? 1 : 0;
                if (!w[i].press) continue;
                if (w[i].code == kBs) {
                    ++bsPresses;
                    lastBsPress = int(i);
                } else if (++markerPresses == 2) {
                    closing = int(i);
                }
            }
            for (auto &kv : down) ok = ok && kv.second == 0;
            CHECK(ok);
            CHECK(bsPresses == n && markerPresses == 2);
            CHECK(w.front().press && w.front().code == kSentinel);  // opens with a marker press
            CHECK(closing > lastBsPress);                           // closes behind every ⌫ press
            if (wire == Wire::Short) {
                CHECK(closing == lastBsPress + 1);  // … right behind it
                for (size_t i = size_t(closing) + 1; i < w.size(); ++i) CHECK(!w[i].press);  // then releases only
            }
        }
    }
    CHECK(markerCode(kSentinel2, kSentinel, kSentinel2) == kSentinel);
    CHECK(markerCode(kSentinel, kSentinel, kSentinel2) == kSentinel);
    CHECK(markerCode(kBs, kSentinel, kSentinel2) == kBs);
    CHECK(markerCode(kSentinel2, kSentinel, 0) == kSentinel2);  // not in use: an ordinary keycode
    CHECK(markerCode(0, kSentinel, 0) == 0);
}

// A wire event as the frontend hands it to the Queue.
static Key wireKey(const Fake &f) {
    Key k;
    k.code = markerCode(f.code, kSentinel, kSentinel2);
    k.sym = f.code == kBs ? kBackSpace : 0;
    k.release = !f.press;
    return k;
}

// The short form through the Queue, event by event: the text goes out exactly once, on a marker
// PRESS (never on a release), after every ⌫ press, at the third event.
static void testShortWireRoundTrip() {
    for (int n = 1; n <= 4; ++n) {
        Queue q;
        q.begin(n, "ấn");
        int commits = 0, bsPassed = 0, at = -1, bsAtCommit = -1, i = 0;
        for (const Fake &f : editWire(Wire::Short, n, kBs, kSentinel, kSentinel2)) {
            ++i;
            const Key k = wireKey(f);
            const bool wasBusy = q.busy();
            const V v = q.onKey(k, kSentinel);
            if (f.code == kBs && f.press) {
                CHECK(v == V::Pass);
                ++bsPassed;
                CHECK(q.backspacesDone() == (bsPassed == n));
            } else if (f.code == kBs) {
                // a ⌫ release: to the app, whether the edit is still on its way or done
                CHECK(v == (wasBusy ? V::Pass : V::NotMine));
            } else if (v == V::Commit) {
                ++commits;
                at = i;
                bsAtCommit = bsPassed;
                CHECK(f.press);
                CHECK(q.takeText() == "ấn");
                CHECK(!q.busy());
            } else {
                CHECK(v == V::Swallow);  // no marker event ever reaches the app
            }
        }
        CHECK(commits == 1 && bsAtCommit == n);
        CHECK(at == 2 * n + 1);  // n = 1: the 3rd event (bracket form: the 5th)
        CHECK(!q.busy() && q.takeText().empty());
        Key h;
        CHECK(!q.nextHeld(h));
    }
    // the bracket form for comparison: committed at event 2n + 3
    Queue q;
    q.begin(1, "á");
    int i = 0, at = -1;
    for (const Fake &f : editWire(Wire::Bracket, 1, kBs, kSentinel, kSentinel2)) {
        ++i;
        if (q.onKey(wireKey(f), kSentinel) == V::Commit) at = i;
    }
    CHECK(at == 5);
}

// User keys around a short edit: held in order before it, normal after it; what trails the
// commit (⌫↑ S↑ T↑) neither opens the next edit nor is taken for one of its keys.
static void testShortWireUserKeys() {
    const std::vector<Fake> w = editWire(Wire::Short, 1, kBs, kSentinel, kSentinel2);  // S+ B+ T+ B- S- T-
    Queue q;
    q.begin(1, "á");
    CHECK(q.onKey(bs(), kSentinel) == V::Hold);  // the user's ⌫, typed before our batch
    CHECK(q.onKey(press(' ', 65), kSentinel) == V::Hold);
    CHECK(q.onKey(wireKey(w[0]), kSentinel) == V::Swallow);
    CHECK(q.onKey(wireKey(w[1]), kSentinel) == V::Pass);
    Key k;
    CHECK(!q.nextHeld(k));
    CHECK(q.onKey(wireKey(w[2]), kSentinel) == V::Commit);
    CHECK(q.takeText() == "á");
    CHECK(q.nextHeld(k) && k.sym == kBackSpace);
    CHECK(q.nextHeld(k) && k.sym == ' ');
    // a held key started the next edit at once: the first edit's releases are still in front
    q.begin(1, "ợ");
    CHECK(q.onKey(wireKey(w[3]), kSentinel) == V::Pass);     // ⌫↑ of the first edit
    CHECK(q.onKey(wireKey(w[4]), kSentinel) == V::Swallow);  // S↑
    CHECK(q.onKey(wireKey(w[5]), kSentinel) == V::Swallow);  // T↑
    CHECK(q.busy() && !q.backspacesDone());
    CHECK(q.onKey(bs(), kSentinel) == V::Hold);  // so this ⌫ is still the user's, not one of ours
    for (size_t i = 0; i < 2; ++i) q.onKey(wireKey(w[i]), kSentinel);
    CHECK(q.backspacesDone());
    CHECK(q.onKey(release('x', 53), kSentinel) == V::Pass);  // a release here commits nothing
    CHECK(q.busy() && q.takeText() == "ợ");                   // (takeText only to look; put it back)
    q.begin(1, "ợ");
    for (size_t i = 0; i < 2; ++i) q.onKey(wireKey(w[i]), kSentinel);
    CHECK(q.onKey(wireKey(w[2]), kSentinel) == V::Commit);
    CHECK(q.takeText() == "ợ");
    // nothing on its way: the trailing releases and the user's next key
    CHECK(q.onKey(wireKey(w[3]), kSentinel) == V::NotMine);  // ⌫↑ goes to the app as any release
    CHECK(q.onKey(wireKey(w[4]), kSentinel) == V::Swallow);
    CHECK(q.onKey(wireKey(w[5]), kSentinel) == V::Swallow);
    CHECK(q.onKey(press('n', 57), kSentinel) == V::NotMine);
}

// What never comes back, and focus changes. No timers: as with the bracket form an edit ends
// with its closing marker, a focus change or a reset.
static void testShortWireLostAndAbandoned() {
    const std::vector<Fake> w = editWire(Wire::Short, 2, kBs, kSentinel, kSentinel2);  // S+ B+ B- B+ T+ B- S- T-
    Key k;
    // the client never returns anything: user keys are held, no text goes out; the reset drops
    // them, commits nothing (no ⌫ was applied) and leaves all our presses as orphans
    {
        Queue q;
        Orphans o;
        q.begin(2, "ấ");
        CHECK(q.onKey(press('a', 38), kSentinel) == V::Hold);
        CHECK(q.onKey(press('b', 56), kSentinel) == V::Hold);
        CHECK(q.busy() && !q.nextHeld(k));
        CHECK(q.abandon(o).empty());
        CHECK(!q.busy() && q.heldCount() == 0);
        // they show up later in another field: swallowed, press and release, both markers
        for (const Fake &f : w) CHECK(o.take(wireKey(f), kSentinel));
        CHECK(o.empty());
        CHECK(!o.take(bs(), kSentinel));  // a real ⌫ afterwards is the user's
    }
    // the ⌫ presses are lost on the way but the closing marker comes: the edit ends there, as in
    // the bracket form (wrong text in that field, but the keyboard is never held for ever)
    {
        Queue q;
        q.begin(2, "ấ");
        CHECK(q.onKey(wireKey(w[0]), kSentinel) == V::Swallow);
        CHECK(q.onKey(press('m', 58), kSentinel) == V::Hold);
        CHECK(q.onKey(wireKey(w[4]), kSentinel) == V::Commit);
        CHECK(q.takeText() == "ấ");
        CHECK(q.nextHeld(k) && k.sym == 'm');
    }
    // focus moves between the two ⌫: no text; the ⌫ and the closing marker still out are orphans
    {
        Queue q;
        Orphans o;
        q.begin(2, "ế");
        for (size_t i = 0; i < 3; ++i) q.onKey(wireKey(w[i]), kSentinel);  // S+ B+ B-
        CHECK(q.abandon(o).empty());
        for (size_t i = 3; i < w.size(); ++i) {
            const Key e = wireKey(w[i]);
            // Two marker releases follow, one of them for the S↓ the Queue swallowed before the
            // focus moved. Both markers are one key to us: whichever comes first goes with the
            // orphan T↓, the other is swallowed by the idle Queue. Neither reaches the app.
            if (!w[i].press && w[i].code != kBs) CHECK(o.take(e, kSentinel) || q.onKey(e, kSentinel) == V::Swallow);
            else CHECK(o.take(e, kSentinel));
        }
        CHECK(o.empty());
    }
    // focus moves after the last ⌫ press, before the closing marker: the old characters are gone,
    // so the text is due — once; the closing marker is an orphan and commits nothing
    {
        Queue q;
        Orphans o;
        q.begin(2, "ở");
        for (size_t i = 0; i < 4; ++i) q.onKey(wireKey(w[i]), kSentinel);  // S+ B+ B- B+
        CHECK(q.backspacesDone());
        CHECK(q.abandon(o) == "ở");
        CHECK(q.takeText().empty());
        CHECK(o.take(wireKey(w[4]), kSentinel));  // T↓
        CHECK(q.onKey(wireKey(w[5]), kSentinel) == V::NotMine);  // ⌫↑: to the app
        CHECK(!q.busy());
    }
    // after the commit there is nothing to abandon
    {
        Queue q;
        Orphans o;
        q.begin(2, "ở");
        for (size_t i = 0; i < 5; ++i) q.onKey(wireKey(w[i]), kSentinel);
        CHECK(q.takeText() == "ở");
        CHECK(q.abandon(o).empty() && o.empty());
    }
}

// #197, second finding: a modifier held while an edit travels was typed again through the X
// server like any key the Session does not take — a fake release (it is down) and a tap. That
// ends Shift / Ctrl under the user's finger: the key pressed next arrives without it.
static void testModifiersNotReplayed() {
    for (uint32_t sym : {0xffe1u, 0xffe2u, 0xffe3u, 0xffe4u, 0xffe9u, 0xffeau, 0xffebu, 0xffe5u, 0xff7fu, 0xfe03u})
        CHECK(!replayable(press(sym, 50)));  // Shift, Control, Alt, Super, Caps_Lock, Num_Lock, ISO_Level3_Shift
    CHECK(replayable(press(0xff0d, 36)));     // Enter
    CHECK(replayable(press(kBackSpace, 22)));
    CHECK(replayable(press(0xff51, 113)));    // Left
    CHECK(replayable(press(0xff09, 23)));     // Tab
    CHECK(!replayable(release(0xff0d, 36)));  // releases are never held
    const uint32_t enter = 0xff0d, shift = 0xffe1, ctrl = 0xffe3;
    // Shift goes down while the edit of 'z' travels, then '1': both are held. Handed on after
    // the edit: the character is text; Shift is not sent through the X server again.
    {
        Client c;
        CHECK(c.type({down('z'), down(shift), down('1'), up('z'), up('1'), up(shift)}) == "Z1");
        CHECK(c.replays == 0);
    }
    // Ctrl then Enter (Ctrl+Enter): only Enter is typed again — with Ctrl still down on the server
    {
        Client c;
        CHECK(c.type({down('z'), down(ctrl), down(enter)}) == "Z\n");
        CHECK(c.replays == 1);
    }
}

// ---- #197: our keys never come back -----------------------------------------------------------
// One field as the frontend runs it (x11Intercept), with a clock: what reaches the app's text.
// Our own keys reach the field only when the test feeds them (a lost injection feeds none).
struct StallField {
    Queue q;
    Orphans o;
    long long now = 0;
    std::string screen;
    int stalls = 0;
    void edit(int n, const std::string &text) {
        q.begin(n, text);
        q.sentAt(now);
    }
    void drain() {
        Key h;
        while (q.nextHeld(h)) Client::applyKey(screen, h);
    }
    void key(const Key &k, long long at) {
        now = at;
        if (!o.empty() && o.take(k, kSentinel)) return;
        const bool over = q.busy() && q.waitedTooLong(now);
        switch (q.onKey(k, kSentinel)) {
        case V::NotMine:
        case V::Pass: Client::applyKey(screen, k); break;
        case V::Commit:
            screen += q.takeText();
            drain();
            break;
        case V::Done: drain(); break;
        case V::Hold:
            if (over) {
                ++stalls;
                screen += q.giveUp(o);
                drain();
            }
            break;
        case V::Swallow: break;
        }
    }
    void type(const std::string &letters, long long &at, long long step) {
        for (char ch : letters) {
            key(down(uint32_t(ch)), at);
            key(up(uint32_t(ch)), at + step / 2);
            at += step;
        }
    }
};

static void testStalledRule() {
    CHECK(!stalled(0, 0));
    CHECK(!stalled(kStallWaitMs - 1, kStallWaitMs - 1));  // merely late
    CHECK(stalled(kStallWaitMs, kStallQuietMs));
    CHECK(stalled(kStallWaitMs, kStallWaitMs));
    CHECK(!stalled(60000, kStallQuietMs - 1));  // a backlog still coming in: not quiet
    CHECK(kStallQuietMs > 0 && kStallQuietMs <= kStallWaitMs);
    Queue q;
    CHECK(!q.waitedTooLong(1 << 30));  // nothing out: never
}

// Nothing of ours comes back and the focus does not move. Up to 2.0.0 nothing ended that: every
// key the user typed in the field was filtered and kept until a focus change — a dead keyboard.
static void testStalledNothingBack() {
    for (int n : {1, 3}) {  // either wire: the Queue never saw a key of ours
        StallField f;
        f.screen = "a";
        f.edit(n, "á");
        long long at = 40;
        f.type("bc", at, 120);  // typed right behind the edit: waits like any held key
        CHECK(f.screen == "a" && f.q.busy() && f.q.heldCount() == 2 && f.stalls == 0);
        at = 900;
        f.type("d", at, 120);  // still inside the bound
        CHECK(f.screen == "a" && f.q.busy() && f.stalls == 0);
        at = 1500;
        f.type("e", at, 120);  // a second after the edit, after a pause: the wait is over
        CHECK(f.stalls == 1 && !f.q.busy());
        // every key the user typed arrives, in order; the edit is dropped as a whole (no ⌫ was
        // applied, so its text is not due)
        CHECK(f.screen == "abcde");
        Key k;
        CHECK(!f.q.nextHeld(k) && f.q.heldCount() == 0);
        f.type("bd", at, 120);  // and the field goes on
        CHECK(f.screen == "abcdebd" && f.stalls == 1);
    }
}

// The BackSpaces were applied, the closing marker is lost (the server dropped the second press
// of the same key: bounce keys): the old characters are gone, so the new text is due — first.
static void testStalledClosingMarkerLost() {
    StallField f;
    f.screen = "a";
    f.edit(1, "á");
    f.key(sentinel(), 1);
    f.key(release(0, kSentinel), 1);
    f.key(bs(), 2);
    f.key(release(kBackSpace, 22), 2);
    CHECK(f.screen.empty() && f.q.backspacesDone());
    long long at = 60;
    f.type("b", at, 100);
    CHECK(f.screen.empty() && f.q.busy());
    at = 1300;
    f.type("c", at, 100);
    CHECK(f.stalls == 1 && f.screen == "ábc" && !f.q.busy());
    // the closing marker turns up after all: swallowed, nothing is committed twice
    f.key(sentinel(), at);
    f.key(release(0, kSentinel), at);
    CHECK(f.screen == "ábc" && f.o.empty());
}

// Text alone at a marker pair (a changed letter, no ⌫): never lost.
static void testStalledTextOnly() {
    StallField f;
    f.edit(0, "ư");
    long long at = 2000;
    f.type("a", at, 100);
    CHECK(f.stalls == 1 && f.screen == "ưa");
}

// A replayed key (Enter between two markers) that does not come back: the keys behind it are
// handed on; Enter itself is gone.
static void testStalledReplay() {
    StallField f;
    f.q.replayInjected(36);
    f.q.sentAt(0);
    long long at = 50;
    f.type("x", at, 100);
    CHECK(f.screen.empty());
    at = 1200;
    f.type("y", at, 100);
    CHECK(f.stalls == 1 && f.screen == "xy" && !f.q.busy());
}

// Not stalled: the edit is merely late.
static void testNotStalledWhenLate() {
    // (1) a long backlog typed ahead of our keys: events keep coming, well past the bound —
    // the wait goes on, and everything is handed on in order when our keys arrive
    {
        StallField f;
        f.screen = "a";
        f.edit(1, "á");
        long long at = 1;
        std::string typed;
        for (int i = 0; i < 400; ++i) typed.push_back(char('b' + i % 3));
        f.type(typed, at, 8);  // 3.2 s of key events, 4 ms apart
        CHECK(at > 3 * kStallWaitMs && f.stalls == 0 && f.q.busy() && f.screen == "a");
        f.key(sentinel(), at);
        f.key(release(0, kSentinel), at);
        f.key(bs(), at);
        f.key(release(kBackSpace, 22), at);
        f.key(sentinel(), at);
        CHECK(f.stalls == 0 && f.screen == "á" + typed);
    }
    // (2) the client hangs for a while, no user key ahead of ours: our keys come first, however
    // late — no user key is held, so nothing is checked
    {
        StallField f;
        f.screen = "a";
        f.edit(1, "á");
        const long long at = 5000;
        f.key(sentinel(), at);
        f.key(release(0, kSentinel), at);
        f.key(bs(), at);
        f.key(release(kBackSpace, 22), at);
        f.key(sentinel(), at);
        f.key(down('b'), at + 1);
        CHECK(f.stalls == 0 && f.screen == "áb");
    }
    // (3) a short hang with a user key ahead of ours: inside the bound
    {
        StallField f;
        f.screen = "a";
        f.edit(1, "á");
        f.key(down('b'), kStallWaitMs - 1);
        CHECK(f.stalls == 0 && f.q.busy());
    }
    // (4) an edit begun outside a key event (nobody put a time on it): the wait starts at the
    // first event that meets it, whatever the clock says
    {
        StallField f;
        f.q.begin(1, "á");
        f.key(down('b'), 1000000);
        CHECK(f.stalls == 0 && f.q.busy());
        f.key(down('c'), 1000000 + kStallWaitMs);
        CHECK(f.stalls == 1 && f.screen == "bc");
    }
    // (5) each edit has its own clock
    {
        StallField f;
        f.edit(1, "á");
        f.key(sentinel(), 5);
        f.key(bs(), 5);
        f.key(sentinel(), 6);
        f.now = 100000;
        f.edit(1, "ó");
        f.key(down('b'), 100050);
        CHECK(f.stalls == 0 && f.q.busy());
    }
}

// The limit of the rule: the client hangs for more than the bound with a user key ahead of our
// keys. The edit is given up; when our keys arrive after all they are swallowed as orphans —
// no ⌫ of ours deletes anything, no marker commits anything, no key of the user is lost.
static void testStalledThenLateKeys() {
    for (Wire wire : {Wire::Bracket, Wire::Short}) {
        StallField f;
        f.screen = "a";
        f.edit(1, "á");
        f.key(down('b'), 1500);
        CHECK(f.stalls == 1 && f.screen == "ab");
        for (const Fake &e : editWire(wire, 1, kBs, kSentinel, kSentinel2)) f.key(wireKey(e), 1501);
        CHECK(f.screen == "ab" && f.o.empty() && !f.q.busy());
        f.key(down('c'), 1600);
        f.key(bs(), 1700);  // the user's own ⌫ afterwards works
        CHECK(f.screen == "ab");
    }
}

// giveUp() keeps the held keys in their order, a passAfter() key first and still raw.
static void testGiveUpKeepsHeldKeys() {
    Queue q;
    Orphans o;
    q.begin(2, "eej");
    q.passAfter(press(' ', 65));
    CHECK(q.onKey(press('n', 57), kSentinel) == V::Hold);
    CHECK(q.onKey(sentinel(), kSentinel) == V::Swallow);
    CHECK(q.onKey(bs(), kSentinel) == V::Pass);
    CHECK(q.onKey(press(0xff0d, 36), kSentinel) == V::Hold);
    CHECK(std::string(q.kind()) == "edit" && q.opened() && q.backspacesLeft() == 1);
    CHECK(q.giveUp(o).empty());  // one ⌫ still out: no text
    CHECK(!q.busy() && q.heldCount() == 3 && std::string(q.kind()) == "none");
    Key k;
    CHECK(q.nextHeld(k) && k.sym == ' ' && k.raw);
    CHECK(q.nextHeld(k) && k.sym == 'n' && !k.raw);
    CHECK(q.nextHeld(k) && k.code == 36);
    CHECK(!q.nextHeld(k));
    // what is still out: one ⌫ and the closing marker
    CHECK(o.take(bs(), kSentinel));
    CHECK(o.take(sentinel(), kSentinel));
    // abandon() is giveUp() without the held keys (a focus change: they were for the old field)
    Queue q2;
    Orphans o2;
    q2.begin(0, "ư");
    CHECK(std::string(q2.kind()) == "text");
    CHECK(q2.onKey(press('a', 38), kSentinel) == V::Hold);
    CHECK(q2.abandon(o2) == "ư" && q2.heldCount() == 0);
    Queue q3;
    q3.replayInjected(36);
    CHECK(std::string(q3.kind()) == "replay" && !q3.opened());
}

// Random X orders with either wire, key releases on the wire and overlapping user keys (the
// next key down before the previous one is up). User keys reach the X server before our batch,
// after it, or — at most one — between two of its fake events. The model app applies what
// passes, in order; the Session hands held keys on in order (letters are committed, ⌫ typed
// again through the server in bracket form). Checked every round: the text is committed exactly
// once, on a key press; every ⌫ of the edit has been applied by then; the screen ends as "the
// edit, then the user's keys".
static void testWireRandomOrders() {
    std::mt19937 rng(1970);
    long commitsTotal = 0, rounds = 0;
    for (Wire wire : {Wire::Short, Wire::Bracket}) {
        for (int round = 0; round < 20000; ++round, ++rounds) {
            Queue q;
            std::string screen = "abcdefgh";
            const int n = 1 + int(rng() % 3);
            const std::string text = std::string(size_t(n), 'X');
            q.begin(n, text);
            std::vector<Key> user;
            for (int i = int(rng() % 5); i > 0; --i)
                user.push_back(rng() % 3 ? press('p' + uint32_t(rng() % 5), 30 + int(rng() % 5)) : bs());
            const size_t cut = rng() % (user.size() + 1);
            // One user key inside our batch. A user ⌫ there is taken for one of ours and ours for
            // the user's — the same keys in the same order, so nothing to tell apart — unless
            // another user key follows inside; one key at most, as the comment at the top says.
            const bool one = cut < user.size() && rng() % 4 == 0;
            std::deque<Key> wireQ, lateUps;
            auto typeUser = [&](const Key &k) {
                wireQ.push_back(k);
                Key up = k;
                up.release = true;
                if (rng() % 2) wireQ.push_back(up);
                else lateUps.push_back(up);  // still down when the next key goes down
                while (!lateUps.empty() && rng() % 2) {
                    wireQ.push_back(lateUps.front());
                    lateUps.pop_front();
                }
            };
            for (size_t i = 0; i < cut; ++i) typeUser(user[i]);
            const std::vector<Fake> batch = editWire(wire, n, kBs, kSentinel, kSentinel2);
            // inside: anywhere up to the closing marker press (behind it the edit is over)
            size_t closing = 0;
            for (size_t i = 0, m = 0; i < batch.size(); ++i)
                if (batch[i].press && batch[i].code != kBs && ++m == 2) closing = i;
            const size_t slot = one ? 1 + rng() % closing : 0;
            for (size_t i = 0; i < batch.size(); ++i) {
                if (one && i == slot) typeUser(user[cut]);
                else if (i > 0 && !lateUps.empty() && rng() % 3 == 0) {  // a late release lands anywhere
                    wireQ.push_back(lateUps.front());
                    lateUps.pop_front();
                }
                wireQ.push_back(wireKey(batch[i]));
            }
            for (size_t i = cut + (one ? 1 : 0); i < user.size(); ++i) typeUser(user[i]);
            while (!lateUps.empty()) {
                wireQ.push_back(lateUps.front());
                lateUps.pop_front();
            }
            int commits = 0, bsApplied = 0, bsAtCommit = -1;
            bool commitOnPress = true;
            auto apply = [&](const Key &k) {
                if (k.release) return;
                if (k.sym == kBackSpace) {
                    ++bsApplied;
                    if (!screen.empty()) screen.pop_back();
                } else {
                    screen.push_back(char(k.sym));
                }
            };
            auto drain = [&]() {
                Key h;
                while (q.nextHeld(h)) {
                    if (h.sym == kBackSpace) {
                        q.replayInjected(h.code);  // not the Session's: typed again, behind all
                        for (const Fake &f : {Fake{kSentinel, true}, Fake{kSentinel, false}, Fake{kBs, true},
                                              Fake{kBs, false}, Fake{kSentinel, true}, Fake{kSentinel, false}})
                            wireQ.push_back(wireKey(f));
                    } else {
                        apply(h);  // committed by the Session
                    }
                }
            };
            int guard = 0;
            while (!wireQ.empty() && ++guard < 1000) {
                const Key k = wireQ.front();
                wireQ.pop_front();
                switch (q.onKey(k, kSentinel)) {
                case V::Pass:
                case V::NotMine: apply(k); break;
                case V::Commit:
                    ++commits;
                    bsAtCommit = bsApplied;
                    commitOnPress = commitOnPress && !k.release;
                    screen += q.takeText();
                    drain();
                    break;
                case V::Done: drain(); break;
                default: break;
                }
            }
            std::string expect = "abcdefgh";
            expect.resize(expect.size() - size_t(n));
            expect += text;
            for (const Key &k : user) {
                if (k.sym == kBackSpace) {
                    if (!expect.empty()) expect.pop_back();
                } else {
                    expect.push_back(char(k.sym));
                }
            }
            commitsTotal += commits;
            const bool good = commits == 1 && commitOnPress && bsAtCommit == n && screen == expect && !q.busy() &&
                              q.heldCount() == 0 && q.takeText().empty();
            CHECK(good);
            if (!good) {
                std::fprintf(stderr, "wire %d round %d: n=%d commits=%d onPress=%d bsAtCommit=%d screen=%s expect=%s\n",
                             int(wire), round, n, commits, int(commitOnPress), bsAtCommit, screen.c_str(), expect.c_str());
                break;
            }
        }
    }
    CHECK(commitsTotal == rounds);
}

// Atom ids are asked from the X server once (each XInternAtom is a round trip, and the focus
// owner is looked up at every focus change); a name the server does not know yet is asked again.
static void testAtomCache() {
    std::map<std::string, unsigned long> server = {{"_NET_WM_PID", 301}, {"WM_STATE", 302}};
    int trips = 0;
    const AtomCache::Lookup lookup = [&](const char *name) {
        ++trips;
        auto it = server.find(name);
        return it == server.end() ? 0ul : it->second;
    };
    AtomCache cache;
    CHECK(cache.get("_NET_WM_PID", lookup) == 301);
    CHECK(cache.get("WM_STATE", lookup) == 302);
    CHECK(cache.get("_NET_ACTIVE_WINDOW", lookup) == 0);  // no window manager yet
    CHECK(trips == 3);
    // Every later focus change: the known ones cost nothing, the unknown one is asked again…
    for (int i = 0; i < 5; ++i) {
        CHECK(cache.get("_NET_WM_PID", lookup) == 301);
        CHECK(cache.get("WM_STATE", lookup) == 302);
        CHECK(cache.get("_NET_ACTIVE_WINDOW", lookup) == 0);
    }
    CHECK(trips == 3 + 5);
    // …so a window manager that starts later is seen at the next focus change, then cached.
    server["_NET_ACTIVE_WINDOW"] = 417;
    CHECK(cache.get("_NET_ACTIVE_WINDOW", lookup) == 417);
    CHECK(cache.get("_NET_ACTIVE_WINDOW", lookup) == 417);
    CHECK(trips == 3 + 5 + 1);
    // Names are compared by content, not by pointer.
    const std::string copy = "WM_STATE";
    CHECK(cache.get(copy.c_str(), lookup) == 302);
    CHECK(trips == 3 + 5 + 1);
    // Another connection (another display) has its own cache: nothing leaks across.
    AtomCache other;
    CHECK(other.get("WM_STATE", [](const char *) { return 77ul; }) == 77);
    CHECK(cache.get("WM_STATE", lookup) == 302);
    CHECK(other.get("WM_STATE", {}) == 77);   // cached: the lookup is not needed
    CHECK(other.get("NOPE", {}) == 0);        // no lookup: unknown
}

int main() {
    testAtomCache();
    testSyncModeFromEnviron();
    testSyncModeClobberedEnviron();
    testFocusOwnerGnomeFrame();
    testFocusOwnerFallbacks();
    testEditRoundTrip();
    testUserKeysHeldInOrder();
    testReplayedKeys();
    testPassAfter();
    testAbandon();
    testRandomOrders();
    testOwnKey();
    testTextBehindCommit();
    testCommitInFlight();
    testTextAtMarker();
    testKeyOvertakesCommit();
    testKeysAndCommitsRandom();
    testEditWire();
    testShortWireRoundTrip();
    testShortWireUserKeys();
    testShortWireLostAndAbandoned();
    testModifiersNotReplayed();
    testStalledRule();
    testStalledNothingBack();
    testStalledClosingMarkerLost();
    testStalledTextOnly();
    testStalledReplay();
    testNotStalledWhenLate();
    testStalledThenLateKeys();
    testGiveUpKeepsHeldKeys();
    testWireRandomOrders();
    std::printf("x11_key_edit: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
