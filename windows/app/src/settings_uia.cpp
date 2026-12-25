// settings_uia.cpp — see settings_uia.h.
#include "settings_uia.h"

#include <ole2.h>
#include <oleacc.h>
#include <uiautomation.h>

#include <new>

#include "strings.h"

namespace vtx::app {

namespace {

// UIAutomationClient.h numbers this file uses (older SDK / mingw headers lack the newer ones).
constexpr PROPERTYID kPropControlType = 30003, kPropLocalizedControlType = 30004, kPropName = 30005,
                     kPropIsKeyboardFocusable = 30009, kPropAutomationId = 30011, kPropHelpText = 30013,
                     kPropIsControlElement = 30016, kPropIsContentElement = 30017, kPropIsOffscreen = 30022,
                     kPropToggleState = 30086,
                     kPropIsSelected = 30079, kPropPositionInSet = 30152, kPropSizeOfSet = 30153,
                     kPropHeadingLevel = 30173;
constexpr PATTERNID kPatInvoke = 10000, kPatExpandCollapse = 10005, kPatSelectionItem = 10010, kPatToggle = 10015;
constexpr long kUiaRootObjectId = -25;
constexpr HRESULT kElementNotAvailable = static_cast<HRESULT>(0x80040201);
constexpr HRESULT kElementNotEnabled = static_cast<HRESULT>(0x80040200);
constexpr HRESULT kInvalidOperation = static_cast<HRESULT>(0x80131509);

// uiautomationcore.dll, loaded on the first request only.
struct UiaApi {
    LRESULT(WINAPI* returnProvider)(HWND, WPARAM, LPARAM, IRawElementProviderSimple*) = nullptr;
    HRESULT(WINAPI* hostFromHwnd)(HWND, IRawElementProviderSimple**) = nullptr;
    HRESULT(WINAPI* raiseProperty)(IRawElementProviderSimple*, PROPERTYID, VARIANT, VARIANT) = nullptr;
    BOOL(WINAPI* clientsListening)() = nullptr;
    bool ok = false;
};
UiaApi g_api;
bool g_apiTried = false;

template <class Fn>
void bind(HMODULE m, const char* name, Fn& fn) {
    fn = reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(m, name)));
}

UiaApi* api(bool load) {
    if (!g_apiTried && load) {
        g_apiTried = true;
        if (HMODULE m = LoadLibraryExW(L"uiautomationcore.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
            bind(m, "UiaReturnRawElementProvider", g_api.returnProvider);
            bind(m, "UiaHostProviderFromHwnd", g_api.hostFromHwnd);
            bind(m, "UiaRaiseAutomationPropertyChangedEvent", g_api.raiseProperty);
            bind(m, "UiaClientsAreListening", g_api.clientsListening);
            g_api.ok = g_api.returnProvider && g_api.hostFromHwnd && g_api.raiseProperty && g_api.clientsListening;
        }
    }
    return g_api.ok ? &g_api : nullptr;
}

bool fetch(HWND h, A11yNode& n) {
    DWORD_PTR r = 0;
    return IsWindow(h) &&
           SendMessageTimeoutW(h, kMsgA11yNode, 0, reinterpret_cast<LPARAM>(&n), SMTO_ABORTIFHUNG, 2000, &r) && r == 1 &&
           n.traits.role != A11yRole::None;
}

void setBstr(VARIANT* v, const std::wstring& s) {
    if (s.empty()) return;
    v->bstrVal = SysAllocStringLen(s.data(), static_cast<UINT>(s.size()));
    if (v->bstrVal) v->vt = VT_BSTR;
}
void setInt(VARIANT* v, long x) {
    v->vt = VT_I4;
    v->lVal = x;
}
void setBool(VARIANT* v, bool x) {
    v->vt = VT_BOOL;
    v->boolVal = x ? VARIANT_TRUE : VARIANT_FALSE;
}

class Provider final : public IRawElementProviderSimple,
                       public IInvokeProvider,
                       public IToggleProvider,
                       public IExpandCollapseProvider,
                       public ISelectionItemProvider {
  public:
    explicit Provider(HWND h) : h_(h) {}

    // IUnknown
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (iid == IID_IUnknown || iid == __uuidof(IRawElementProviderSimple))
            *out = static_cast<IRawElementProviderSimple*>(this);
        else if (iid == __uuidof(IInvokeProvider)) *out = static_cast<IInvokeProvider*>(this);
        else if (iid == __uuidof(IToggleProvider)) *out = static_cast<IToggleProvider*>(this);
        else if (iid == __uuidof(IExpandCollapseProvider)) *out = static_cast<IExpandCollapseProvider*>(this);
        else if (iid == __uuidof(ISelectionItemProvider)) *out = static_cast<ISelectionItemProvider*>(this);
        else return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&refs_)); }
    ULONG STDMETHODCALLTYPE Release() override {
        const LONG n = InterlockedDecrement(&refs_);
        if (n == 0) delete this;
        return static_cast<ULONG>(n);
    }

    // IRawElementProviderSimple
    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* out) override {
        if (!out) return E_POINTER;
        *out = ProviderOptions_ServerSideProvider;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID id, IUnknown** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        A11yNode n;
        if (!fetch(h_, n)) return kElementNotAvailable;
        const A11yTraits& t = n.traits;
        if (id == kPatInvoke && t.invoke) *out = static_cast<IInvokeProvider*>(this);
        else if (id == kPatToggle && t.toggle) *out = static_cast<IToggleProvider*>(this);
        else if (id == kPatExpandCollapse && t.expand) *out = static_cast<IExpandCollapseProvider*>(this);
        else if (id == kPatSelectionItem && t.select) *out = static_cast<ISelectionItemProvider*>(this);
        if (*out) AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID id, VARIANT* out) override {
        if (!out) return E_POINTER;
        VariantInit(out);
        A11yNode n;
        if (!fetch(h_, n)) return kElementNotAvailable;
        switch (id) {
            case kPropControlType: setInt(out, uiaControlType(n.traits.role)); break;
            case kPropLocalizedControlType:
                if (n.traits.role == A11yRole::Switch) setBstr(out, tr(S::A11ySwitch));
                break;
            case kPropName: setBstr(out, n.name); break;
            case kPropHelpText: setBstr(out, n.help); break;
            case kPropIsKeyboardFocusable: setBool(out, n.traits.focusable && n.state.enabled); break;
            case kPropIsControlElement:
            case kPropIsContentElement: setBool(out, true); break;
            case kPropAutomationId: {
                wchar_t buf[32];
                wsprintfW(buf, L"vtx-%d-%d", static_cast<int>(n.element), GetDlgCtrlID(h_));
                setBstr(out, buf);
                break;
            }
            case kPropIsOffscreen:
                // A text element paints nothing itself (empty window region), which the
                // window provider would call "off screen": it is on screen when its
                // rectangle shows inside the page.
                if (n.traits.role == A11yRole::Text || n.traits.role == A11yRole::Heading) {
                    RECT r, view, both;
                    HWND parent = GetParent(h_);
                    if (parent && GetWindowRect(h_, &r) && GetWindowRect(parent, &view))
                        setBool(out, !IntersectRect(&both, &r, &view));
                }
                break;
            case kPropHeadingLevel:
                if (n.headingLevel) setInt(out, uia::kHeadingLevelNone + n.headingLevel);
                break;
            case kPropPositionInSet:
                if (n.state.position) setInt(out, n.state.position);
                break;
            case kPropSizeOfSet:
                if (n.state.setSize) setInt(out, n.state.setSize);
                break;
            default: break;  // the window (host) provider answers the rest: bounds, focus, enabled
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        UiaApi* a = api(false);
        return a ? a->hostFromHwnd(h_, out) : E_FAIL;
    }

    // IInvokeProvider
    HRESULT STDMETHODCALLTYPE Invoke() override { return press([](const A11yNode&) { return true; }); }

    // IToggleProvider
    HRESULT STDMETHODCALLTYPE Toggle() override { return press([](const A11yNode&) { return true; }); }
    HRESULT STDMETHODCALLTYPE get_ToggleState(ToggleState* out) override {
        if (!out) return E_POINTER;
        A11yNode n;
        if (!fetch(h_, n)) return kElementNotAvailable;
        *out = n.state.on ? ToggleState_On : ToggleState_Off;
        return S_OK;
    }

    // IExpandCollapseProvider
    HRESULT STDMETHODCALLTYPE Expand() override {
        return press([](const A11yNode& n) { return !n.state.expanded; });
    }
    HRESULT STDMETHODCALLTYPE Collapse() override {
        return press([](const A11yNode& n) { return n.state.expanded; });
    }
    HRESULT STDMETHODCALLTYPE get_ExpandCollapseState(ExpandCollapseState* out) override {
        if (!out) return E_POINTER;
        A11yNode n;
        if (!fetch(h_, n)) return kElementNotAvailable;
        *out = n.state.expanded ? ExpandCollapseState_Expanded : ExpandCollapseState_Collapsed;
        return S_OK;
    }

    // ISelectionItemProvider (single selection: one page, one profile, one icon)
    HRESULT STDMETHODCALLTYPE Select() override {
        return press([](const A11yNode& n) { return !n.state.selected; });
    }
    HRESULT STDMETHODCALLTYPE AddToSelection() override { return Select(); }
    HRESULT STDMETHODCALLTYPE RemoveFromSelection() override { return kInvalidOperation; }
    HRESULT STDMETHODCALLTYPE get_IsSelected(BOOL* out) override {
        if (!out) return E_POINTER;
        A11yNode n;
        if (!fetch(h_, n)) return kElementNotAvailable;
        *out = n.state.selected ? TRUE : FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_SelectionContainer(IRawElementProviderSimple** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        return S_OK;
    }

  private:
    // Posted, not sent: the action may open a dialog, and a UI Automation call must return.
    template <class Needed>
    HRESULT press(Needed needed) {
        A11yNode n;
        if (!fetch(h_, n)) return kElementNotAvailable;
        if (!n.state.enabled) return kElementNotEnabled;
        if (needed(n)) PostMessageW(h_, kMsgA11yPress, 0, 0);
        return S_OK;
    }

    LONG refs_ = 1;
    HWND h_;
};

void raise(HWND h, PROPERTYID id, VARIANT oldV, VARIANT newV) {
    UiaApi* a = api(false);  // never loaded = nobody ever asked = nobody listens
    if (!a || !a->clientsListening()) return;
    if (Provider* p = new (std::nothrow) Provider(h)) {
        a->raiseProperty(p, id, oldV, newV);
        p->Release();
    }
}

// ---- direct annotation (oleacc): name / help of a native control
constexpr GUID kClsidAccPropServices = {0xb5f8350b, 0x0548, 0x48b1, {0xa6, 0xee, 0x88, 0xbd, 0x00, 0xb4, 0xa5, 0xe7}};
// oleacc.h declares the interface without a uuid mingw can look up, so its IID is spelled here.
constexpr GUID kIidAccPropServices = {0x6e26e776, 0x04f0, 0x495d, {0x80, 0xe4, 0x33, 0x30, 0x35, 0x2e, 0x31, 0x69}};
constexpr GUID kAccName = {0x608d3df8, 0x8128, 0x4aa7, {0xa4, 0x28, 0xf5, 0x5e, 0x49, 0x26, 0x72, 0x91}};
constexpr GUID kAccHelp = {0xc831e11f, 0x44db, 0x4a99, {0x97, 0x68, 0xcb, 0x8f, 0x97, 0x8b, 0x72, 0x31}};
constexpr GUID kUiaName = {0xc3a6921b, 0x4a99, 0x44f1, {0xbc, 0xa6, 0x61, 0x18, 0x70, 0x52, 0xc4, 0x31}};
constexpr GUID kUiaHelpText = {0x08555685, 0x0977, 0x45c7, {0xa7, 0xa6, 0xab, 0xaf, 0x56, 0x84, 0x12, 0x1a}};

IAccPropServices* g_acc = nullptr;
bool g_accTried = false, g_comInit = false;

IAccPropServices* acc() {
    if (!g_accTried) {
        g_accTried = true;
        g_comInit = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
        void* p = nullptr;
        if (SUCCEEDED(CoCreateInstance(kClsidAccPropServices, nullptr, CLSCTX_INPROC_SERVER, kIidAccPropServices,
                                       &p)))
            g_acc = static_cast<IAccPropServices*>(p);
    }
    return g_acc;
}

constexpr DWORD kObjClient = static_cast<DWORD>(OBJID_CLIENT);

}  // namespace

bool uiaGetObject(HWND h, WPARAM wp, LPARAM lp, LRESULT* out) {
    if (static_cast<long>(lp) != kUiaRootObjectId) return false;
    UiaApi* a = api(true);
    if (!a) return false;
    Provider* p = new (std::nothrow) Provider(h);
    if (!p) return false;
    *out = a->returnProvider(h, wp, lp, p);
    p->Release();
    return true;
}

void uiaForget(HWND h) {
    if (UiaApi* a = api(false)) a->returnProvider(h, 0, 0, nullptr);
}

void uiaNotifyToggle(HWND h, bool on) {
    VARIANT o, n;
    VariantInit(&o);
    VariantInit(&n);
    setInt(&o, on ? ToggleState_Off : ToggleState_On);
    setInt(&n, on ? ToggleState_On : ToggleState_Off);
    raise(h, kPropToggleState, o, n);
}

void uiaNotifySelected(HWND h) {
    VARIANT o, n;
    VariantInit(&o);
    VariantInit(&n);
    setBool(&o, false);
    setBool(&n, true);
    raise(h, kPropIsSelected, o, n);
}

void uiaAnnotate(HWND h, const std::wstring& name, const std::wstring& help) {
    IAccPropServices* a = acc();
    if (!a || !h) return;
    if (!name.empty()) {
        a->SetHwndPropStr(h, kObjClient, CHILDID_SELF, kAccName, name.c_str());
        a->SetHwndPropStr(h, kObjClient, CHILDID_SELF, kUiaName, name.c_str());
    }
    if (!help.empty()) {
        a->SetHwndPropStr(h, kObjClient, CHILDID_SELF, kAccHelp, help.c_str());
        a->SetHwndPropStr(h, kObjClient, CHILDID_SELF, kUiaHelpText, help.c_str());
    }
}

void uiaClearAnnotation(HWND h) {
    if (!g_acc || !h) return;
    const MSAAPROPID props[] = {kAccName, kUiaName, kAccHelp, kUiaHelpText};
    g_acc->ClearHwndProps(h, kObjClient, CHILDID_SELF, props, 4);
}

void uiaShutdown() {
    if (g_acc) g_acc->Release();
    g_acc = nullptr;
    if (g_comInit) CoUninitialize();
    g_comInit = g_accTried = false;
}

}  // namespace vtx::app
