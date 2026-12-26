#include "onboarding.h"

#include <cstdio>

namespace vtx {

bool parseSetupUserArgs(const std::vector<std::wstring>& args, SetupTrigger& out) {
    bool setup = false, active = false;
    for (const std::wstring& a : args) {
        if (a == L"--setup-user") setup = true;
        else if (a == L"--active-setup") active = true;
    }
    if (!setup) return false;
    out = active ? SetupTrigger::ActiveSetup : SetupTrigger::Installer;
    return true;
}

UserSetupPlan planUserSetup(SetupTrigger trigger, const UserSetupState& s) {
    UserSetupPlan p;
    if (s.systemAccount) return p;
    if (trigger == SetupTrigger::Installer) {
        p.addKeyboard = p.markDone = true;
        p.autostart = !s.setupDone || s.autostartPresent;
        p.welcomePending = !s.setupDone && !s.welcomeShown;
        return p;
    }
    if (s.setupDone) return p;  // set up before: respect what the user changed since
    p.addKeyboard = p.autostart = p.markDone = true;
    // AppStart shows the welcome in the same run (decideWelcome sees setupDone == false).
    p.welcomePending = trigger == SetupTrigger::ActiveSetup && !s.welcomeShown;
    return p;
}

WelcomeAction decideWelcome(bool interactive, bool welcomePending, bool welcomeShown, bool setupDoneBeforeThisRun) {
    if (welcomeShown) return WelcomeAction::Nothing;
    if (welcomePending || !setupDoneBeforeThisRun) return interactive ? WelcomeAction::Show : WelcomeAction::Nothing;
    return WelcomeAction::MarkShown;  // upgraded from a version without onboarding
}

const char* profileName(TypingProfile p) {
    switch (p) {
        case TypingProfile::Vi: return "vi";
        case TypingProfile::Mixed: return "mixed";
        case TypingProfile::En: return "en";
    }
    return "vi";
}

bool parseProfile(const std::string& s, TypingProfile& out) {
    for (TypingProfile p : {TypingProfile::Vi, TypingProfile::Mixed, TypingProfile::En})
        if (s == profileName(p)) {
            out = p;
            return true;
        }
    return false;
}

void applyProfile(Settings& s, TypingProfile p) {
    const bool mixed = p != TypingProfile::Vi;
    s.autoRestore = true;
    s.contextualEnglish = true;  // vi: today's default (ON)
    s.retroactiveEnglish = mixed;
    s.englishByFrequency = mixed;
    s.collisionPrefersVietnamese = true;
    s.startEnglish = p == TypingProfile::En;
}

std::vector<bool Settings::*> profileFields() {
    return {&Settings::autoRestore,        &Settings::contextualEnglish,          &Settings::retroactiveEnglish,
            &Settings::englishByFrequency, &Settings::collisionPrefersVietnamese, &Settings::startEnglish};
}

std::vector<bool Settings::*> profileTurnedOn(TypingProfile p) {
    Settings s;
    applyProfile(s, p);
    std::vector<bool Settings::*> out;
    for (bool Settings::*f : profileFields())
        if (s.*f) out.push_back(f);
    return out;
}

std::vector<bool Settings::*> profileChanges(const Settings& s, TypingProfile p) {
    Settings target = s;
    applyProfile(target, p);
    std::vector<bool Settings::*> out;
    for (bool Settings::*f : profileFields())
        if (s.*f != target.*f) out.push_back(f);
    return out;
}

bool matchProfile(const Settings& s, const std::string& lastChosen, TypingProfile& out) {
    TypingProfile last = TypingProfile::Vi;
    const bool haveLast = parseProfile(lastChosen, last);
    bool found = false;
    for (TypingProfile p : {TypingProfile::Vi, TypingProfile::Mixed, TypingProfile::En}) {
        if (!profileChanges(s, p).empty()) continue;
        if (!found) out = p;
        found = true;
        if (haveLast && p == last) out = p;
    }
    return found;
}

bool profileNeedsConfirmation(const Settings& s, TypingProfile p, const std::string& lastChosen) {
    TypingProfile m = TypingProfile::Vi;
    return !matchProfile(s, lastChosen, m) && !profileChanges(s, p).empty();
}

OnboardingAction decideOnboarding(int onboardingDone, WelcomeAction welcome) {
    if (onboardingDone == 1) return OnboardingAction::Nothing;
    if (welcome == WelcomeAction::Show) return OnboardingAction::ShowWelcome;
    if (onboardingDone == 0) return OnboardingAction::ShowProfile;
    return OnboardingAction::Upgrade;
}

namespace {
struct ImeExe {
    const char* exe;
    int product;
};
// Image names (lower-case) of the hook-based Vietnamese input methods of other vendors —
// matched against running processes, so they must stay literal. Several builds of one
// product (32/64-bit, renamed releases) share a product number.
const ImeExe kImeExes[] = {
    {"unikeynt.exe", 1},  {"unikey.exe", 1},   {"unikey64.exe", 1},  {"evkey64.exe", 2},
    {"evkey.exe", 2},     {"evkey32.exe", 2},  {"openkey64.exe", 3}, {"openkey.exe", 3},
    {"openkey32.exe", 3}, {"vkey.exe", 4},     {"gotiengviet.exe", 5},
};

std::string upper(std::string s) {
    for (char& c : s)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    return s;
}
}  // namespace

bool classifyImeProcess(const std::string& exeLower, ConflictKind& out, int* product) {
    for (const ImeExe& e : kImeExes)
        if (exeLower == e.exe) {
            out = ConflictKind::OtherIme;
            if (product) *product = e.product;
            return true;
        }
    return false;
}

size_t knownImeImageCount() { return sizeof kImeExes / sizeof kImeExes[0]; }
const char* knownImeImage(size_t i) { return i < knownImeImageCount() ? kImeExes[i].exe : ""; }

const char* conflictName(ConflictKind k) {
    switch (k) {
        case ConflictKind::OtherIme: return "";
        case ConflictKind::MicrosoftVietnamese: return "Microsoft Vietnamese";
        case ConflictKind::WindowsHotkey: return "Windows Ctrl+Shift";
    }
    return "";
}

bool isOtherVietnameseProfile(const ViProfile& p, const std::string& ourClsid) {
    if ((p.langId & 0xFFFF) != 0x042A || !p.enabled) return false;
    if (p.isTip) return !p.clsid.empty() && upper(p.clsid) != upper(ourClsid);
    return true;  // a keyboard layout for vi-VN (VietTelex is a TIP, never a layout)
}

std::string layoutOrTipSpec(const ViProfile& p) {
    char buf[128];
    const unsigned lang = p.langId & 0xFFFF;
    if (p.isTip) {
        if (p.clsid.size() != 38 || p.profile.size() != 38) return {};
        std::snprintf(buf, sizeof buf, "%04X:%s%s", lang, upper(p.clsid).c_str(), upper(p.profile).c_str());
        return buf;
    }
    // Plain layouts only (device id == language: 0x042A042A -> KLID 0000042A). Variant
    // layouts (0xF0xx device ids) map to KLIDs through the registry; not expressible here.
    if (((p.hkl >> 16) & 0xFFFF) != (p.hkl & 0xFFFF)) return {};
    std::snprintf(buf, sizeof buf, "%04X:%08X", lang, static_cast<unsigned>(p.hkl & 0xFFFF));
    return buf;
}

}  // namespace vtx
