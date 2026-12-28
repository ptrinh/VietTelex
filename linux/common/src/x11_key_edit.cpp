// x11_key_edit.cpp — see x11_key_edit.h.
#include "viettelex/x11_key_edit.h"

#include <algorithm>

namespace viettelex::x11edit {

namespace {
bool truthy(std::string v) {
    for (auto &c : v)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return !(v.empty() || v == "0" || v == "false");
}

bool envName(const std::string &n) {
    if (n.empty() || (n[0] >= '0' && n[0] <= '9')) return false;
    for (char c : n)
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
    return true;
}
}  // namespace

ClientSyncMode syncModeFromEnviron(const std::string &environ) {
    if (environ.empty()) return ClientSyncMode::Unknown;
    bool yes = false;
    size_t i = 0;
    while (i < environ.size()) {
        size_t end = environ.find('\0', i);
        if (end == std::string::npos) end = environ.size();
        const std::string entry = environ.substr(i, end - i);
        i = end + 1;
        // A real block is NAME=VALUE\0 … with nothing else: anything else is a process title
        // written over it, and what looks like a variable there is not one.
        size_t eq = entry.find('=');
        if (eq == std::string::npos || !envName(entry.substr(0, eq))) return ClientSyncMode::Unknown;
        const std::string name = entry.substr(0, eq);
        if ((name == "FCITX_ENABLE_SYNC_MODE" || name == "IBUS_ENABLE_SYNC_MODE") && truthy(entry.substr(eq + 1)))
            yes = true;
    }
    return yes ? ClientSyncMode::Yes : ClientSyncMode::No;
}

unsigned long AtomCache::get(const char *name, const Lookup &lookup) {
    for (const auto &kv : known_)
        if (kv.first == name) return kv.second;
    const unsigned long atom = lookup ? lookup(name) : 0;
    if (atom) known_.emplace_back(name, atom);
    return atom;
}

FocusOwner focusOwner(unsigned long focus, unsigned long activeWindow, const WindowTree &t) {
    constexpr int kMaxDepth = 16;
    long firstPid = 0;
    unsigned long top = 0;
    unsigned long w = focus;
    for (int depth = 0; depth < kMaxDepth && w > 1; ++depth) {
        const long p = t.pid(w);
        if (p > 0 && firstPid == 0) firstPid = p;
        // The client window: its process (or a child window's, as before). A client without
        // _NET_WM_PID stays unknown — never the process of the frame above it.
        if (t.isClient(w)) return firstPid > 0 ? FocusOwner{firstPid, FocusOwner::Via::Focus} : FocusOwner{};
        const unsigned long up = t.parent(w);
        if (up <= 1) {
            top = w;
            break;
        }
        w = up;
    }
    // No client window at or above the focus. Inside the top-level the WM put around a client
    // (a frame), the client is a descendant: breadth-first, bounded.
    if (top) {
        std::vector<unsigned long> level{top};
        int seen = 0;
        for (int depth = 0; depth < 4 && !level.empty(); ++depth) {
            std::vector<unsigned long> next;
            for (unsigned long w : level) {
                if (++seen > 64) break;
                if (w != top && t.isClient(w)) {
                    const long p = t.pid(w);
                    return {p > 0 ? p : 0, p > 0 ? FocusOwner::Via::Frame : FocusOwner::Via::None};
                }
                for (unsigned long c : t.children(w))
                    if (c > 1) next.push_back(c);
            }
            level.swap(next);
        }
    }
    if (activeWindow > 1 && activeWindow != top && t.isClient(activeWindow)) {
        const long p = t.pid(activeWindow);
        if (p > 0) return {p, FocusOwner::Via::Active};
    }
    // With a WM (it publishes _NET_ACTIVE_WINDOW) the first _NET_WM_PID above the focus may be the
    // frame's own process: unknown is safer. Without one (bare X server) it is the app, as before.
    if (activeWindow == 0 && firstPid > 0) return {firstPid, FocusOwner::Via::NoWm};
    return {};
}

std::vector<Fake> editWire(Wire wire, int backspaces, int backspaceCode, int sentinel, int sentinel2) {
    std::vector<Fake> w;
    const int n = backspaces > 0 ? backspaces : 0;
    auto tap = [&w](int code) {
        w.push_back({code, true});
        w.push_back({code, false});
    };
    if (wire == Wire::Short && n > 0 && sentinel2 > 0 && sentinel2 != sentinel) {
        w.push_back({sentinel, true});
        for (int i = 0; i + 1 < n; ++i) tap(backspaceCode);
        w.push_back({backspaceCode, true});
        w.push_back({sentinel2, true});  // the commit: right behind the last ⌫ press
        w.push_back({backspaceCode, false});
        w.push_back({sentinel, false});
        w.push_back({sentinel2, false});
        return w;
    }
    tap(sentinel);
    for (int i = 0; i < n; ++i) tap(backspaceCode);
    tap(sentinel);
    return w;
}

bool isModifierSym(uint32_t sym) {
    return (sym >= 0xffe1 && sym <= 0xffee) ||  // Shift_L … Hyper_R (Caps_Lock, Shift_Lock too)
           (sym >= 0xfe01 && sym <= 0xfe13) ||  // ISO_Lock, ISO_Level2..5 shift / latch / lock, group keys
           sym == 0xff7e || sym == 0xff7f;      // Mode_switch, Num_Lock
}

bool ownKey(const Key &k, uint32_t unicode, bool ctrlAltSuper, const std::string &text, bool busy,
            bool commitInFlight) {
    if (k.release || busy || commitInFlight || ctrlAltSuper || isModifierSym(k.sym)) return false;
    if (unicode < 0x20 || unicode == 0x7f || unicode > 0x10ffff || (unicode >= 0xd800 && unicode < 0xe000)) return false;
    std::string own;  // UTF-8 of the character the key types
    if (unicode < 0x80) {
        own.push_back(char(unicode));
    } else if (unicode < 0x800) {
        own.push_back(char(0xc0 | (unicode >> 6)));
        own.push_back(char(0x80 | (unicode & 0x3f)));
    } else if (unicode < 0x10000) {
        own.push_back(char(0xe0 | (unicode >> 12)));
        own.push_back(char(0x80 | ((unicode >> 6) & 0x3f)));
        own.push_back(char(0x80 | (unicode & 0x3f)));
    } else {
        own.push_back(char(0xf0 | (unicode >> 18)));
        own.push_back(char(0x80 | ((unicode >> 12) & 0x3f)));
        own.push_back(char(0x80 | ((unicode >> 6) & 0x3f)));
        own.push_back(char(0x80 | (unicode & 0x3f)));
    }
    return text == own;
}

bool textBehindCommit(const Key &k, uint32_t unicode, bool ctrlAltSuper) {
    if (k.release || isModifierSym(k.sym) || ctrlAltSuper) return false;
    return unicode >= 0x20 && unicode != 0x7f;
}

void Queue::begin(int backspaces, std::string text) {
    active_ = true;
    inside_ = false;
    edit_ = true;
    bsLeft_ = bsTotal_ = backspaces > 0 ? backspaces : 0;
    replayCode_ = 0;
    text_ = std::move(text);
    timed_ = false;
}

void Queue::replayInjected(int code) {
    active_ = true;
    inside_ = false;
    edit_ = false;
    bsLeft_ = bsTotal_ = 0;
    replayCode_ = code;
    text_.clear();
    timed_ = false;
}

void Queue::passAfter(const Key &k) {
    Key c = k;
    c.raw = true;
    held_.push_front(c);  // keys held so far were typed after it
}

Queue::Verdict Queue::onKey(const Key &k, int sentinelCode) {
    const bool sentinel = sentinelCode > 0 && k.code == sentinelCode;
    if (!active_) return sentinel ? Verdict::Swallow : Verdict::NotMine;
    if (sentinel) {
        if (k.release) return Verdict::Swallow;
        if (!inside_) {
            inside_ = true;
            return Verdict::Swallow;
        }
        active_ = false;
        return edit_ ? Verdict::Commit : Verdict::Done;
    }
    if (k.release) return Verdict::Pass;  // releases change no text; the app may track them
    if (inside_) {
        if (edit_ && k.sym == kBackSpace && bsLeft_ > 0) {
            --bsLeft_;
            return Verdict::Pass;
        }
        if (!edit_ && replayCode_ && k.code == replayCode_) {
            replayCode_ = 0;
            return Verdict::Pass;
        }
    }
    held_.push_back(k);
    return Verdict::Hold;
}

std::string Queue::takeText() {
    std::string t;
    t.swap(text_);
    return t;
}

bool Queue::nextHeld(Key &out) {
    if (active_ || held_.empty()) return false;
    out = held_.front();
    held_.pop_front();
    return true;
}

std::string Queue::abandon(Orphans &orphans) {
    std::string commit = giveUp(orphans);
    held_.clear();
    return commit;
}

std::string Queue::giveUp(Orphans &orphans) {
    std::string commit;
    if (active_) {
        // bsLeft_ only counts down between the markers: 0 = every BackSpace is through, or
        // there was none (text only: nothing was deleted, the text is still due)
        if (edit_ && bsLeft_ == 0) commit = takeText();
        orphans.add(edit_ ? bsLeft_ : 0, inside_ ? 1 : 2, edit_ ? 0 : replayCode_);
    }
    active_ = inside_ = edit_ = false;
    bsLeft_ = bsTotal_ = replayCode_ = 0;
    text_.clear();
    return commit;
}

void Orphans::add(int backspaces, int sentinels, int replayCode) {
    bs_ += std::max(0, backspaces);
    sentinels_ += std::max(0, sentinels);
    if (replayCode > 0) replays_.push_back(replayCode);
}

bool Orphans::take(const Key &k, int sentinelCode) {
    if (k.release) {
        auto it = std::find(releases_.begin(), releases_.end(), k.code);
        if (it == releases_.end()) return false;
        releases_.erase(it);
        return true;
    }
    bool mine = false;
    if (sentinelCode > 0 && k.code == sentinelCode && sentinels_ > 0) {
        --sentinels_;
        mine = true;
    } else if (k.sym == kBackSpace && bs_ > 0) {
        --bs_;
        mine = true;
    } else {
        auto it = std::find(replays_.begin(), replays_.end(), k.code);
        if (it != replays_.end()) {
            replays_.erase(it);
            mine = true;
        }
    }
    if (mine) {
        releases_.push_back(k.code);
    } else {
        // Our keys travel right behind the key that started the edit: a press that is not one of
        // them means they went somewhere we do not see. Never swallow a later user key for them.
        bs_ = sentinels_ = 0;
        replays_.clear();
    }
    return mine;
}

}  // namespace viettelex::x11edit
