#include "raise_win.h"

#include <sddl.h>
#include <shellapi.h>
#include <softpub.h>
#include <wintrust.h>

#include <vector>

#include "schtasks_run.h"
#include "settings_store.h"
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

std::wstring dirOf(const std::wstring& path) {
    const size_t i = path.find_last_of(L"\\/");
    return i == std::wstring::npos ? std::wstring() : path.substr(0, i);
}

std::wstring envVar(const wchar_t* name) {
    wchar_t buf[MAX_PATH];
    const DWORD n = GetEnvironmentVariableW(name, buf, MAX_PATH);
    return n > 0 && n < MAX_PATH ? std::wstring(buf, n) : std::wstring();
}

std::wstring variantPath() { return dirOf(selfExePath()) + L"\\" + kUiAccessExeName; }

// Authenticode with a chain to a trusted root: what Windows itself checks before it grants
// uiAccess. No revocation fetch (this runs when Settings is used; Windows has the last word).
bool signedAndTrusted(const std::wstring& path) {
    WINTRUST_FILE_INFO fi = {};
    fi.cbStruct = sizeof fi;
    fi.pcwszFilePath = path.c_str();
    WINTRUST_DATA wd = {};
    wd.cbStruct = sizeof wd;
    wd.dwUIChoice = WTD_UI_NONE;
    wd.fdwRevocationChecks = WTD_REVOKE_NONE;
    wd.dwUnionChoice = WTD_CHOICE_FILE;
    wd.pFile = &fi;
    wd.dwStateAction = WTD_STATEACTION_VERIFY;
    wd.dwProvFlags = WTD_CACHE_ONLY_URL_RETRIEVAL;
    GUID action = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    const LONG st = WinVerifyTrust(static_cast<HWND>(INVALID_HANDLE_VALUE), &action, &wd);
    wd.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust(static_cast<HWND>(INVALID_HANDLE_VALUE), &action, &wd);
    return st == ERROR_SUCCESS;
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

bool processHasUiAccess() {
    DWORD v = 0;
    return tokenValue(TokenUIAccess, v) && v != 0;
}

RaiseState raiseStateNow(const Settings& s, bool raisedArg, bool appRunning, bool oneShot) {
    RaiseState r;
    r.mode = raiseMode(s);
    r.raisedArg = raisedArg;
    r.appRunning = appRunning;
    r.oneShot = oneShot;
    r.portable = portableMode();
    if (r.mode != RaiseMode::Off) {  // off: the token is never even read
        r.elevated = processElevated();
        r.hasUiAccess = processHasUiAccess();
    }
    return r;
}

UiAccessBlock uiAccessBlockNow() {
    const std::wstring exe = variantPath();
    const bool exists = GetFileAttributesW(exe.c_str()) != INVALID_FILE_ATTRIBUTES;
    const bool secure = inSecureLocation(dirOf(exe), envVar(L"ProgramW6432").empty() ? envVar(L"ProgramFiles")
                                                                                       : envVar(L"ProgramW6432"),
                                         envVar(L"ProgramFiles(x86)"), envVar(L"SystemRoot"));
    return uiAccessAvailability(portableMode(), exists, secure, exists && secure && signedAndTrusted(exe));
}

AdminBlock adminBlockNow() {
    TOKEN_ELEVATION_TYPE t = TokenElevationTypeDefault;
    const bool ok = tokenValue(TokenElevationType, t);
    return adminAvailability(ok ? static_cast<int>(t) : 0, processElevated());
}

bool startUiAccessVariant(const std::wstring& args, DWORD& err) {
    const std::wstring exe = variantPath();
    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof sei;
    sei.fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    sei.lpVerb = L"open";
    sei.lpFile = exe.c_str();
    sei.lpParameters = args.c_str();
    sei.nShow = SW_SHOWNORMAL;
    if (ShellExecuteExW(&sei)) return true;
    err = GetLastError();
    return false;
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
    static const bool raised = processRaised();  // one token read, at the first link opened
    if (raised) ShellExecuteW(owner, L"open", L"explorer.exe", target, nullptr, SW_SHOWNORMAL);
    else ShellExecuteW(owner, L"open", target, nullptr, nullptr, SW_SHOWNORMAL);
}

}  // namespace vtx::app
