// test_x11_key_edit — x11_key_edit.h: the ordering queue for no_underline = "forward-keys" on
// X11 (Chromium through fcitx5-gtk in sync mode) and the sync-mode check. Pure: no X, no
// frontend. A model app applies keys in the order they reach it, like the measured client.
// Builds on macOS too:
//   c++ -std=c++17 -Ilinux/common/include linux/common/tests/test_x11_key_edit.cpp
//       linux/common/src/x11_key_edit.cpp -o /tmp/t && /tmp/t

#include "viettelex/x11_key_edit.h"

#include <cstdio>
#include <deque>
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

int main() {
    testSyncModeFromEnviron();
    testEditRoundTrip();
    testUserKeysHeldInOrder();
    testReplayedKeys();
    testPassAfter();
    testAbandon();
    testRandomOrders();
    std::printf("x11_key_edit: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
