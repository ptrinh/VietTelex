#include "foreground.h"

#include <imm.h>

#include <atomic>
#include <vector>

#include "app_language.h"
#include "app_policy.h"
#include "debug_file.h"
#include "direct_policy.h"
#include "game_ipc.h"
#include "hook_mode.h"
#include "input_switch.h"
#include "log_queue.h"
#include "portable.h"
#include "settings_store.h"
#include "text_tool_ipc.h"

namespace vtx::app {

namespace {
constexpr wchar_t kRegAppLang[] = L"Software\\VietTelex\\AppLanguage";
constexpr unsigned kViVN = 0x042A;
std::atomic<bool> g_logging{false};
std::atomic<bool> g_portableDefaultVi{true};  // portable: !Settings::startEnglish
// Hook typing (core/hook_mode.h). The measurement is taken once; the two atomics are read by
// the hook thread at every word start.
bool g_stackMeasured = false;  // UI thread
InputStack g_stack;            // UI thread
HookTyping g_hookSetting = HookTyping::Auto;  // UI thread
std::atomic<bool> g_servicesUsable{true};
std::atomic<bool> g_hookTyping{false};

// Three reads, no side effect: the window is never shown (its thread gets a default IME
// window with its first top-level window wherever input methods are on).
InputStack measureInputStack() {
    InputStack s;
    USEROBJECTFLAGS flags = {};
    DWORD n = 0;
    if (GetUserObjectInformationW(GetProcessWindowStation(), UOI_FLAGS, &flags, sizeof flags, &n))
        s.interactive = (flags.dwFlags & WSF_VISIBLE) != 0;
    s.immEnabled = GetSystemMetrics(SM_IMMENABLED) != 0;
    if (HWND w = CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPED, 0, 0, 0, 0, nullptr, nullptr,
                                 GetModuleHandleW(nullptr), nullptr)) {
        s.imeWindow = ImmGetDefaultIMEWnd(w) != nullptr;
        DestroyWindow(w);
    }
    return s;
}
}  // namespace

bool applyHookTyping(const std::string& setting) {
    if (!g_stackMeasured) {
        g_stack = measureInputStack();
        g_stackMeasured = true;
        g_servicesUsable.store(textServicesUsable(g_stack));
    }
    g_hookSetting = parseHookTyping(setting);
    const bool on = hookTypesEverywhere(portableMode(), g_hookSetting, g_servicesUsable.load());
    return g_hookTyping.exchange(on) != on;
}

bool hookTyping() { return g_hookTyping.load(std::memory_order_relaxed); }

unsigned fgYieldLangId(const FgApp& app) {
    return yieldLangId(g_servicesUsable.load(std::memory_order_relaxed), fgLangId(app));
}

std::string inputModeLine() { return describeInputMode(portableMode(), g_hookSetting, g_stack); }

std::string narrowAscii(const std::wstring& w) {
    std::string s;
    for (wchar_t c : w) {
        if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
        s.push_back(c < 0x80 ? static_cast<char>(c) : '_');
    }
    return s;
}

FgApp describeWindow(HWND hwnd) {
    FgApp a;
    if (!hwnd) return a;
    a.tid = GetWindowThreadProcessId(hwnd, &a.pid);
    wchar_t cls[128] = {};
    GetClassNameW(hwnd, cls, 128);
    for (const wchar_t* p = cls; *p; ++p) a.windowClass.push_back(*p < 0x80 ? static_cast<char>(*p) : '_');
    std::wstring exe;
    if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, a.pid)) {
        wchar_t buf[MAX_PATH];
        DWORD n = MAX_PATH;
        if (QueryFullProcessImageNameW(p, 0, buf, &n)) {
            exe.assign(buf, n);
            exe = exe.substr(exe.find_last_of(L"\\/") + 1);
        }
        CloseHandle(p);
    }
    a.console = isConsoleWindowClass(a.windowClass);
    const std::string id = hostIdentity(a.windowClass, narrowAscii(exe));
    a.identity.assign(id.begin(), id.end());
    return a;
}

int fgTipProp(HWND fg) {
    HWND root = fg ? GetAncestor(fg, GA_ROOT) : nullptr;
    return root ? static_cast<int>(reinterpret_cast<INT_PTR>(GetPropW(root, kTipLangProp))) : 0;
}

unsigned fgLangId(const FgApp& app) {
    return app.tid ? LOWORD(reinterpret_cast<ULONG_PTR>(GetKeyboardLayout(app.tid))) : 0;
}

bool fgVietnamese(HWND fg, const FgApp& app) {
    const int prop = fgTipProp(fg);
    const unsigned lang = fgYieldLangId(app);
    // Portable: no TIP of its own. Vietnamese = not yielding to a Vietnamese keyboard there
    // (core/portable.h yields) + this app's remembered state.
    // The remembered state (in memory) before the password-box check (three window calls):
    // both only read, so the order changes nothing but the cost of a key in an English app.
    // (The installed build in hook mode, core/hook_mode.h: the same.)
    if (hookTyping()) {
        if (portable::yields(prop, lang) || !storedVietnamese(app.identity)) return false;
        const FocusedField f = focusedField(app.tid);
        return portableComposesHere(false, true, f.password, f.asTyped);
    }
    // The per-app memory is a registry read: only when the answer depends on it (the TIP's
    // word on the window, a console and another keyboard layout each decide without it).
    const bool stored =
        foregroundLanguageNeedsStored(prop, app.console, lang == kViVN) ? storedVietnamese(app.identity) : false;
    return foregroundLanguage(prop, app.console, lang == kViVN, stored);
}

int fgPassReason(HWND fg, const FgApp& app) {
    if (fgVietnamese(fg, app)) return static_cast<int>(PassReason::None);
    if (!hookTyping()) return static_cast<int>(PassReason::NotVietnameseThere);
    const FocusedField f = focusedField(app.tid);
    return static_cast<int>(portablePassReason(portable::yields(fgTipProp(fg), fgYieldLangId(app)),
                                               storedVietnamese(app.identity), f.password, f.asTyped));
}

void setPortableDefaultVietnamese(bool on) { g_portableDefaultVi.store(on); }

FocusedField focusedField(DWORD tid) {
    FocusedField out;
    GUITHREADINFO gi = {};
    gi.cbSize = sizeof gi;
    if (!tid || !GetGUIThreadInfo(tid, &gi) || !gi.hwndFocus) return out;
    char cls[64] = {};
    GetClassNameA(gi.hwndFocus, cls, sizeof cls);
    out.password = portable::isPasswordField(cls, static_cast<uint32_t>(GetWindowLongW(gi.hwndFocus, GWL_STYLE)));
    DWORD pid = 0;
    GetWindowThreadProcessId(gi.hwndFocus, &pid);
    out.asTyped = fieldMarkedAsTyped(reinterpret_cast<uintptr_t>(GetPropW(gi.hwndFocus, kAsTypedProp)), pid);
    return out;
}

bool focusedPasswordField(DWORD tid) { return focusedField(tid).password; }

void markFieldAsTyped(HWND field) {
    if (field)
        SetPropW(field, kAsTypedProp, reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(GetCurrentProcessId())));
}

void unmarkFieldAsTyped(HWND field) {
    if (field) RemovePropW(field, kAsTypedProp);
}

bool storedVietnamese(const std::wstring& identity) {
    if (portableMode()) {
        bool on = g_portableDefaultVi.load();
        portableAppLanguage(identity, on);
        return on;
    }
    // Hook mode: an app with no memory yet starts as in the portable build.
    DWORD v = hookTyping() ? (g_portableDefaultVi.load() ? 1 : 0) : 1, sz = sizeof v;
    if (!identity.empty())
        RegGetValueW(HKEY_CURRENT_USER, kRegAppLang, identity.c_str(), RRF_RT_REG_DWORD, nullptr, &v, &sz);
    return v != 0;
}

void storeVietnamese(const std::wstring& identity, bool on) {
    if (identity.empty()) return;
    if (portableMode()) return setPortableAppLanguage(identity, on);
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRegAppLang, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &k, nullptr) !=
        ERROR_SUCCESS)
        return;
    DWORD v = on ? 1 : 0;
    RegSetValueExW(k, identity.c_str(), 0, REG_DWORD, reinterpret_cast<const BYTE*>(&v), sizeof v);
    RegCloseKey(k);
}

void mirrorAppLanguage() {
    if (portableMode()) return;  // no TIP reads it; never overwrite the installed build's mirror
    AppLanguageStore store;
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRegAppLang, 0, KEY_QUERY_VALUE, &k) == ERROR_SUCCESS) {
        for (DWORD i = 0;; ++i) {
            wchar_t name[260];
            DWORD nameLen = 260, type = 0, v = 0, sz = sizeof v;
            if (RegEnumValueW(k, i, name, &nameLen, nullptr, &type, reinterpret_cast<BYTE*>(&v), &sz) != ERROR_SUCCESS)
                break;
            if (type == REG_DWORD) store.set(narrowAscii(std::wstring(name, nameLen)), v != 0);
        }
        RegCloseKey(k);
    }
    wchar_t buf[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return;
    const std::wstring dir = std::wstring(buf) + L"\\VietTelex";
    CreateDirectoryW(dir.c_str(), nullptr);  // ACL (AppContainer read) set by settings_store
    const std::wstring tmp = dir + L"\\applang.txt.tmp", dst = dir + L"\\applang.txt";
    const std::string text = store.serialize();
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD wrote = 0;
    const bool ok = WriteFile(f, text.data(), static_cast<DWORD>(text.size()), &wrote, nullptr) && wrote == text.size();
    CloseHandle(f);
    if (ok) MoveFileExW(tmp.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING);
    else DeleteFileW(tmp.c_str());
}

namespace {
// Ctrl+Shift for the TIP of the thread that has the keyboard focus (game_ipc.h kTipChordMsg).
// One window only: two TIP threads would each toggle.
void relayChordToTip(DWORD tid) {
    GUITHREADINFO gi = {};
    gi.cbSize = sizeof gi;
    const DWORD ftid = (tid && GetGUIThreadInfo(tid, &gi) && gi.hwndFocus)
                           ? GetWindowThreadProcessId(gi.hwndFocus, nullptr)
                           : tid;
    HWND tip = FindWindowExW(HWND_MESSAGE, nullptr, nullptr, textToolWindowTitle(ftid).c_str());
    if (!tip && ftid != tid) tip = FindWindowExW(HWND_MESSAGE, nullptr, nullptr, textToolWindowTitle(tid).c_str());
    if (tip) PostMessageW(tip, kTipChordMsg, 0, 0);
}
}  // namespace

bool activateVietTelexForChord(SwitchHotkey hotkey, bool suspended) {
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    HWND root = GetAncestor(fg, GA_ROOT);
    const int prop = root ? static_cast<int>(reinterpret_cast<INT_PTR>(GetPropW(root, kTipLangProp))) : 0;
    const FgApp app = describeWindow(fg);
    const unsigned lang = LOWORD(reinterpret_cast<ULONG_PTR>(GetKeyboardLayout(app.tid)));
    const ForeignChord action = foreignChordAction(hotkey, prop, lang, suspended);
    if (action == ForeignChord::RelayToTip) relayChordToTip(app.tid);
    if (action != ForeignChord::ActivateVietTelex) return false;
    HKL list[64];
    const int n = GetKeyboardLayoutList(64, list);
    uintptr_t raw[64];
    for (int i = 0; i < n; ++i) raw[i] = reinterpret_cast<uintptr_t>(list[i]);
    const uintptr_t vi = pickVietnameseHkl(raw, n > 0 ? static_cast<size_t>(n) : 0);
    if (!vi) {
        appLog("app", "Ctrl+Shift on another keyboard: no Vietnamese input language in the list");
        return false;
    }
    // The TIP reads the per-app Việt/Anh memory when it activates: the user pressed the
    // switch key to TYPE VIETNAMESE, so land in Việt (not a stale "Anh" for this app).
    storeVietnamese(app.identity, true);
    mirrorAppLanguage();
    // What the taskbar language indicator does: ask the focused window to change its input
    // language; DefWindowProc activates it (WM_INPUTLANGCHANGEREQUEST, learn.microsoft.com
    // winmsg/wm-inputlangchangerequest). Per thread, so "different input method for each
    // app window" keeps working. UIPI drops it for an elevated app (nothing happens).
    GUITHREADINFO gi = {};
    gi.cbSize = sizeof gi;
    HWND target = (app.tid && GetGUIThreadInfo(app.tid, &gi) && gi.hwndFocus) ? gi.hwndFocus : fg;
    const bool posted = PostMessageW(target, WM_INPUTLANGCHANGEREQUEST, 0, static_cast<LPARAM>(vi)) != FALSE;
    if (appLogging())
        appLog("app", "Ctrl+Shift on another keyboard (lang " + std::to_string(lang) + ") in " +
                          narrowAscii(app.identity) + ": requested the Vietnamese input language" +
                          (posted ? "" : " (post failed)"));
    return posted;
}

void appSetLogging(bool on) { g_logging.store(on); }
bool appLogging() { return g_logging.load(); }
void appLog(const char* component, const std::string& msg) {
    if (g_logging.load()) debugFileWrite(component, msg);
}

// ---- lines from the keyboard hook's thread (core/log_queue.h) --------------------------
namespace {
struct QueuedLine {
    LogStamp t;
    uint64_t tick = 0;
    const char* component = "";  // string literals only
    std::string msg;
};
SRWLOCK g_queueLock = SRWLOCK_INIT;   // push / take: memory only, never held across I/O
SRWLOCK g_writerLock = SRWLOCK_INIT;  // one writer at a time: lines stay in order
DeferredLines<QueuedLine> g_queue;

// Writes everything queued, batch by batch, in order. Pool callback and exit flush.
void drainQueuedLines() {
    AcquireSRWLockExclusive(&g_writerLock);
    for (;;) {
        AcquireSRWLockExclusive(&g_queueLock);
        std::vector<QueuedLine> batch = g_queue.take();
        const size_t dropped = g_queue.takeDropped();
        ReleaseSRWLockExclusive(&g_queueLock);
        for (const QueuedLine& l : batch) debugFileWriteAt(l.component, l.msg, l.t, l.tick);
        if (dropped) debugFileWrite("hook", std::to_string(dropped) + " debug lines dropped (log writer behind)");
        if (batch.empty()) break;
    }
    ReleaseSRWLockExclusive(&g_writerLock);
}

void CALLBACK queuedLinesWriter(PTP_CALLBACK_INSTANCE, void*) { drainQueuedLines(); }
}  // namespace

void appLogDeferred(const char* component, const std::string& msg) {
    if (!g_logging.load()) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    QueuedLine l;
    l.t = LogStamp{st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds};
    l.tick = GetTickCount64();
    l.component = component;
    l.msg = msg;
    AcquireSRWLockExclusive(&g_queueLock);
    const bool schedule = g_queue.push(std::move(l));
    if (schedule && !TrySubmitThreadpoolCallback(queuedLinesWriter, nullptr, nullptr)) g_queue.scheduleFailed();
    ReleaseSRWLockExclusive(&g_queueLock);
}

void appLogDrain() { drainQueuedLines(); }

}  // namespace vtx::app
