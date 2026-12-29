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
    return findTag(before, now->tag) ? "" : now->tag;  // already there: nobody knows who added it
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

bool languageKeepsAnotherKeyboard(const std::vector<UserLanguage>& end, const std::string& tag,
                                  const std::string& ourSpec) {
    const UserLanguage* l = tag.empty() ? nullptr : findTag(end, tag);
    return l && othersThan(*l, ourSpec) > 0;
}

std::vector<std::pair<std::string, std::string>> preloadInOrder(
    const std::vector<std::pair<std::string, std::string>>& preload) {
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto& kv : preload)
        if (allDigits(kv.first)) out.push_back(kv);
    std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
        return std::strtoul(a.first.c_str(), nullptr, 10) < std::strtoul(b.first.c_str(), nullptr, 10);
    });
    return out;
}

std::string preloadRecord(const std::vector<std::string>& values) {
    std::string out;
    for (const std::string& v : values) {
        if (!out.empty()) out += ',';
        out += v;
    }
    return out;
}

std::vector<std::string> parsePreloadRecord(const std::string& record) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : record) {
        if (c == ',') {
            if (!cur.empty()) out.push_back(cur);
            cur.clear();
        } else if (c != ' ') {
            cur += c;
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

std::vector<std::string> preloadOrderRestored(const std::vector<std::string>& current,
                                              const std::vector<std::string>& recorded) {
    auto in = [](const std::vector<std::string>& v, const std::string& s) {
        for (const std::string& x : v)
            if (equalNoCase(x, s)) return true;
        return false;
    };
    // The recorded entries still present, in the recorded order (each once)...
    std::vector<std::string> want;
    for (const std::string& r : recorded)
        if (in(current, r) && !in(want, r)) want.push_back(r);
    // ...go into the places such entries hold now.
    std::vector<std::string> out = current;
    size_t next = 0;
    for (size_t i = 0; i < out.size() && next < want.size(); ++i) {
        if (!in(recorded, out[i])) continue;
        // The spelling the registry has now is kept.
        for (const std::string& c : current)
            if (equalNoCase(c, want[next])) {
                out[i] = c;
                break;
            }
        ++next;
    }
    // Never anything but the same entries in another order (a value listed twice could
    // otherwise be lost): when in doubt the list stays as it is.
    std::vector<std::string> a = current, b = out;
    auto less = [](const std::string& x, const std::string& y) {
        return std::lexicographical_compare(x.begin(), x.end(), y.begin(), y.end(),
                                            [](char p, char q) { return lower(p) < lower(q); });
    };
    std::sort(a.begin(), a.end(), less);
    std::sort(b.begin(), b.end(), less);
    for (size_t i = 0; i < a.size(); ++i)
        if (!equalNoCase(a[i], b[i])) return current;
    return out;
}

std::vector<std::string> preloadVietnameseBehind(const std::vector<std::string>& current) {
    std::vector<std::string> out, vietnamese;
    for (const std::string& v : current) (isVietnameseKlid(v) ? vietnamese : out).push_back(v);
    if (out.empty()) return current;  // only Vietnamese layouts: nothing to put in front
    out.insert(out.end(), vietnamese.begin(), vietnamese.end());
    return out;
}

bool sameLayout(uintptr_t a, uintptr_t b) {
    return static_cast<uint32_t>(a) == static_cast<uint32_t>(b);
}

bool layoutOfListedKeyboard(const std::string& spec, const std::vector<TextServiceLayout>& services,
                            uintptr_t& hkl) {
    static const char kPrefix[] = "042A:";
    const size_t n = sizeof kPrefix - 1;
    if (spec.size() <= n || !equalNoCase(spec.substr(0, n), kPrefix)) return false;
    const std::string rest = spec.substr(n);
    if (rest[0] == '{') {  // a text service: the layout it types through
        for (const TextServiceLayout& t : services) {
            if (!sameSpec(t.spec, spec)) continue;
            if (!t.substitute) return false;  // none reported: it does not say (2.0.8 field test)
            hkl = (((t.substitute >> 16) & 0xFFFF) << 16) | kVietnameseLangId;
            return true;
        }
        return false;
    }
    if (rest.size() != 8) return false;
    unsigned long klid = 0;
    for (char c : rest) {
        const char l = lower(c);
        const int d = (l >= '0' && l <= '9') ? l - '0' : (l >= 'a' && l <= 'f') ? l - 'a' + 10 : -1;
        if (d < 0) return false;
        klid = (klid << 4) | static_cast<unsigned long>(d);
    }
    if (klid >> 16) return false;  // a layout variant: its handle is not its id
    hkl = (static_cast<uintptr_t>(klid & 0xFFFF) << 16) | kVietnameseLangId;
    return true;
}

bool otherVietnameseKeyboardListed(const std::vector<UserLanguage>& list, const std::string& ourSpec) {
    for (const UserLanguage& l : list)
        if (isVietnameseTag(l.tag) && othersThan(l, ourSpec) > 0) return true;
    return false;
}

bool strayWindowsAreSent(bool leaving, bool otherVietnameseListed, bool vietTelexInFrontBefore) {
    return leaving || !otherVietnameseListed || vietTelexInFrontBefore;
}

namespace {
// "0000042a" -> 0x0000042A; false when not 8 hex digits.
bool parseKlid(const std::string& text, unsigned long& klid) {
    if (text.size() != 8) return false;
    klid = 0;
    for (char c : text) {
        const char l = lower(c);
        const int d = (l >= '0' && l <= '9') ? l - '0' : (l >= 'a' && l <= 'f') ? l - 'a' + 10 : -1;
        if (d < 0) return false;
        klid = (klid << 4) | static_cast<unsigned long>(d);
    }
    return true;
}

bool isTextServiceSpec(const std::string& spec) { return spec.find('{') != std::string::npos; }

const TextServiceLayout* serviceOf(const std::vector<TextServiceLayout>& services, const std::string& spec) {
    for (const TextServiceLayout& t : services)
        if (sameSpec(t.spec, spec)) return &t;
    return nullptr;
}

bool noted(const std::vector<std::string>& seen, const std::string& spec) {
    for (const std::string& s : seen)
        if (sameSpec(s, spec)) return true;
    return false;
}

std::string hex8(uintptr_t v) {
    static const char digits[] = "0123456789abcdef";
    std::string out(8, '0');
    for (int i = 7; i >= 0; --i, v >>= 4) out[static_cast<size_t>(i)] = digits[v & 0xF];
    return out;
}
}  // namespace

SignInLayouts vietnameseSignInLayouts(const std::vector<std::pair<std::string, std::string>>& preload,
                                      const std::vector<std::pair<std::string, std::string>>& substitutes) {
    bool anyVietnamese = false;
    for (const auto& entry : preload) {
        unsigned long id = 0;
        if (!parseKlid(entry.second, id)) return SignInLayouts::Unknown;
        if ((id & 0xFFFF) != kVietnameseLangId) continue;
        anyVietnamese = true;
        const std::string* substitute = nullptr;
        for (const auto& sub : substitutes)
            if (equalNoCase(sub.first, entry.second)) substitute = &sub.second;
        unsigned long layout = id;
        if (substitute) {
            if (!parseKlid(*substitute, layout)) return SignInLayouts::Unknown;
        } else if (id != kVietnameseLangId) {
            return SignInLayouts::Unknown;  // a made-up id (d001042a) without its substitute
        }
        if (layout == kVietnameseLangId) return SignInLayouts::WithWindowsLayout;
    }
    return anyVietnamese ? SignInLayouts::WithoutWindowsLayout : SignInLayouts::Unknown;
}

void noteSeenWithoutWindowsLayout(std::vector<std::string>& seen, const std::vector<uintptr_t>& loaded,
                                  const std::vector<UserLanguage>& list, const std::string& ourSpec) {
    bool vietnamese = false;
    for (uintptr_t hkl : loaded) {
        if (!hkl || (hkl & 0xFFFF) != kVietnameseLangId) continue;
        if (sameLayout(hkl, kWindowsVietnameseHkl)) return;
        vietnamese = true;
    }
    if (!vietnamese) return;
    for (const UserLanguage& l : list) {
        if (!isVietnameseTag(l.tag)) continue;
        for (const std::string& i : l.inputs)
            if (!sameSpec(i, ourSpec) && !noted(seen, i)) seen.push_back(i);
    }
}

WindowsLayoutVerdict judgeWindowsLayout(const std::vector<UserLanguage>& list, const std::string& ourSpec,
                                        const LayoutEvidence& evidence) {
    bool others = false, allSay = true, allSeen = true;
    WindowsLayoutVerdict stoodOn = WindowsLayoutVerdict::NotJudged;
    for (const UserLanguage& l : list) {
        if (!isVietnameseTag(l.tag)) continue;
        if (l.inputs.empty()) return WindowsLayoutVerdict::LanguageEmpty;
        for (const std::string& i : l.inputs) {
            if (sameSpec(i, ourSpec)) continue;
            others = true;
            uintptr_t hkl = 0;
            if (!layoutOfListedKeyboard(i, evidence.services, hkl)) {
                allSay = false;
            } else if (sameLayout(hkl, kWindowsVietnameseHkl) && stoodOn == WindowsLayoutVerdict::NotJudged) {
                stoodOn = isTextServiceSpec(i) ? WindowsLayoutVerdict::ServiceStandsOnIt
                                               : WindowsLayoutVerdict::ListNamesIt;
            }
            if (!noted(evidence.seenWithout, i)) allSeen = false;
        }
    }
    if (!others) return WindowsLayoutVerdict::NotJudged;
    if (stoodOn != WindowsLayoutVerdict::NotJudged) return stoodOn;
    if (evidence.signIn == SignInLayouts::WithWindowsLayout) return WindowsLayoutVerdict::SignInLoadsIt;
    if (evidence.signIn == SignInLayouts::WithoutWindowsLayout) return WindowsLayoutVerdict::StraySignIn;
    if (allSeen) return WindowsLayoutVerdict::StraySeen;
    if (allSay) return WindowsLayoutVerdict::StrayServices;
    return WindowsLayoutVerdict::NoEvidence;
}

const char* verdictForLog(WindowsLayoutVerdict v) {
    switch (v) {
        case WindowsLayoutVerdict::NotJudged:
            return "no other Vietnamese keyboard in the list";
        case WindowsLayoutVerdict::LanguageEmpty:
            return "left alone: a Vietnamese language of the list has no keyboard";
        case WindowsLayoutVerdict::ListNamesIt:
            return "left alone: the list names it (042A:0000042A)";
        case WindowsLayoutVerdict::ServiceStandsOnIt:
            return "left alone: a listed text service reports it as its layout";
        case WindowsLayoutVerdict::SignInLoadsIt:
            return "left alone: a sign-in loads it (Preload)";
        case WindowsLayoutVerdict::StraySignIn:
            return "stray: a sign-in loads Vietnamese without it (Preload through Substitutes)";
        case WindowsLayoutVerdict::StraySeen:
            return "stray: every listed keyboard was seen in this run without it";
        case WindowsLayoutVerdict::StrayServices:
            return "stray: every listed keyboard reports another layout";
        case WindowsLayoutVerdict::NoEvidence:
            return "left alone: nothing says the listed keyboards do without it";
    }
    return "";
}

std::vector<std::string> describeListedKeyboards(const std::vector<UserLanguage>& list, const std::string& ourSpec,
                                                 const LayoutEvidence& evidence) {
    std::vector<std::string> out;
    for (const UserLanguage& l : list) {
        if (!isVietnameseTag(l.tag)) continue;
        for (const std::string& i : l.inputs) {
            if (sameSpec(i, ourSpec)) continue;
            std::string line = "in the list: " + i;
            if (isTextServiceSpec(i)) {
                const TextServiceLayout* t = serviceOf(evidence.services, i);
                line += ", text service";
                if (!t) {
                    line += ", not reported by Windows";
                } else {
                    line += std::string(t->enabled ? ", enabled" : ", NOT enabled") +
                            (t->keyboard ? "" : ", not a keyboard service") +
                            (t->substitute ? ", substitute " + hex8(t->substitute) : ", no substitute reported");
                }
            } else {
                line += ", layout";
            }
            line += noted(evidence.seenWithout, i) ? ", seen without Windows' layout" : ", not seen without Windows' layout";
            uintptr_t hkl = 0;
            if (layoutOfListedKeyboard(i, evidence.services, hkl))
                line += std::string(" -> stands on ") + hex8(hkl) +
                        (sameLayout(hkl, kWindowsVietnameseHkl) ? " (Windows' own layout)" : "");
            else
                line += " -> does not say what it stands on";
            out.push_back(line);
        }
    }
    return out;
}

std::vector<uintptr_t> strayVietnameseLayouts(const std::vector<uintptr_t>& loaded,
                                              const std::vector<UserLanguage>& list, const std::string& ourSpec,
                                              unsigned ourLayoutWord, const LayoutEvidence& evidence) {
    bool oursListed = false;
    for (const UserLanguage& l : list) {
        if (!isVietnameseTag(l.tag)) continue;
        if (l.inputs.empty()) return {};  // Windows stands the language's own layout behind it
        for (const std::string& i : l.inputs) oursListed = oursListed || sameSpec(i, ourSpec);
    }
    const WindowsLayoutVerdict verdict = judgeWindowsLayout(list, ourSpec, evidence);
    const bool others = verdict != WindowsLayoutVerdict::NotJudged;
    std::vector<uintptr_t> out;
    for (uintptr_t hkl : loaded) {
        if (!hkl || (hkl & 0xFFFF) != kVietnameseLangId) continue;
        if (others) {
            // Other keyboards in the list: only Windows' own layout is judged.
            if (!sameLayout(hkl, kWindowsVietnameseHkl) || !verdictIsStray(verdict)) continue;
        } else if (oursListed && ((hkl >> 16) & 0xFFFF) == (ourLayoutWord & 0xFFFF)) {
            continue;  // VietTelex's own
        }
        bool dup = false;
        for (uintptr_t o : out) dup = dup || sameLayout(o, hkl);
        if (!dup) out.push_back(hkl);
    }
    return out;
}

bool threadNeedsAnotherLayout(uintptr_t threadHkl, const SessionRepair& plan, const std::vector<uintptr_t>& loaded) {
    if (!threadHkl || plan.unload.empty() || !plan.activate) return false;
    for (uintptr_t s : plan.unload)
        if (sameLayout(s, threadHkl)) return true;
    if ((threadHkl & 0xFFFF) != kVietnameseLangId) return false;
    for (uintptr_t l : loaded)
        if (sameLayout(l, threadHkl)) return false;
    return true;  // a Vietnamese layout that is gone
}

SessionRepair planSessionRepair(const std::vector<uintptr_t>& loaded, const std::vector<UserLanguage>& list,
                                const std::string& ourSpec, unsigned ourLayoutWord,
                                const std::vector<uintptr_t>& preferred, bool leaving,
                                const LayoutEvidence& evidence) {
    SessionRepair r;
    const std::vector<uintptr_t> stray = strayVietnameseLayouts(loaded, list, ourSpec, ourLayoutWord, evidence);
    if (stray.empty()) return r;
    auto usable = [&](uintptr_t hkl) {
        if (!hkl) return false;
        if (leaving && (hkl & 0xFFFF) == kVietnameseLangId) return false;
        bool isLoaded = false;
        for (uintptr_t l : loaded) isLoaded = isLoaded || sameLayout(l, hkl);
        for (uintptr_t s : stray)
            if (sameLayout(s, hkl)) return false;
        return isLoaded;
    };
    for (uintptr_t p : preferred)
        if (!r.activate && usable(p)) r.activate = p;
    for (uintptr_t l : loaded)
        if (!r.activate && usable(l)) r.activate = l;
    if (r.activate) r.unload = stray;  // never the only layout of the session
    return r;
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
