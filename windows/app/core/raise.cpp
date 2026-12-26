#include "raise.h"

namespace vtx::app {

bool raiseRunsTask(const RaiseState& s) {
    return s.on && !s.raisedArg && !s.appRunning && !s.oneShot && !s.elevated;
}

bool raiseNotElevated(const RaiseState& s) { return s.on && s.raisedArg && !s.elevated; }

RaiseGap raiseGap(bool on, bool elevated, bool otherSession) {
    if (!on || elevated) return RaiseGap::None;
    return otherSession ? RaiseGap::OtherSession : RaiseGap::Unknown;
}

bool procNamed(const std::wstring& a, const std::wstring& b) {
    auto lower = [](wchar_t c) { return c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + 32) : c; };
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (lower(a[i]) != lower(b[i])) return false;
    return true;
}

bool procOfSameUser(bool sidKnown, bool sidEqual, bool sessionAccountIsMine) {
    return sidKnown ? sidEqual : sessionAccountIsMine;
}

bool runsInOtherSession(const std::vector<SessionProc>& procs, const std::wstring& exe, unsigned long mine) {
    for (const SessionProc& p : procs)
        if (p.sameUser && p.session != mine && procNamed(p.exe, exe)) return true;
    return false;
}

RaiseOffNote raiseOffNote(bool elevated, bool otherSession) {
    if (elevated) return RaiseOffNote::NextStart;
    return otherSession ? RaiseOffNote::PlainOtherSession : RaiseOffNote::Plain;
}

bool raiseReopensSettings(bool raisedArg, bool markedBySettings) { return raisedArg && markedBySettings; }

std::wstring balloonText(const std::wstring& text, const std::wstring& exe) {
    if (exe.empty()) return text;
    std::wstring name = exe;
    if (name.size() > kBalloonExeChars) name = name.substr(0, kBalloonExeChars - 1) + L"\u2026";
    return text + L" (" + name + L")";
}

namespace {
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
        L"  <RegistrationInfo><Description>VietTelex: start with administrator rights (Settings, General). "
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
