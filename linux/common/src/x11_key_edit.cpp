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
}  // namespace

ClientSyncMode syncModeFromEnviron(const std::string &environ) {
    bool any = false;
    size_t i = 0;
    while (i < environ.size()) {
        size_t end = environ.find('\0', i);
        if (end == std::string::npos) end = environ.size();
        const std::string entry = environ.substr(i, end - i);
        i = end + 1;
        size_t eq = entry.find('=');
        if (eq == std::string::npos || eq == 0) continue;
        any = true;
        const std::string name = entry.substr(0, eq);
        if ((name == "FCITX_ENABLE_SYNC_MODE" || name == "IBUS_ENABLE_SYNC_MODE") && truthy(entry.substr(eq + 1)))
            return ClientSyncMode::Yes;
    }
    return any ? ClientSyncMode::No : ClientSyncMode::Unknown;
}

void Queue::begin(int backspaces, std::string text) {
    active_ = true;
    inside_ = false;
    edit_ = true;
    bsLeft_ = backspaces > 0 ? backspaces : 0;
    replayCode_ = 0;
    text_ = std::move(text);
}

void Queue::replayInjected(int code) {
    active_ = true;
    inside_ = false;
    edit_ = false;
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
    std::string commit;
    if (active_) {
        if (edit_ && inside_ && bsLeft_ == 0) commit = takeText();
        orphans.add(edit_ ? bsLeft_ : 0, inside_ ? 1 : 2, edit_ ? 0 : replayCode_);
    }
    active_ = inside_ = edit_ = false;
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
