#include "tip_control.h"

#include "app_feel.h"

#include <windows.h>
#include <msctf.h>

#include <cstdio>
#include <cwchar>

#include <string>

#include "foreground.h"
#include "input_switch.h"
#include "language_cleanup.h"
#include "portable.h"
#include "registration.h"
#include "settings_store.h"

// Windows SDK msctf.h values (older mingw-w64 headers lack some).
#ifndef TF_IPP_FLAG_ENABLED
#define TF_IPP_FLAG_ENABLED 0x00000002
#endif
#ifndef TF_PROFILETYPE_INPUTPROCESSOR
#define TF_PROFILETYPE_INPUTPROCESSOR 0x0001
#endif
#ifndef TF_PROFILETYPE_KEYBOARDLAYOUT
#define TF_PROFILETYPE_KEYBOARDLAYOUT 0x0002
#endif
// ActivateProfile's flags come from core/input_switch.h (sessionSelectFlags): the mingw-w64
// msctf.h has none, and the fallback that stood here had TF_IPPMF_FORSESSION wrong
// (0x00000001 = TF_IPPMF_ENABLEPROFILE). A header that does define them must agree.
#ifdef TF_IPPMF_FORSESSION
static_assert(TF_IPPMF_FORSESSION == vtx::kIppmfForSession, "TF_IPPMF_FORSESSION");
#endif
#ifdef TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE
static_assert(TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE == vtx::kIppmfDontCareCurrentInputLanguage,
              "TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE");
#endif

namespace vtx::app {

namespace {
constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValue[] = L"VietTelex";
// Windows' own per-user startup list (Settings → Apps → Startup, Task Manager): core/startup.h.
constexpr wchar_t kApprovedKey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
constexpr DWORD ILOT_UNINSTALL_ = 0x00000001;

using InstallLayoutOrTipFn = BOOL(WINAPI*)(LPCWSTR, DWORD);

// "042A:{CLSID}{PROFILE}" from the shared registration data.
std::wstring tipSpec() {
    char buf[128];
    snprintf(buf, sizeof buf, "%04X:%s%s", static_cast<unsigned>(vtx::reg::kLangId), vtx::reg::kClsid,
             vtx::reg::kProfile);
    std::wstring w;
    for (const char* p = buf; *p; ++p) w.push_back(static_cast<wchar_t>(*p));
    return w;
}

bool callInstall(const std::wstring& spec, DWORD flags) {
    HMODULE input = LoadLibraryExW(L"input.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!input) return false;
    auto fn = reinterpret_cast<InstallLayoutOrTipFn>(
        reinterpret_cast<void*>(GetProcAddress(input, "InstallLayoutOrTip")));
    bool ok = fn && fn(spec.c_str(), flags);
    FreeLibrary(input);
    return ok;
}

std::wstring selfPath() {
    wchar_t buf[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return (n > 0 && n < MAX_PATH) ? std::wstring(buf, n) : std::wstring();
}
}  // namespace

namespace {
// SetDefaultLayoutOrTip (input.dll, documented in the TSF reference; no import library:
// LoadLibrary + GetProcAddress as the documentation shows). Profile-list format
// "0x042A:{CLSID}{PROFILE}"; flags 0 = store it AND apply it to the current session.
bool callSetDefaultLayoutOrTip() {
    const std::string spec = defaultLayoutOrTipSpec(vtx::reg::kLangId, vtx::reg::kClsid, vtx::reg::kProfile);
    const std::wstring w(spec.begin(), spec.end());
    HMODULE input = LoadLibraryExW(L"input.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!input) return false;
    using SetDefaultFn = BOOL(WINAPI*)(LPCWSTR, DWORD);
    auto fn = reinterpret_cast<SetDefaultFn>(reinterpret_cast<void*>(GetProcAddress(input, "SetDefaultLayoutOrTip")));
    const bool ok = fn && fn(w.c_str(), 0);
    FreeLibrary(input);
    return ok;
}

// "Override for default input method": the per-user registry value the documented
// Set-WinDefaultInputMethodOverride cmdlet stores. Written directly — launching a hidden
// shell for the cmdlet got the exe flagged by antivirus heuristics (issue #157, 1.3.15–1.3.21).
bool writeOverride() {
    const std::string spec = inputMethodOverrideSpec(vtx::reg::kLangId, vtx::reg::kClsid, vtx::reg::kProfile);
    const std::wstring w(spec.begin(), spec.end());
    return RegSetKeyValueW(HKEY_CURRENT_USER, L"Control Panel\\International\\User Profile", L"InputMethodOverride",
                           REG_SZ, w.c_str(), static_cast<DWORD>((w.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
}
}  // namespace

OverrideState inputMethodOverride() {
    wchar_t buf[256] = {};
    DWORD sz = sizeof buf;
    const bool present = RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\International\\User Profile",
                                      L"InputMethodOverride", RRF_RT_REG_SZ, nullptr, buf, &sz) == ERROR_SUCCESS;
    std::string v;
    for (const wchar_t* p = buf; present && *p; ++p) v.push_back(*p < 0x80 ? static_cast<char>(*p) : '?');
    return overrideState(present, v, vtx::reg::kLangId, vtx::reg::kClsid, vtx::reg::kProfile);
}

bool setDefaultKeyboardForUser() {
    // Override first, so SetDefaultLayoutOrTip (which applies to the running session)
    // already sees it.
    const bool wrote = inputMethodOverride() == OverrideState::VietTelex || writeOverride();
    const bool set = callSetDefaultLayoutOrTip();
    const OverrideState after = inputMethodOverride();
    appLog("app", std::string("default input method override: ") + (wrote ? "set" : "write failed") +
                      (after == OverrideState::VietTelex ? " -> VietTelex" : " -> not VietTelex"));
    return after == OverrideState::VietTelex || (!wrote && set && after == OverrideState::None);
}

unsigned defaultInputLangId() {
    HKL hkl = nullptr;
    if (!SystemParametersInfoW(SPI_GETDEFAULTINPUTLANG, 0, &hkl, 0) || !hkl) return 0;
    return LOWORD(reinterpret_cast<ULONG_PTR>(hkl));
}

// ---------------------------------------------------------------- the user's language list
// (core/language_cleanup.h) HKCU\Control Panel\International\User Profile: `Languages` and
// one key per tag whose value names are the input methods. Read here; written only by
// Windows' own call — and, at uninstall, put right by hand where that call left it wrong.
namespace {
constexpr wchar_t kUserProfileKey[] = L"Control Panel\\International\\User Profile";
constexpr wchar_t kLanguageRecord[] = L"viLanguageAddedByUs";  // HKCU\Software\VietTelex
constexpr wchar_t kRecordUsersOwn[] = L"-";                    // "the language is the user's own"

std::string asciiOf(const std::wstring& w) {
    std::string s;
    for (wchar_t c : w) s.push_back(c < 0x80 ? static_cast<char>(c) : '?');
    return s;
}
std::wstring widenAsciiStr(const std::string& s) { return std::wstring(s.begin(), s.end()); }

std::vector<std::wstring> readMultiSz(HKEY root, const wchar_t* key, const wchar_t* value) {
    std::vector<std::wstring> out;
    DWORD bytes = 0;
    if (RegGetValueW(root, key, value, RRF_RT_REG_MULTI_SZ, nullptr, nullptr, &bytes) != ERROR_SUCCESS || bytes < 2)
        return out;
    std::vector<wchar_t> buf(bytes / sizeof(wchar_t) + 2, 0);
    bytes = static_cast<DWORD>(buf.size() * sizeof(wchar_t));
    if (RegGetValueW(root, key, value, RRF_RT_REG_MULTI_SZ, nullptr, buf.data(), &bytes) != ERROR_SUCCESS) return out;
    for (const wchar_t* p = buf.data(); *p; p += wcslen(p) + 1) out.emplace_back(p);
    return out;
}

// Value names of a key (and, with `data`, their REG_SZ data; "" for other types).
std::vector<std::pair<std::wstring, std::wstring>> readValues(HKEY root, const std::wstring& key) {
    std::vector<std::pair<std::wstring, std::wstring>> out;
    HKEY k;
    if (RegOpenKeyExW(root, key.c_str(), 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS) return out;
    for (DWORD i = 0;; ++i) {
        wchar_t name[256];
        DWORD nameLen = 256, type = 0;
        wchar_t data[256] = {};
        DWORD dataBytes = sizeof data - sizeof(wchar_t);
        const LONG r = RegEnumValueW(k, i, name, &nameLen, nullptr, &type, reinterpret_cast<BYTE*>(data), &dataBytes);
        if (r == ERROR_NO_MORE_ITEMS) break;
        if (r != ERROR_SUCCESS && r != ERROR_MORE_DATA) break;
        out.emplace_back(std::wstring(name, nameLen), (r == ERROR_SUCCESS && type == REG_SZ) ? std::wstring(data) : L"");
    }
    RegCloseKey(k);
    return out;
}

std::vector<std::wstring> readSubkeys(HKEY root, const std::wstring& key) {
    std::vector<std::wstring> out;
    HKEY k;
    if (RegOpenKeyExW(root, key.c_str(), 0, KEY_ENUMERATE_SUB_KEYS, &k) != ERROR_SUCCESS) return out;
    for (DWORD i = 0;; ++i) {
        wchar_t name[256];
        DWORD len = 256;
        if (RegEnumKeyExW(k, i, name, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
        out.emplace_back(name, len);
    }
    RegCloseKey(k);
    return out;
}

std::wstring regString(HKEY root, const std::wstring& key, const wchar_t* value) {
    wchar_t buf[256] = {};
    DWORD sz = sizeof buf - sizeof(wchar_t);
    if (RegGetValueW(root, key.c_str(), value, RRF_RT_REG_SZ, nullptr, buf, &sz) != ERROR_SUCCESS) return L"";
    return buf;
}

bool sameNoCase(const std::wstring& a, const std::wstring& b) {
    return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL;
}

// The tag list as a one-line count for the log (tags and specs are not typed text, but the
// log needs no more than this).
std::string describeList(const std::vector<vtx::UserLanguage>& list, const std::string& ourSpec) {
    std::string s = std::to_string(list.size()) + " language(s)";
    for (const vtx::UserLanguage& l : list) {
        if (!vtx::isVietnameseTag(l.tag)) continue;
        bool ours = false;
        for (const std::string& i : l.inputs) ours = ours || vtx::sameSpec(i, ourSpec);
        s += ", " + l.tag + " with " + std::to_string(l.inputs.size()) + " keyboard(s)" + (ours ? " (VietTelex among them)" : "");
    }
    return s;
}
}  // namespace

std::vector<vtx::UserLanguage> readUserLanguages() {
    std::vector<vtx::UserLanguage> out;
    for (const std::wstring& tag : readMultiSz(HKEY_CURRENT_USER, kUserProfileKey, L"Languages")) {
        vtx::UserLanguage l;
        l.tag = asciiOf(tag);
        for (const auto& v : readValues(HKEY_CURRENT_USER, std::wstring(kUserProfileKey) + L"\\" + tag))
            if (v.first.find(L':') != std::wstring::npos) l.inputs.push_back(asciiOf(v.first));  // "042A:…"
        out.push_back(std::move(l));
    }
    return out;
}

// Adds the keyboard and, the first time, records whether the Vietnamese language it sits
// under came with it (language_cleanup.h languageAddedByUs) — uninstall takes back only
// what VietTelex added. The first record stands: a later add (the keyboard was removed by
// hand and comes back) does not rewrite it.
bool addKeyboardForUser() {
    const std::string spec = asciiOf(tipSpec());
    const bool recordNow = readString(kLanguageRecord).empty();
    const std::vector<vtx::UserLanguage> before = recordNow ? readUserLanguages() : std::vector<vtx::UserLanguage>();
    const bool ok = callInstall(tipSpec(), 0);
    if (recordNow && ok) {
        const std::vector<vtx::UserLanguage> after = readUserLanguages();
        const std::string tag = vtx::languageAddedByUs(before, after, spec);
        bool listed = false;
        for (const vtx::UserLanguage& l : after)
            for (const std::string& i : l.inputs) listed = listed || vtx::sameSpec(i, spec);
        if (listed) {  // nothing is recorded about a list the keyboard did not reach
            writeString(kLanguageRecord, tag.empty() ? std::wstring(kRecordUsersOwn) : widenAsciiStr(tag));
            appLog("app", "keyboard added: " + describeList(after, spec) +
                              (tag.empty() ? " -> the Vietnamese language was the user's own (uninstall keeps it)"
                                           : " -> the language " + tag + " came with VietTelex (uninstall removes it "
                                                                          "if nothing else is under it)"));
        }
    }
    return ok;
}

bool removeKeyboardForUser() { return callInstall(tipSpec(), ILOT_UNINSTALL_); }

namespace {
constexpr wchar_t kCtfKey[] = L"Software\\Microsoft\\CTF";
constexpr wchar_t kKeyboardCategory[] = L"{34745C63-B2F0-4784-8B67-5E12C8701A31}";  // GUID_TFCAT_TIP_KEYBOARD
constexpr wchar_t kViLangKey[] = L"0x0000042a";

// Numbered entries (subkeys with a REG_SZ `value`, or values with REG_SZ data) naming
// `target`: the trailing ones go (language_cleanup.h sortOrderKeysToDelete).
int dropTrailingSubkeys(const std::wstring& key, const wchar_t* value, const std::string& target) {
    std::vector<std::pair<std::string, std::string>> numbered;
    for (const std::wstring& sub : readSubkeys(HKEY_CURRENT_USER, key))
        numbered.emplace_back(asciiOf(sub), asciiOf(regString(HKEY_CURRENT_USER, key + L"\\" + sub, value)));
    int n = 0;
    for (const std::string& name : vtx::sortOrderKeysToDelete(numbered, target))
        if (RegDeleteTreeW(HKEY_CURRENT_USER, (key + L"\\" + widenAsciiStr(name)).c_str()) == ERROR_SUCCESS) ++n;
    return n;
}

// Per-user CTF entries that still name VietTelex (HKCU only; the machine's are the MSI's).
int dropCtfLeftovers(bool languageGone) {
    const std::wstring ctf = kCtfKey;
    const std::wstring clsid = widenAsciiStr(vtx::reg::kClsid);
    int n = 0;
    if (RegDeleteTreeW(HKEY_CURRENT_USER, (ctf + L"\\TIP\\" + clsid).c_str()) == ERROR_SUCCESS) ++n;
    const std::wstring item = ctf + L"\\SortOrder\\AssemblyItem\\" + kViLangKey;
    const std::wstring assembly = ctf + L"\\Assemblies\\" + kViLangKey;
    if (languageGone) {
        if (RegDeleteTreeW(HKEY_CURRENT_USER, item.c_str()) == ERROR_SUCCESS) ++n;
        if (RegDeleteTreeW(HKEY_CURRENT_USER, assembly.c_str()) == ERROR_SUCCESS) ++n;
        // SortOrder\Language: "0000000N" = "0000042a" — the trailing one(s) only.
        std::vector<std::pair<std::string, std::string>> langs;
        const std::wstring order = ctf + L"\\SortOrder\\Language";
        for (const auto& v : readValues(HKEY_CURRENT_USER, order)) langs.emplace_back(asciiOf(v.first), asciiOf(v.second));
        for (const std::string& name : vtx::sortOrderKeysToDelete(langs, "0000042a"))
            if (RegDeleteKeyValueW(HKEY_CURRENT_USER, order.c_str(), widenAsciiStr(name).c_str()) == ERROR_SUCCESS) ++n;
        return n;
    }
    n += dropTrailingSubkeys(item + L"\\" + kKeyboardCategory, L"CLSID", vtx::reg::kClsid);
    // The language's remembered default: gone when it is VietTelex (Windows writes it again
    // for whatever is chosen next).
    const std::wstring def = assembly + L"\\" + kKeyboardCategory;
    if (sameNoCase(regString(HKEY_CURRENT_USER, def, L"Default"), clsid) &&
        RegDeleteTreeW(HKEY_CURRENT_USER, def.c_str()) == ERROR_SUCCESS)
        ++n;
    return n;
}

// The language VietTelex added leaves the list by hand: its key, its tag in `Languages`, its
// layouts in Keyboard Layout\Preload (+ Substitutes), and the Vietnamese layouts still
// loaded in this session.
bool dropLanguageByHand(const std::string& tag) {
    const std::wstring wtag = widenAsciiStr(tag);
    std::vector<std::string> tags;
    for (const std::wstring& t : readMultiSz(HKEY_CURRENT_USER, kUserProfileKey, L"Languages")) tags.push_back(asciiOf(t));
    const std::vector<std::string> kept = vtx::languagesWithout(tags, tag);
    if (kept.empty() || kept.size() == tags.size()) return false;
    std::vector<wchar_t> multi;
    for (const std::string& t : kept) {
        for (char c : t) multi.push_back(static_cast<wchar_t>(c));
        multi.push_back(0);
    }
    multi.push_back(0);
    if (RegSetKeyValueW(HKEY_CURRENT_USER, kUserProfileKey, L"Languages", REG_MULTI_SZ, multi.data(),
                        static_cast<DWORD>(multi.size() * sizeof(wchar_t))) != ERROR_SUCCESS)
        return false;
    RegDeleteTreeW(HKEY_CURRENT_USER, (std::wstring(kUserProfileKey) + L"\\" + wtag).c_str());

    const wchar_t* const kPreload = L"Keyboard Layout\\Preload";
    const wchar_t* const kSubstitutes = L"Keyboard Layout\\Substitutes";
    std::vector<std::pair<std::string, std::string>> preload;
    for (const auto& v : readValues(HKEY_CURRENT_USER, kPreload)) preload.emplace_back(asciiOf(v.first), asciiOf(v.second));
    std::vector<std::string> subs;
    for (const auto& v : readValues(HKEY_CURRENT_USER, kSubstitutes)) subs.push_back(asciiOf(v.first));
    const vtx::PreloadRewrite rw = vtx::preloadWithoutVietnamese(preload, subs);
    if (rw.changed) {
        for (const auto& v : preload) RegDeleteKeyValueW(HKEY_CURRENT_USER, kPreload, widenAsciiStr(v.first).c_str());
        for (size_t i = 0; i < rw.preload.size(); ++i) {
            const std::wstring name = std::to_wstring(i + 1), data = widenAsciiStr(rw.preload[i]);
            RegSetKeyValueW(HKEY_CURRENT_USER, kPreload, name.c_str(), REG_SZ, data.c_str(),
                            static_cast<DWORD>((data.size() + 1) * sizeof(wchar_t)));
        }
        for (const std::string& s : rw.dropSubstitutes)
            RegDeleteKeyValueW(HKEY_CURRENT_USER, kSubstitutes, widenAsciiStr(s).c_str());
    }
    for (uintptr_t hkl : keyboardLayouts())
        if ((hkl & 0xFFFF) == vtx::reg::kLangId) UnloadKeyboardLayout(reinterpret_cast<HKL>(hkl));
    return true;
}

bool ourSpecListed(const std::vector<vtx::UserLanguage>& list, const std::string& spec) {
    for (const vtx::UserLanguage& l : list)
        for (const std::string& i : l.inputs)
            if (vtx::sameSpec(i, spec)) return true;
    return false;
}
}  // namespace

// Uninstall, as the user (language_cleanup.h): the keyboard leaves the list; the language
// leaves only if VietTelex added it and nothing else is under it; per-user references to
// VietTelex go. Windows' own call first (the text service must still be registered: the MSI
// runs this before it removes the registration), the registry only for what that left wrong.
unsigned removeKeyboardAtUninstall() {
    unsigned bits = 0;
    const std::string spec = asciiOf(tipSpec());
    const std::wstring stored = readString(kLanguageRecord);
    const std::string recorded = stored == kRecordUsersOwn ? std::string() : asciiOf(stored);
    const std::vector<vtx::UserLanguage> now = readUserLanguages();
    const vtx::LangCleanupPlan plan = vtx::planLanguageCleanup(now, spec, recorded);
    appLog("app", "uninstall, language list: " + describeList(now, spec) + " -> plan " +
                      std::to_string(static_cast<int>(plan.action)) + (recorded.empty() ? " (no record: the language is the user's)" : ""));
    if (plan.action != vtx::LangCleanup::Nothing) bits |= vtx::kCleanupKeyboardWasListed;
    // The user's language never stays without a keyboard: Windows' own goes in first.
    if (plan.action == vtx::LangCleanup::RestoreWindowsKeyboard)
        callInstall(widenAsciiStr(vtx::kWindowsVietnameseSpec), 0);
    callInstall(tipSpec(), ILOT_UNINSTALL_);
    std::vector<vtx::UserLanguage> after = readUserLanguages();
    if ((bits & vtx::kCleanupKeyboardWasListed) && !ourSpecListed(after, spec)) bits |= vtx::kCleanupApiRemoved;
    vtx::LangLeftover left = vtx::languageLeftover(after, plan, spec);
    if (left.dropLanguage) {
        // Windows put its own keyboard under the language we are removing: ask Windows first.
        callInstall(widenAsciiStr(vtx::kWindowsVietnameseSpec), ILOT_UNINSTALL_);
        after = readUserLanguages();
        left = vtx::languageLeftover(after, plan, spec);
    }
    bool languageGone = plan.action == vtx::LangCleanup::RemoveLanguage && !plan.tag.empty();
    for (const vtx::UserLanguage& l : after)
        if (languageGone && vtx::sameSpec(l.tag, plan.tag)) languageGone = false;
    const std::wstring langKey = std::wstring(kUserProfileKey) + L"\\" + widenAsciiStr(left.tag);
    if (left.dropLanguage) {
        if (dropLanguageByHand(left.tag)) {
            bits |= vtx::kCleanupRegistryFixed;
            languageGone = true;
        }
    } else {
        if (left.dropOurInput) {
            for (const auto& v : readValues(HKEY_CURRENT_USER, langKey))
                if (vtx::sameSpec(asciiOf(v.first), spec) &&
                    RegDeleteKeyValueW(HKEY_CURRENT_USER, langKey.c_str(), v.first.c_str()) == ERROR_SUCCESS)
                    bits |= vtx::kCleanupRegistryFixed;
        }
        if (left.writeWindowsKeyboard) {
            const DWORD one = 1;
            if (RegSetKeyValueW(HKEY_CURRENT_USER, langKey.c_str(), widenAsciiStr(vtx::kWindowsVietnameseSpec).c_str(),
                                REG_DWORD, &one, sizeof one) == ERROR_SUCCESS)
                bits |= vtx::kCleanupRegistryFixed;
        }
    }
    const int ctf = dropCtfLeftovers(languageGone);
    // "Override for default input method" naming a keyboard that is gone.
    if (inputMethodOverride() == OverrideState::VietTelex &&
        RegDeleteKeyValueW(HKEY_CURRENT_USER, kUserProfileKey, L"InputMethodOverride") == ERROR_SUCCESS)
        bits |= vtx::kCleanupOverrideCleared;
    const std::vector<vtx::UserLanguage> end = readUserLanguages();
    if (ourSpecListed(end, spec)) bits |= vtx::kCleanupStillListed;
    if (languageGone) bits |= vtx::kCleanupLanguageRemoved;
    if (plan.action == vtx::LangCleanup::RestoreWindowsKeyboard && !(bits & vtx::kCleanupStillListed))
        bits |= vtx::kCleanupWindowsKeyboardKept;
    // Tell running programs the international settings changed (what Windows' own settings
    // page sends); not waited for.
    if (bits & vtx::kCleanupRegistryFixed)
        SendNotifyMessageW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, reinterpret_cast<LPARAM>(L"intl"));
    appLog("app", "uninstall, language list after: " + describeList(end, spec) + ", per-user CTF entries removed " +
                      std::to_string(ctf) + ", result bits " + std::to_string(bits));
    return bits;
}
bool removeLayoutOrTipForUser(const std::wstring& spec) { return !spec.empty() && callInstall(spec, ILOT_UNINSTALL_); }

bool runningAsSystem() {
    HANDLE tok = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return false;
    BYTE buf[256];
    DWORD len = 0;
    bool system = false;
    if (GetTokenInformation(tok, TokenUser, buf, sizeof buf, &len))
        system = IsWellKnownSid(reinterpret_cast<TOKEN_USER*>(buf)->User.Sid, WinLocalSystemSid) != FALSE;
    CloseHandle(tok);
    return system;
}

void setAutostart(bool on) {
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &k, nullptr) !=
        ERROR_SUCCESS)
        return;
    if (on) {
        std::wstring cmd = L"\"" + selfPath() + L"\" --background";
        RegSetValueExW(k, kRunValue, 0, REG_SZ, reinterpret_cast<const BYTE*>(cmd.c_str()),
                       static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteValueW(k, kRunValue);
    }
    RegCloseKey(k);
}

StartupState startupNow() {
    std::vector<unsigned char> mark;
    BYTE buf[32];
    DWORD sz = sizeof buf;
    if (RegGetValueW(HKEY_CURRENT_USER, kApprovedKey, kRunValue, RRF_RT_REG_BINARY, nullptr, buf, &sz) == ERROR_SUCCESS)
        mark.assign(buf, buf + sz);
    return startupState(portable::autostartPointsHere(autostartValue(), selfExePath()), mark);
}

bool setStartupByUser(bool on) {
    setAutostart(on);
    // No mark = on. (Off: the entry is gone from Windows' list, a mark left there says nothing.)
    if (on) RegDeleteKeyValueW(HKEY_CURRENT_USER, kApprovedKey, kRunValue);
    const bool ok = startsWithWindows(startupNow()) == on;
    appLog("app", std::string("start with Windows: ") + (on ? "on" : "off") + (ok ? "" : " (not taken)"));
    return ok;
}

std::wstring autostartValue() {
    wchar_t buf[1024] = {};
    DWORD sz = sizeof buf;
    if (RegGetValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, RRF_RT_REG_SZ, nullptr, buf, &sz) != ERROR_SUCCESS)
        return L"";
    return buf;
}

std::wstring selfExePath() { return selfPath(); }

// ---------------------------------------------------------------- app feel (core/app_feel.h)
// Thin glue. NOT exercised on a real Windows machine yet (host unit tests + cross-build
// only): ActivateProfile(TF_IPPMF_FORSESSION) and WM_INPUTLANGCHANGEREQUEST are the
// documented ways; whether every window follows the session switch at once still needs a
// check on Windows 10 and 11.
namespace {
bool guidFrom(const char* s, GUID& out) {
    wchar_t w[64] = {};
    for (int i = 0; s[i] && i < 63; ++i) w[i] = static_cast<wchar_t>(s[i]);
    return SUCCEEDED(CLSIDFromString(w, &out));
}

// `fn(mgr)` with the profile manager, COM initialised on this (UI) thread.
template <class Fn>
bool withProfileMgr(Fn fn) {
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ITfInputProcessorProfileMgr* mgr = nullptr;
    bool ok = false;
    if (SUCCEEDED(CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&mgr))) &&
        mgr) {
        ok = fn(mgr);
        mgr->Release();
    }
    if (SUCCEEDED(init)) CoUninitialize();
    return ok;
}
}  // namespace

bool vietTelexInUserList(bool& registered) {
    registered = false;
    GUID clsid, profile;
    if (!guidFrom(vtx::reg::kClsid, clsid) || !guidFrom(vtx::reg::kProfile, profile)) return false;
    bool enabled = false;
    withProfileMgr([&](ITfInputProcessorProfileMgr* mgr) {
        IEnumTfInputProcessorProfiles* en = nullptr;
        if (FAILED(mgr->EnumProfiles(static_cast<LANGID>(vtx::reg::kLangId), &en)) || !en) return false;
        TF_INPUTPROCESSORPROFILE pr;
        ULONG got = 0;
        while (en->Next(1, &pr, &got) == S_OK && got == 1) {
            if (pr.dwProfileType != TF_PROFILETYPE_INPUTPROCESSOR || !IsEqualGUID(pr.clsid, clsid) ||
                !IsEqualGUID(pr.guidProfile, profile))
                continue;
            registered = true;
            enabled = enabled || (pr.dwFlags & TF_IPP_FLAG_ENABLED) != 0;
        }
        en->Release();
        return true;
    });
    return enabled;
}

std::vector<unsigned> otherEnabledTextServiceLangs() {
    GUID clsid;
    std::vector<unsigned> out;
    if (!guidFrom(vtx::reg::kClsid, clsid)) return out;
    // The languages in the user's list (one per distinct LOWORD of the layouts): text
    // services of other languages are not selectable anyway.
    std::vector<unsigned> langs;
    for (uintptr_t hkl : keyboardLayouts()) {
        const unsigned lang = static_cast<unsigned>(hkl & 0xFFFF);
        bool seen = false;
        for (unsigned l : langs) seen = seen || l == lang;
        if (!seen) langs.push_back(lang);
    }
    withProfileMgr([&](ITfInputProcessorProfileMgr* mgr) {
        for (unsigned lang : langs) {
            IEnumTfInputProcessorProfiles* en = nullptr;
            if (FAILED(mgr->EnumProfiles(static_cast<LANGID>(lang), &en)) || !en) continue;
            TF_INPUTPROCESSORPROFILE pr;
            ULONG got = 0;
            while (en->Next(1, &pr, &got) == S_OK && got == 1)
                if (pr.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR && (pr.dwFlags & TF_IPP_FLAG_ENABLED) &&
                    !IsEqualGUID(pr.clsid, clsid))
                    out.push_back(pr.langid);
            en->Release();
        }
        return true;
    });
    return out;
}

bool selectVietTelexForSession() {
    GUID clsid, profile;
    if (!guidFrom(vtx::reg::kClsid, clsid) || !guidFrom(vtx::reg::kProfile, profile)) return false;
    return withProfileMgr([&](ITfInputProcessorProfileMgr* mgr) {
        return SUCCEEDED(mgr->ActivateProfile(TF_PROFILETYPE_INPUTPROCESSOR, static_cast<LANGID>(vtx::reg::kLangId),
                                              clsid, profile, nullptr, vtx::sessionSelectFlags()));
    });
}

bool activateLayoutForSession(uintptr_t hkl) {
    if (!hkl) return false;
    return withProfileMgr([&](ITfInputProcessorProfileMgr* mgr) {
        return SUCCEEDED(mgr->ActivateProfile(TF_PROFILETYPE_KEYBOARDLAYOUT, static_cast<LANGID>(hkl & 0xFFFF),
                                              GUID_NULL, GUID_NULL, reinterpret_cast<HKL>(hkl),
                                              vtx::sessionSelectFlags()));
    });
}

uintptr_t defaultInputHkl() {
    HKL hkl = nullptr;
    if (!SystemParametersInfoW(SPI_GETDEFAULTINPUTLANG, 0, &hkl, 0)) return 0;
    return reinterpret_cast<uintptr_t>(hkl);
}

std::vector<uintptr_t> keyboardLayouts() {
    HKL list[64];
    const int n = GetKeyboardLayoutList(64, list);
    std::vector<uintptr_t> out;
    for (int i = 0; i < n; ++i) out.push_back(reinterpret_cast<uintptr_t>(list[i]));
    return out;
}

bool requestInputLanguage(HWND window, uintptr_t hkl) {
    if (!window || !hkl) return false;
    const DWORD tid = GetWindowThreadProcessId(window, nullptr);
    GUITHREADINFO gi = {};
    gi.cbSize = sizeof gi;
    HWND target = (tid && GetGUIThreadInfo(tid, &gi) && gi.hwndFocus) ? gi.hwndFocus : window;
    return PostMessageW(target, WM_INPUTLANGCHANGEREQUEST, 0, static_cast<LPARAM>(hkl)) != FALSE;
}

}  // namespace vtx::app
