#include "raise_win.h"

#include <sddl.h>
#include <shellapi.h>
#include <wtsapi32.h>

#include <vector>

#include "schtasks_run.h"
#include "tip_control.h"

namespace vtx::app {

namespace {

template <class T>
bool tokenValue(TOKEN_INFORMATION_CLASS cls, T& out) {
    HANDLE tok = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return false;
    DWORD len = 0;
    const bool ok = GetTokenInformation(tok, cls, &out, sizeof out, &len) != 0;
    CloseHandle(tok);
    return ok;
}

std::wstring userSid() {
    HANDLE tok = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return {};
    BYTE buf[256];
    DWORD len = 0;
    std::wstring sid;
    if (GetTokenInformation(tok, TokenUser, buf, sizeof buf, &len)) {
        wchar_t* s = nullptr;
        if (ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(buf)->User.Sid, &s) && s) {
            sid = s;
            LocalFree(s);
        }
    }
    CloseHandle(tok);
    return sid;
}

std::wstring expiryIso() {
    SYSTEMTIME st;
    GetLocalTime(&st);
    FILETIME ft;
    SystemTimeToFileTime(&st, &ft);
    ULARGE_INTEGER u;
    u.LowPart = ft.dwLowDateTime;
    u.HighPart = ft.dwHighDateTime;
    u.QuadPart += static_cast<ULONGLONG>(kAdminTaskLifeDays) * 24ULL * 3600ULL * 10000000ULL;
    ft.dwLowDateTime = u.LowPart;
    ft.dwHighDateTime = u.HighPart;
    FileTimeToSystemTime(&ft, &st);
    wchar_t b[32];
    wsprintfW(b, L"%04d-%02d-%02dT%02d:%02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return b;
}

}  // namespace

bool processElevated() {
    TOKEN_ELEVATION e = {};
    return tokenValue(TokenElevation, e) && e.TokenIsElevated != 0;
}

RaiseState raiseStateNow(bool on, bool raisedArg, bool appRunning, bool oneShot) {
    RaiseState r;
    r.on = on;
    r.raisedArg = raisedArg;
    r.appRunning = appRunning;
    r.oneShot = oneShot;
    if (on) r.elevated = processElevated();  // off: the token is never even read
    return r;
}

AdminBlock adminBlockNow() {
    TOKEN_ELEVATION_TYPE t = TokenElevationTypeDefault;
    const bool ok = tokenValue(TokenElevationType, t);
    return adminAvailability(ok ? static_cast<int>(t) : 0, processElevated());
}

bool adminTaskRun(DWORD& err) {
    const std::wstring sid = userSid();
    if (sid.empty()) {
        err = ERROR_NO_TOKEN;
        return false;
    }
    const int code = runSchtasks(L"/run " + quotedTask(adminTaskName(sid)));
    if (code == 0) return true;
    err = code < 0 ? GetLastError() : ERROR_FILE_NOT_FOUND;  // schtasks: 1 = no such task / refused
    return false;
}

bool adminTaskExists() {
    const std::wstring sid = userSid();
    return !sid.empty() && runSchtasks(L"/query " + quotedTask(adminTaskName(sid))) == 0;
}

bool adminTaskInstall() {
    const std::wstring sid = userSid();
    if (sid.empty()) return false;
    wchar_t tmp[MAX_PATH], file[MAX_PATH];
    if (!GetTempPathW(MAX_PATH, tmp) || !GetTempFileNameW(tmp, L"vtx", 0, file)) return false;
    const std::wstring xml = adminTaskXml(selfExePath(), sid, expiryIso());
    bool written = false;
    HANDLE h = CreateFileW(file, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        const wchar_t bom = 0xFEFF;
        DWORD n = 0;
        written = WriteFile(h, &bom, sizeof bom, &n, nullptr) &&
                  WriteFile(h, xml.data(), static_cast<DWORD>(xml.size() * sizeof(wchar_t)), &n, nullptr);
        CloseHandle(h);
    }
    const bool ok = written && runSchtasks(L"/create " + quotedTask(adminTaskName(sid)) + L" /xml \"" + file +
                                           L"\" /f") == 0;
    DeleteFileW(file);
    return ok;
}

bool adminTaskRemove() {
    const std::wstring sid = userSid();
    if (sid.empty()) return false;
    const std::wstring name = adminTaskName(sid);
    if (runSchtasks(L"/query " + quotedTask(name)) != 0) return true;  // nothing to remove
    return runSchtasks(L"/delete " + quotedTask(name) + L" /f") == 0;
}

bool runSelfElevated(HWND owner, const wchar_t* params) {
    const std::wstring exe = selfExePath();
    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof sei;
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    sei.hwnd = owner;
    sei.lpVerb = L"runas";
    sei.lpFile = exe.c_str();
    sei.lpParameters = params;
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei) || !sei.hProcess) return false;  // UAC declined
    WaitForSingleObject(sei.hProcess, 60000);
    DWORD code = 1;
    GetExitCodeProcess(sei.hProcess, &code);
    CloseHandle(sei.hProcess);
    return code == 0;
}

namespace {
const wchar_t kRaisedSignal[] = L"Local\\VietTelex.Raised";
}

HANDLE raisedSignalCreate() {
    HANDLE ev = CreateEventW(nullptr, TRUE, FALSE, kRaisedSignal);
    if (ev) ResetEvent(ev);  // an older one somebody still holds: start unsignalled
    return ev;
}

bool raisedSignalWait(HANDLE signal, DWORD ms) {
    if (!signal) return false;
    const bool up = WaitForSingleObject(signal, ms) == WAIT_OBJECT_0;
    CloseHandle(signal);
    return up;
}

void raisedSignalSet() {
    if (HANDLE ev = OpenEventW(EVENT_MODIFY_STATE, FALSE, kRaisedSignal)) {
        SetEvent(ev);
        CloseHandle(ev);
    }
}

namespace {
// "DOMAIN\\user" signed in to a session; empty when it cannot be read or nobody is.
std::wstring sessionAccount(DWORD session) {
    std::wstring out;
    for (WTS_INFO_CLASS what : {WTSDomainName, WTSUserName}) {
        wchar_t* text = nullptr;
        DWORD bytes = 0;
        if (!WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, session, what, &text, &bytes) || !text) return {};
        const std::wstring part = text;
        WTSFreeMemory(text);
        if (what == WTSUserName && part.empty()) return {};
        out += part;
        if (what == WTSDomainName) out += L'\\';
    }
    CharLowerBuffW(out.data(), static_cast<DWORD>(out.size()));
    return out;
}
}  // namespace

bool appInOtherSession() {
    HANDLE tok = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return false;
    BYTE buf[256];
    DWORD len = 0;
    const bool haveSid = GetTokenInformation(tok, TokenUser, buf, sizeof buf, &len) != 0;
    CloseHandle(tok);
    DWORD mine = 0;
    if (!haveSid || !ProcessIdToSessionId(GetCurrentProcessId(), &mine)) return false;
    PSID me = reinterpret_cast<TOKEN_USER*>(buf)->User.Sid;
    const std::wstring path = selfExePath();
    const size_t slash = path.find_last_of(L"\\/");
    const std::wstring exe = slash == std::wstring::npos ? path : path.substr(slash + 1);
    WTS_PROCESS_INFOW* list = nullptr;
    DWORD count = 0;
    if (!WTSEnumerateProcessesW(WTS_CURRENT_SERVER_HANDLE, 0, 1, &list, &count) || !list) return false;
    std::vector<SessionProc> procs;
    std::wstring myAccount;  // read once, and only when an unreadable VietTelex is listed
    for (DWORD i = 0; i < count; ++i) {
        if (!list[i].pProcessName || list[i].SessionId == mine) continue;  // only other sessions matter
        SessionProc p;
        p.exe = list[i].pProcessName;
        p.session = list[i].SessionId;
        const bool sidKnown = list[i].pUserSid != nullptr;
        bool sessionMine = false;
        if (!sidKnown && procNamed(p.exe, exe)) {
            // An ELEVATED instance's owner is not readable from a normal process (seen live:
            // exactly the case this is for went undetected). Its session's account is.
            if (myAccount.empty()) myAccount = sessionAccount(mine);
            sessionMine = !myAccount.empty() && sessionAccount(p.session) == myAccount;
        }
        p.sameUser = procOfSameUser(sidKnown, sidKnown && EqualSid(list[i].pUserSid, me) != 0, sessionMine);
        procs.push_back(p);
    }
    WTSFreeMemory(list);
    return runsInOtherSession(procs, exe, mine);
}

namespace {
const wchar_t kRaisedFromSettings[] = L"Local\\VietTelex.RaisedFromSettings";
}

void raisedFromSettingsMark() {
    static HANDLE mark = nullptr;  // held until this process exits; one, however often it is tried
    if (!mark) mark = CreateEventW(nullptr, TRUE, FALSE, kRaisedFromSettings);
}

bool raisedFromSettingsMarked() {
    HANDLE ev = OpenEventW(SYNCHRONIZE, FALSE, kRaisedFromSettings);
    if (!ev) return false;
    CloseHandle(ev);
    return true;
}

std::wstring systemErrorText(DWORD err) {
    wchar_t* msg = nullptr;
    const DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                                       FORMAT_MESSAGE_IGNORE_INSERTS,
                                   nullptr, err, 0, reinterpret_cast<wchar_t*>(&msg), 0, nullptr);
    std::wstring s = n && msg ? std::wstring(msg, n) : std::wstring();
    if (msg) LocalFree(msg);
    while (!s.empty() && (s.back() == L'\r' || s.back() == L'\n' || s.back() == L' ')) s.pop_back();
    wchar_t code[24];
    wsprintfW(code, L" (%lu)", err);
    return s + code;
}

void shellOpenForUser(HWND owner, const wchar_t* target) {
    static const bool raised = processElevated();  // one token read, at the first link opened
    if (raised) ShellExecuteW(owner, L"open", L"explorer.exe", target, nullptr, SW_SHOWNORMAL);
    else ShellExecuteW(owner, L"open", target, nullptr, nullptr, SW_SHOWNORMAL);
}

}  // namespace vtx::app
