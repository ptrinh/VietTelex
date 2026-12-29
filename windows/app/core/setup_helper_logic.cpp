#include "setup_helper_logic.h"

#include "update_check.h"

namespace vtx {

namespace {
size_t lstrlenW_(const wchar_t* s) {
    size_t n = 0;
    while (s[n]) ++n;
    return n;
}
std::wstring lower(std::wstring s) {
    for (wchar_t& c : s)
        if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
    return s;
}
std::wstring baseName(const std::wstring& p) {
    size_t s = p.find_last_of(L"\\/");
    return s == std::wstring::npos ? p : p.substr(s + 1);
}
bool endsWith(const std::wstring& s, const std::wstring& suf) {
    return s.size() >= suf.size() && s.compare(s.size() - suf.size(), suf.size(), suf) == 0;
}
bool versionTail(const std::wstring& t) {  // "" or "_1_0_6" (digits and underscores)
    if (t.empty()) return true;
    if (t[0] != L'_') return false;
    for (wchar_t c : t)
        if (!(c == L'_' || (c >= L'0' && c <= L'9'))) return false;
    return t.size() > 1;
}
}  // namespace

bool isAppImage(const std::wstring& p) { return lower(baseName(p)) == L"viettelex.exe"; }

bool isTipDllName(const std::wstring& fileName) {
    const std::wstring n = lower(baseName(fileName));
    if (!endsWith(n, L".dll")) return false;
    std::wstring stem = n.substr(0, n.size() - 4);
    const std::wstring pre = L"viettelextip";
    if (stem.compare(0, pre.size(), pre) != 0) return false;
    stem = stem.substr(pre.size());
    for (const wchar_t* arch : {L"_arm64", L"_x64"}) {
        const std::wstring a = arch;
        if (stem.compare(0, a.size(), a) == 0) return versionTail(stem.substr(a.size()));
    }
    return versionTail(stem);
}

bool isReleasedLeftover(const std::wstring& fileName) {
    const std::wstring n = lower(baseName(fileName));
    return endsWith(n, L".old") && n.find(L"viettelextip") == 0;
}

std::wstring releaseName(const std::wstring& fileName, unsigned long long stamp) {
    return fileName + L"." + std::to_wstring(stamp) + L".old";
}

std::wstring parkedName(const std::wstring& fileName, unsigned tag, unsigned long long stamp) {
    return fileName + L"." + std::to_wstring(tag) + L"." + std::to_wstring(stamp) + L".old";
}

bool sameVolumeRoot(const std::wstring& a, const std::wstring& b) {
    std::wstring x = lower(a), y = lower(b);
    while (!x.empty() && (x.back() == L'\\' || x.back() == L'/')) x.pop_back();
    while (!y.empty() && (y.back() == L'\\' || y.back() == L'/')) y.pop_back();
    return !x.empty() && x == y;
}

bool isInstalledAppImage(const std::wstring& imagePath, const std::vector<std::wstring>& installDirs) {
    if (!isAppImage(imagePath)) return false;
    const size_t s = imagePath.find_last_of(L"\\/");
    if (s == std::wstring::npos) return false;
    const std::wstring dir = lower(imagePath.substr(0, s));
    for (std::wstring d : installDirs) {
        d = lower(d);
        while (!d.empty() && (d.back() == L'\\' || d.back() == L'/')) d.pop_back();
        if (!d.empty() && d == dir) return true;
    }
    return false;
}

std::string versionSuffix(const std::string& v) {
    std::string out = "_";
    for (char c : v) out.push_back(c == '.' ? '_' : c);
    return out;
}

std::string tipDllVersion(const std::wstring& fileName) {
    if (!isTipDllName(fileName)) return std::string();
    std::wstring n = lower(baseName(fileName));
    n = n.substr(0, n.size() - 4).substr(12);  // strip "viettelextip" and ".dll"
    for (const wchar_t* arch : {L"_arm64", L"_x64"})
        if (n.compare(0, lstrlenW_(arch), arch) == 0) n = n.substr(lstrlenW_(arch));
    if (n.empty()) return "0";
    std::string v;
    for (size_t i = 1; i < n.size(); ++i) v.push_back(n[i] == L'_' ? '.' : static_cast<char>(n[i]));
    return v;
}

bool shouldRelease(const std::wstring& fileName, const std::string& maxVersion) {
    const std::string v = tipDllVersion(fileName);
    if (v.empty()) return false;
    return maxVersion.empty() || !isNewer(v, maxVersion);
}

HelperArgs parseHelperArgs(const std::vector<std::wstring>& argv) {
    HelperArgs a;
    for (size_t i = 0; i < argv.size(); ++i) {
        if (argv[i] == L"--quit-app") a.quitApp = true;
        else if (argv[i].compare(0, 9, L"--remove=") == 0) a.uninstall = lower(argv[i].substr(9)) == L"all";
        else if (argv[i] == L"--max-version" && i + 1 < argv.size()) {
            for (wchar_t c : argv[++i]) a.maxVersion.push_back(static_cast<char>(c));
        }
        else if (argv[i] == L"--release-tip") {
            a.releaseTip = true;
            while (i + 1 < argv.size() && argv[i + 1].compare(0, 2, L"--") != 0) {
                std::wstring d = argv[++i];
                // MSI passes "[INSTALLFOLDER]." -> "C:\dir\." ; tolerate "C:\dir\" and a stray quote.
                if (d.size() >= 2 && d.compare(d.size() - 2, 2, L"\\.") == 0) d.erase(d.size() - 2);
                while (!d.empty() && (d.back() == L'\\' || d.back() == L'"')) d.pop_back();
                if (!d.empty()) a.dirs.push_back(d);
            }
        }
    }
    return a;
}

}  // namespace vtx

#include "update_check.h"

namespace vtx {

std::wstring mainWindowTitle(const std::string& version) {
    std::wstring t = L"VietTelex ";
    for (char c : version) t.push_back(static_cast<wchar_t>(c));
    return t;
}

Handoff decideHandoff(const std::wstring& runningTitle, const std::string& ourVersion) {
    const std::wstring pre = L"VietTelex ";
    if (runningTitle.compare(0, pre.size(), pre) != 0) return Handoff::ReplaceRunning;  // <= 1.0.5
    std::string running;
    for (size_t i = pre.size(); i < runningTitle.size(); ++i) {
        wchar_t c = runningTitle[i];
        if (!((c >= L'0' && c <= L'9') || c == L'.')) return Handoff::ReplaceRunning;
        running.push_back(static_cast<char>(c));
    }
    if (running.empty()) return Handoff::ReplaceRunning;
    return isNewer(ourVersion, running) ? Handoff::ReplaceRunning : Handoff::PassToRunning;
}

}  // namespace vtx

namespace vtx {

std::wstring watcherArgs(unsigned long pid, bool uninstall) {
    return L"--wait-install " + std::to_wstring(pid) + (uninstall ? L" --uninstall" : L"");
}

bool parseWatcherUninstallArg(const std::vector<std::wstring>& argv) {
    for (const std::wstring& a : argv)
        if (a == L"--uninstall") return true;
    return false;
}

std::wstring msiexecPath(const std::wstring& systemDir) {
    if (systemDir.empty()) return {};
    const bool sep = systemDir.back() == L'\\' || systemDir.back() == L'/';
    return systemDir + (sep ? L"" : L"\\") + L"msiexec.exe";
}

bool parseWaitInstallArg(const std::vector<std::wstring>& argv, unsigned long& pid) {
    for (size_t i = 0; i + 1 < argv.size(); ++i) {
        if (argv[i] != L"--wait-install") continue;
        const std::wstring& n = argv[i + 1];
        if (n.empty() || n.size() > 10) return false;
        unsigned long long v = 0;
        for (wchar_t c : n) {
            if (c < L'0' || c > L'9') return false;
            v = v * 10 + static_cast<unsigned>(c - L'0');
        }
        if (v == 0 || v > 0xFFFFFFFFull) return false;
        pid = static_cast<unsigned long>(v);
        return true;
    }
    return false;
}

bool marksRestartAfterInstall(int closed, bool uninstall) { return closed > 0 && !uninstall; }

InstallRunArgs parseInstallRunArgs(const std::vector<std::wstring>& argv) {
    InstallRunArgs r;
    for (const std::wstring& a : argv) {
        if (a.compare(0, 5, L"--ui=") == 0) {
            int v = 0;
            bool digits = a.size() > 5;
            for (size_t i = 5; i < a.size(); ++i) {
                if (a[i] < L'0' || a[i] > L'9' || v > 1000) {
                    digits = false;
                    break;
                }
                v = v * 10 + static_cast<int>(a[i] - L'0');
            }
            r.uiLevel = digits ? v : -1;
        } else if (a.compare(0, 12, L"--reinstall=") == 0) {
            r.reinstall = a.size() > 12;
        }
    }
    return r;
}

bool launchAppRuns(const InstallRunArgs& run) { return run.uiLevel >= 4 && !run.reinstall; }

bool startsAppAfterInstall(bool restartMarked, const InstallRunArgs& run, bool activeSetup) {
    return restartMarked && !activeSetup && !launchAppRuns(run);
}

bool msiexecSucceeded(unsigned long code) { return code == 0 || code == 3010 || code == 1641; }

AfterInstall afterInstallAction(bool exitKnown, unsigned long exitCode, bool appAlreadyRunning,
                                bool installedExeExists) {
    if (exitKnown && msiexecSucceeded(exitCode)) return AfterInstall::Nothing;  // LaunchApp did it
    if (appAlreadyRunning || !installedExeExists) return AfterInstall::Nothing;
    return AfterInstall::LaunchInstalled;
}

std::wstring updateLogName(const std::string& version) {
    std::wstring n = L"update-";
    for (char c : version) n.push_back(static_cast<wchar_t>(c));
    return n + L".log";
}

}  // namespace vtx

namespace vtx {

bool hookNeedsElevationWarning(bool hookMode, bool fgIntegrityKnown, unsigned long fgIntegrity,
                               unsigned long ourIntegrity, bool alreadyWarned) {
    if (!hookMode || alreadyWarned) return false;
    return !fgIntegrityKnown || fgIntegrity > ourIntegrity;
}

}  // namespace vtx
