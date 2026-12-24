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

void Queue::begin(int backspaces, std::string text, Form form) {
    active_ = true;
    inside_ = false;
    edit_ = true;
    short_ = form == Form::Short;
    bsLeft_ = backspaces > 0 ? backspaces : 0;
    replayCode_ = 0;
    text_ = std::move(text);
}

void Queue::replayInjected(int code) {
    active_ = true;
    inside_ = false;
    edit_ = false;
    short_ = false;
    bsLeft_ = 0;
    replayCode_ = code;
    text_.clear();
}

void Queue::passAfter(const Key &k) {
    Key c = k;
    c.raw = true;
    held_.push_front(c);  // keys held so far were typed after it
}

Queue::Verdict Queue::onKey(const Key &k, int sentinelCode) {
    const bool sentinel = sentinelCode > 0 && k.code == sentinelCode;
    if (!active_) return sentinel ? Verdict::Swallow : Verdict::NotMine;
    if (edit_ && short_) return onKeyShort(k, sentinel);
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

// Form::Short: [S press, n × BackSpace, S release]. Every decision uses only the order in which
// keys reach us, which in sync mode is the order the app handled the ones we let pass.
Queue::Verdict Queue::onKeyShort(const Key &k, bool sentinel) {
    if (!inside_) {
        // Before our S press: typed before the injection reached the X server (or the release
        // of an earlier edit's sentinel).
        if (sentinel) {
            if (!k.release) inside_ = true;
            return Verdict::Swallow;
        }
        if (k.release) return Verdict::Pass;
        held_.push_back(k);
        return Verdict::Hold;
    }
    if (bsLeft_ > 0) {
        if (sentinel) {
            if (!k.release) return Verdict::Swallow;  // a repeat of the press
            // Our S release with BackSpaces missing: they never came back. End here like the
            // bracket form's second sentinel does, never wait forever.
            active_ = false;
            return Verdict::Commit;
        }
        if (k.release) return Verdict::Pass;
        if (k.sym == kBackSpace) {
            --bsLeft_;
            return Verdict::Pass;
        }
        held_.push_back(k);  // a user key that landed between two of our fake events
        return Verdict::Hold;
    }
    // Every BackSpace press has passed. This key came after the last of them, so the app has
    // handled them all: the new text goes out now, whatever this key is.
    active_ = false;
    if (sentinel) return Verdict::Commit;        // our S release (the BackSpace release was not delivered)
    if (k.release) return Verdict::CommitPass;   // normally the last BackSpace's release
    held_.push_back(k);                          // a user key press: after the text, behind held ones
    return Verdict::Commit;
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
    std::string commit;
    if (active_) {
        if (edit_ && inside_ && bsLeft_ == 0) commit = takeText();
        // Sentinel presses still out: bracket 2 or 1; short 1 (its only press) or 0.
        const int sentinels = edit_ && short_ ? (inside_ ? 0 : 1) : (inside_ ? 1 : 2);
        orphans.add(edit_ ? bsLeft_ : 0, sentinels, edit_ ? 0 : replayCode_);
    }
    active_ = inside_ = edit_ = short_ = false;
    bsLeft_ = replayCode_ = 0;
    text_.clear();
    held_.clear();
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
