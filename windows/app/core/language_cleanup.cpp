#include "language_cleanup.h"

#include <algorithm>
#include <cstdlib>

namespace vtx {

namespace {
char lower(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

bool equalNoCase(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (lower(a[i]) != lower(b[i])) return false;
    return true;
}

const UserLanguage* findTag(const std::vector<UserLanguage>& list, const std::string& tag) {
    for (const UserLanguage& l : list)
        if (equalNoCase(l.tag, tag)) return &l;
    return nullptr;
}

bool hasSpec(const UserLanguage& l, const std::string& spec) {
    for (const std::string& i : l.inputs)
        if (sameSpec(i, spec)) return true;
    return false;
}

// Inputs other than `spec`.
size_t othersThan(const UserLanguage& l, const std::string& spec) {
    size_t n = 0;
    for (const std::string& i : l.inputs)
        if (!sameSpec(i, spec)) ++n;
    return n;
}

// The Vietnamese language our keyboard is under (the first, in list order).
const UserLanguage* ourLanguage(const std::vector<UserLanguage>& list, const std::string& ourSpec) {
    for (const UserLanguage& l : list)
        if (isVietnameseTag(l.tag) && hasSpec(l, ourSpec)) return &l;
    return nullptr;
}

bool allDigits(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s)
        if (c < '0' || c > '9') return false;
    return true;
}
}  // namespace

bool isVietnameseTag(const std::string& tag) {
    if (tag.size() < 2 || lower(tag[0]) != 'v' || lower(tag[1]) != 'i') return false;
    return tag.size() == 2 || tag[2] == '-' || tag[2] == '_';
}

bool sameSpec(const std::string& a, const std::string& b) { return equalNoCase(a, b); }

std::string languageAddedByUs(const std::vector<UserLanguage>& before, const std::vector<UserLanguage>& after,
                              const std::string& ourSpec) {
    const UserLanguage* now = ourLanguage(after, ourSpec);
    if (!now) return "";
    const UserLanguage* was = findTag(before, now->tag);
    if (!was) return now->tag;
    return othersThan(*was, ourSpec) == 0 ? now->tag : "";
}

LangCleanupPlan planLanguageCleanup(const std::vector<UserLanguage>& now, const std::string& ourSpec,
                                    const std::string& recordedTag) {
    LangCleanupPlan p;
    const UserLanguage* l = ourLanguage(now, ourSpec);
    if (!l) return p;
    p.tag = l->tag;
    if (othersThan(*l, ourSpec) > 0) {
        p.action = LangCleanup::RemoveKeyboard;
        return p;
    }
    const bool ours = !recordedTag.empty() && equalNoCase(recordedTag, l->tag);
    const bool first = !now.empty() && equalNoCase(now.front().tag, l->tag);
    // Another Vietnamese language in the list ("vi" and "vi-VN"): what is removed with a
    // language (its layouts, its CTF entries) is keyed by the language id both share.
    size_t vietnamese = 0;
    for (const UserLanguage& u : now)
        if (isVietnameseTag(u.tag)) ++vietnamese;
    p.action = ours && !first && now.size() > 1 && vietnamese == 1 ? LangCleanup::RemoveLanguage
                                                                    : LangCleanup::RestoreWindowsKeyboard;
    return p;
}

LangLeftover languageLeftover(const std::vector<UserLanguage>& afterApi, const LangCleanupPlan& plan,
                              const std::string& ourSpec) {
    LangLeftover out;
    if (plan.action == LangCleanup::Nothing) return out;
    const UserLanguage* l = findTag(afterApi, plan.tag);
    if (!l) return out;  // Windows took the language out itself
    out.tag = l->tag;
    out.dropOurInput = hasSpec(*l, ourSpec);
    size_t others = 0, windowsOwn = 0;
    for (const std::string& i : l->inputs) {
        if (sameSpec(i, ourSpec)) continue;
        ++others;
        if (sameSpec(i, kWindowsVietnameseSpec)) ++windowsOwn;
    }
    switch (plan.action) {
        case LangCleanup::RemoveKeyboard: break;
        case LangCleanup::RestoreWindowsKeyboard:
            // The user's language never stays without a keyboard.
            out.writeWindowsKeyboard = others == 0;
            break;
        case LangCleanup::RemoveLanguage:
            if (others == windowsOwn && afterApi.size() > 1)
                out.dropLanguage = true;
            else
                out.writeWindowsKeyboard = others == 0;
            break;
        case LangCleanup::Nothing: break;
    }
    if (out.dropLanguage) out.dropOurInput = false;  // the whole key goes
    return out;
}

std::vector<std::string> languagesWithout(const std::vector<std::string>& tags, const std::string& tag) {
    std::vector<std::string> out;
    for (const std::string& t : tags)
        if (!equalNoCase(t, tag)) out.push_back(t);
    return out;
}

bool isVietnameseKlid(const std::string& klid) {
    if (klid.size() != 8) return false;
    for (char c : klid) {
        const char l = lower(c);
        if (!((l >= '0' && l <= '9') || (l >= 'a' && l <= 'f'))) return false;
    }
    return equalNoCase(klid.substr(4), "042a");
}

PreloadRewrite preloadWithoutVietnamese(const std::vector<std::pair<std::string, std::string>>& preload,
                                        const std::vector<std::string>& substituteNames) {
    PreloadRewrite out;
    std::vector<std::pair<std::string, std::string>> ordered = preload;
    std::stable_sort(ordered.begin(), ordered.end(), [](const auto& a, const auto& b) {
        const bool na = allDigits(a.first), nb = allDigits(b.first);
        if (na != nb) return na;  // numbered names first
        if (!na) return false;
        return std::strtoul(a.first.c_str(), nullptr, 10) < std::strtoul(b.first.c_str(), nullptr, 10);
    });
    std::vector<std::string> dropped;
    for (const auto& [name, value] : ordered) {
        (void)name;
        if (isVietnameseKlid(value))
            dropped.push_back(value);
        else
            out.preload.push_back(value);
    }
    if (dropped.empty() || out.preload.empty()) {  // nothing to do, or it would empty the list
        out.preload.clear();
        for (const auto& kv : ordered) out.preload.push_back(kv.second);
        return out;
    }
    out.changed = true;
    for (const std::string& s : substituteNames)
        for (const std::string& d : dropped)
            if (equalNoCase(s, d)) {
                out.dropSubstitutes.push_back(s);
                break;
            }
    return out;
}

std::vector<std::string> sortOrderKeysToDelete(const std::vector<std::pair<std::string, std::string>>& numbered,
                                               const std::string& ourClsid) {
    std::vector<std::pair<std::string, std::string>> ordered = numbered;
    std::sort(ordered.begin(), ordered.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });  // "00000000" < "00000001"
    std::vector<std::string> out;
    for (auto it = ordered.rbegin(); it != ordered.rend(); ++it) {
        if (!equalNoCase(it->second, ourClsid)) break;
        out.push_back(it->first);
    }
    return out;
}

std::vector<uintptr_t> vietnameseLayoutsToUnload(const std::vector<uintptr_t>& stillFoundLayoutHkls) {
    std::vector<uintptr_t> out;
    for (uintptr_t hkl : stillFoundLayoutHkls) {
        if (!hkl || (hkl & 0xFFFF) != 0x042A) continue;
        if (std::find(out.begin(), out.end(), hkl) == out.end()) out.push_back(hkl);
    }
    return out;
}

}  // namespace vtx
