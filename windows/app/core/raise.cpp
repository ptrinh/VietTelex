#include "raise.h"

#include <cwctype>

namespace vtx::app {

void setRaiseSwitch(Settings& s, bool Settings::*field, bool on) {
    if (!isRaiseSwitch(field)) return;
    s.*field = on;
    if (!on) return;
    if (field == &Settings::uiAccessMode) s.adminAtStartup = false;
    else s.uiAccessMode = false;
}

RaiseStart planRaiseStart(const RaiseState& s) {
    if (s.mode == RaiseMode::Off || s.raisedArg || s.appRunning || s.oneShot) return RaiseStart::Stay;
    if (s.elevated) return RaiseStart::Stay;  // already above what either mode gives
    if (s.mode == RaiseMode::Admin) return RaiseStart::RunAdminTask;
    if (s.portable || s.hasUiAccess) return RaiseStart::Stay;
    return RaiseStart::RelaunchUiAccess;
}

RaiseFailure raiseOutcome(const RaiseState& s) {
    if (!s.raisedArg || s.elevated) return RaiseFailure::None;
    if (s.mode == RaiseMode::Admin) return RaiseFailure::NotElevated;
    if (s.mode == RaiseMode::UiAccess && !s.hasUiAccess) return RaiseFailure::UiAccessNotGranted;
    return RaiseFailure::None;
}

UiAccessBlock uiAccessAvailability(bool portable, bool variantExists, bool secureLocation, bool signedTrusted) {
    if (portable) return UiAccessBlock::Portable;
    if (!variantExists) return UiAccessBlock::NoVariant;
    if (!secureLocation) return UiAccessBlock::NotSecureLocation;
    if (!signedTrusted) return UiAccessBlock::NotSigned;
    return UiAccessBlock::None;
}

namespace {
std::wstring folded(std::wstring s) {
    for (wchar_t& c : s) {
        if (c == L'/') c = L'\\';
        c = static_cast<wchar_t>(std::towlower(c));
    }
    while (!s.empty() && s.back() == L'\\') s.pop_back();
    return s;
}
bool under(const std::wstring& dir, const std::wstring& root) {
    if (root.empty() || dir.size() < root.size() || dir.compare(0, root.size(), root) != 0) return false;
    return dir.size() == root.size() || dir[root.size()] == L'\\';
}
void xmlEscape(std::wstring& out, const std::wstring& s) {
    for (wchar_t c : s) {
        switch (c) {
            case L'&': out += L"&amp;"; break;
            case L'<': out += L"&lt;"; break;
            case L'>': out += L"&gt;"; break;
            case L'"': out += L"&quot;"; break;
            default: out.push_back(c);
        }
    }
}
}  // namespace

std::wstring plainExePath(const std::wstring& runningExe) {
    const size_t slash = runningExe.find_last_of(L"\\/");
    const size_t at = slash == std::wstring::npos ? 0 : slash + 1;
    const std::wstring variant = kUiAccessExeName;
    if (runningExe.size() - at != variant.size()) return runningExe;
    for (size_t i = 0; i < variant.size(); ++i)
        if (towlower(runningExe[at + i]) != towlower(variant[i])) return runningExe;
    return runningExe.substr(0, at) + L"VietTelex.exe";
}

bool inSecureLocation(const std::wstring& dir, const std::wstring& programFiles, const std::wstring& programFilesX86,
                      const std::wstring& winDir) {
    const std::wstring d = folded(dir);
    return under(d, folded(programFiles)) || under(d, folded(programFilesX86)) || under(d, folded(winDir));
}

AdminBlock adminAvailability(int elevationType, bool elevated) {
    return (elevated || elevationType == 2 || elevationType == 3) ? AdminBlock::None : AdminBlock::NotAdministrator;
}

std::wstring adminTaskName(const std::wstring& userSid) { return std::wstring(kAdminTaskPrefix) + userSid + L")"; }

bool isAdminTaskName(const std::wstring& name) {
    const std::wstring prefix = kAdminTaskPrefix;
    // "…(S-1-5-21-…)": the SID alphabet only, so nothing odd ever reaches a command line.
    if (name.size() <= prefix.size() + 1 || name.compare(0, prefix.size(), prefix) != 0 || name.back() != L')')
        return false;
    for (size_t i = prefix.size(); i + 1 < name.size(); ++i) {
        const wchar_t c = name[i];
        if (!(c == L'S' || c == L'-' || (c >= L'0' && c <= L'9'))) return false;
    }
    return true;
}

std::wstring adminTaskXml(const std::wstring& exePath, const std::wstring& userSid, const std::wstring& endBoundary) {
    std::wstring x =
        L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>\r\n"
        L"<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">\r\n"
        L"  <RegistrationInfo><Description>VietTelex: start with administrator rights (Settings, Apps). "
        L"Removed when the switch is turned off or VietTelex is uninstalled.</Description></RegistrationInfo>\r\n"
        L"  <Triggers><TimeTrigger><StartBoundary>2000-01-01T00:00:00</StartBoundary><EndBoundary>";
    xmlEscape(x, endBoundary);
    x += L"</EndBoundary><Enabled>true</Enabled></TimeTrigger></Triggers>\r\n"
         L"  <Principals><Principal id=\"Author\"><UserId>";
    xmlEscape(x, userSid);
    x += L"</UserId><LogonType>InteractiveToken</LogonType><RunLevel>HighestAvailable</RunLevel></Principal>"
         L"</Principals>\r\n"
         L"  <Settings><MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>"
         L"<DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>"
         L"<StopIfGoingOnBatteries>false</StopIfGoingOnBatteries><AllowHardTerminate>true</AllowHardTerminate>"
         L"<StartWhenAvailable>false</StartWhenAvailable><AllowStartOnDemand>true</AllowStartOnDemand>"
         L"<Enabled>true</Enabled><Hidden>false</Hidden><ExecutionTimeLimit>PT0S</ExecutionTimeLimit>"
         L"<DeleteExpiredTaskAfter>PT0S</DeleteExpiredTaskAfter><Priority>5</Priority></Settings>\r\n"
         L"  <Actions Context=\"Author\"><Exec><Command>";
    xmlEscape(x, exePath);
    x += L"</Command><Arguments>--background --raised</Arguments></Exec></Actions>\r\n</Task>\r\n";
    return x;
}

std::vector<std::wstring> adminTasksInCsv(const std::wstring& csv) {
    std::vector<std::wstring> names;
    size_t pos = 0;
    while (pos < csv.size()) {
        size_t eol = csv.find(L'\n', pos);
        if (eol == std::wstring::npos) eol = csv.size();
        std::wstring line = csv.substr(pos, eol - pos);
        pos = eol + 1;
        // First field: "\Name" (quoted) — the task path.
        size_t a = line.find_first_not_of(L" \t\r\"");
        if (a == std::wstring::npos) continue;
        size_t b = line.find_first_of(L"\",\r", a);
        std::wstring name = line.substr(a, b == std::wstring::npos ? std::wstring::npos : b - a);
        if (!name.empty() && name[0] == L'\\') name.erase(0, 1);
        if (!isAdminTaskName(name)) continue;
        bool seen = false;
        for (const std::wstring& n : names) seen = seen || n == name;
        if (!seen) names.push_back(name);
    }
    return names;
}

}  // namespace vtx::app
