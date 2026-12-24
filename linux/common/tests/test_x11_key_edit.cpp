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
    testEditWire();
    testShortWireRoundTrip();
    testShortWireUserKeys();
    testShortWireLostAndAbandoned();
    testWireRandomOrders();
    std::printf("x11_key_edit: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
