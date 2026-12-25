#include "schtasks_run.h"

#include <windows.h>

#include <vector>

#include "raise.h"

namespace vtx::app {

// schtasks.exe from System32, no window. Returns its exit code (-1 = could not start);
// `out` (optional) receives its standard output, bytes widened (task names are ASCII).
int runSchtasks(const std::wstring& args, std::wstring* out) {
    wchar_t sys[MAX_PATH];
    if (!GetSystemDirectoryW(sys, MAX_PATH)) return -1;
    std::wstring cmd = L"\"" + std::wstring(sys) + L"\\schtasks.exe\" " + args;
    SECURITY_ATTRIBUTES sa = {sizeof sa, nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    STARTUPINFOW si = {};
    si.cb = sizeof si;
    if (out && CreatePipe(&rd, &wr, &sa, 1 << 16)) {
        SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdOutput = wr;
        si.hStdError = wr;
    }
    PROCESS_INFORMATION pi = {};
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(0);
    const BOOL ok = CreateProcessW(nullptr, buf.data(), nullptr, nullptr, wr != nullptr, CREATE_NO_WINDOW, nullptr,
                                   sys, &si, &pi);
    if (wr) CloseHandle(wr);
    if (!ok) {
        if (rd) CloseHandle(rd);
        return -1;
    }
    if (rd) {
        char chunk[4096];
        DWORD n = 0;
        while (ReadFile(rd, chunk, sizeof chunk, &n, nullptr) && n > 0)
            for (DWORD i = 0; i < n; ++i) out->push_back(static_cast<unsigned char>(chunk[i]));
        CloseHandle(rd);
    }
    WaitForSingleObject(pi.hProcess, 20000);
    DWORD code = static_cast<DWORD>(-1);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return static_cast<int>(code);
}

std::wstring quotedTask(const std::wstring& name) { return L"/tn \"" + name + L"\""; }

void adminTaskRemoveAllUsers() {
    std::wstring csv;
    if (runSchtasks(L"/query /fo csv /nh", &csv) != 0) return;
    for (const std::wstring& name : adminTasksInCsv(csv)) runSchtasks(L"/delete " + quotedTask(name) + L" /f");
}

}  // namespace vtx::app
