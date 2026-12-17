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

bool syncModeFromEnviron(const std::string &environ) {
    size_t i = 0;
    while (i < environ.size()) {
        size_t end = environ.find('\0', i);
        if (end == std::string::npos) end = environ.size();
        const std::string entry = environ.substr(i, end - i);
        i = end + 1;
        size_t eq = entry.find('=');
        if (eq == std::string::npos) continue;
        const std::string name = entry.substr(0, eq);
        if ((name == "FCITX_ENABLE_SYNC_MODE" || name == "IBUS_ENABLE_SYNC_MODE") && truthy(entry.substr(eq + 1)))
            return true;
    }
    return false;
}

void Queue::begin(int backspaces, std::string text) {
    active_ = true;
    bsLeft_ = backspaces > 0 ? backspaces : 0;
    text_ = std::move(text);
}

Queue::Verdict Queue::onKey(const Key &k, int sentinelCode) {
    const bool sentinel = sentinelCode > 0 && k.code == sentinelCode;
    if (!busy()) return sentinel ? Verdict::Swallow : Verdict::NotMine;
    if (sentinel) {
        if (k.release || !active_) return Verdict::Swallow;
        active_ = false;
        return Verdict::Commit;
    }
    if (active_ && k.sym == kBackSpace) {
        if (k.release) return Verdict::Pass;
        if (bsLeft_ > 0) {
            --bsLeft_;
            return Verdict::Pass;
        }
    }
    if (!active_ && !replay_.empty() && k.code == replay_.front()) {
        if (!k.release) replay_.pop_front();
        return Verdict::Pass;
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
    while (!busy() && !held_.empty()) {
        Key k = held_.front();
        held_.pop_front();
        if (k.release) continue;
        out = k;
        return true;
    }
    return false;
}

std::string Queue::abandon(Orphans &orphans) {
    std::string commit;
    if (active_) {
        if (bsLeft_ == 0) commit = takeText();
        orphans.add(bsLeft_, 1, replay_);
    } else if (!replay_.empty()) {
        orphans.add(0, 0, replay_);
    }
    active_ = false;
    bsLeft_ = 0;
    text_.clear();
    held_.clear();
    replay_.clear();
    return commit;
}

void Orphans::add(int backspaces, int sentinels, const std::deque<int> &replays) {
    bs_ += std::max(0, backspaces);
    sentinels_ += std::max(0, sentinels);
    replays_.insert(replays_.end(), replays.begin(), replays.end());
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
