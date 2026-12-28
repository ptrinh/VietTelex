// viettelex.cpp — Fcitx5 input method addon "Tiếng Việt (VietTelex)".
//
// Thin adapter: every typing decision is in linux/common (viettelex::Session). This file
// maps Fcitx5 events onto it, keeps one Session per InputContext, remembers Vi/En per
// program, and reloads ~/.config/viettelex live (inotify on the Fcitx5 event loop).
// Compatible with Fcitx5 5.0.x (Ubuntu 22.04) through 5.1.x (24.04/26.04).
// On GNOME Wayland, Fcitx5 < 5.1.22 names every app "gnome-shell" (one shared context);
// the focused app is then read from gnome-shell over the session bus (GnomeAppMonitor).
// Text tools ("Công cụ…" in the status area + the optional Thêm dấu hotkey) run the helper
// viettelex-text-tool off the main thread (viettelex::TextToolRunner) and commit the result
// over the selection. Menu labels follow Settings::uiLanguage; the tray icon follows Việt/Anh.
// Caret suggestions (phép tính, chip số, sửa lỗi gõ, thêm dấu, ngày giờ — caret_hints.h) are
// computed by the same helper in `--serve` mode (viettelex::HintService) and shown as the
// input panel's aux text, which Fcitx5 UIs draw in the popup at the caret.

#include "viettelex/app.h"
#include "viettelex/auto_text.h"
#include "viettelex/caret_hints.h"
#include "viettelex/debug_log.h"
#include "viettelex/gnome.h"
#include "viettelex/gnome_monitor.h"
#include "viettelex/session.h"
#include "viettelex/settings.h"
#include "viettelex/switch_sound.h"
#include "viettelex/text_tools.h"
#include "viettelex/watcher.h"
#include "viettelex/x11_key_edit.h"

#include <fcitx-config/configuration.h>
#include <fcitx-config/iniparser.h>
#include <fcitx-config/option.h>
#include <fcitx-utils/event.h>
#include <fcitx-utils/eventdispatcher.h>
#include <fcitx-utils/i18n.h>
#include <fcitx-utils/key.h>
#include <fcitx-utils/log.h>
#include <fcitx-utils/misc.h>
#include <fcitx-utils/utf8.h>
#include <fcitx/action.h>
#include <fcitx/addonfactory.h>
#include <fcitx/addoninstance.h>
#include <fcitx/addonmanager.h>
#include <fcitx/candidatelist.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputcontextmanager.h>
#include <fcitx/inputcontextproperty.h>
#include <fcitx/inputmethodgroup.h>
#include <fcitx/inputmethodmanager.h>
#include <fcitx/inputmethodengine.h>
#include <fcitx/inputpanel.h>
#include <fcitx/instance.h>
#include <fcitx/menu.h>
#include <fcitx/statusarea.h>
#include <fcitx/text.h>
#include <fcitx/userinterfacemanager.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <dlfcn.h>
#include <vector>
#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>

// Fcitx5 clipboard addon (fcitx5-modules-dev): PRIMARY selection without external tools.
#if defined(VT_HAVE_FCITX_CLIPBOARD)
#if __has_include(<clipboard_public.h>)
#include <clipboard_public.h>
#elif __has_include(<fcitx-module/clipboard/clipboard_public.h>)
#include <fcitx-module/clipboard/clipboard_public.h>
#else
#undef VT_HAVE_FCITX_CLIPBOARD
#endif
#endif

namespace {

namespace vt = viettelex;

FCITX_CONFIGURATION(
    VietTelexConfig,
    fcitx::Option<bool> vni{this, "VNI", "Kiểu gõ VNI (thay cho Telex)", false};
    fcitx::Option<bool> preeditUnderline{this, "PreeditUnderline", "Hiện gạch chân chữ đang gõ", false};
    // [general] display_mode = "surrounding". The key stays "NoUnderline" (existing
    // fcitx5 configs); it is NOT [experimental] no_underline ("Bỏ gạch chân trong
    // Chrome/Electron", settings app only), so the label names the display mode.
    fcitx::Option<bool> surroundingMode{this, "NoUnderline",
                                        "Sửa thẳng trong ô (tắt — và ở app không hỗ trợ: Soạn từ rồi chèn)",
                                        false};
    fcitx::Option<bool> spellCheck{this, "SpellCheck", "Kiểm tra chính tả khi gõ", true};
    fcitx::Option<bool> autoRestore{this, "AutoRestore", "Tự khôi phục từ không phải tiếng Việt", true};
    fcitx::Option<bool> freeMarking{this, "FreeMarking", "Bỏ dấu tự do", true};
    fcitx::Option<bool> modernTone{this, "ModernTone", "Kiểu dấu mới (hoà, khoẻ, thuý)", false};
    fcitx::Option<bool> quickTelex{this, "QuickTelex", "Gõ nhanh (cc→ch, nn→ng…)", false};
    fcitx::Option<bool> perAppState{this, "PerAppState", "Nhớ Việt/Anh theo từng ứng dụng", true};
    fcitx::ExternalOption advanced{this, "Advanced", "Cài đặt nâng cao…", "viettelex-settings"};);

class VietTelexEngine;
VietTelexEngine *g_engine = nullptr;  // the one engine instance (X11 key-edit lookups)

// Settings::preeditUnderline, refreshed with every settings load (one Fcitx5 process).
bool g_preeditUnderline = false;
// Settings::x11EditShort ([experimental] x11_edit = "short", #197), refreshed the same way.
bool g_x11EditShort = false;
// Settings::x11KeyAfterCommitRaw ([experimental] x11_key_after_commit = "raw"): the escape hatch
// back to 1.0.46 — every letter a commit, every key the Session does not take passed as a key
// at once, commit in flight or not (x11_key_edit.h "Keys and commits").
bool g_x11KeyAfterCommitRaw = false;

// ---- X11 key edits: [experimental] no_underline = "forward-keys" on X11 (x11_key_edit.h) ----
// libX11 + libXtst through dlopen (no build dependency; missing = the feature stays off). One
// connection per X display, used only for XTest key injection and a few queries; Xlib errors
// never reach the default handlers (those exit the process).
class X11Keys {
public:
    // InputContext::display() of an X11 client ("x11::0") → the injector for that display, or
    // null (not X11, libraries / XTEST / a free keycode missing, connection lost).
    static X11Keys *forDisplay(const std::string &icDisplay) {
        if (icDisplay.rfind("x11:", 0) != 0) return nullptr;
        static std::map<std::string, std::unique_ptr<X11Keys>> all;
        const std::string name = icDisplay.substr(4);
        auto &slot = all[name];
        if (!slot) slot.reset(new X11Keys(name));
        return slot->ok() ? slot.get() : nullptr;
    }
    int sentinel() const { return int(sentinel_); }
    // The short form's second marker, once one has been sent (0 before: with the default form
    // that keycode is no marker, and 0 for good when the map has no second unused keycode).
    int sentinel2() const { return secondSent_ ? int(sentinel2_) : 0; }
    // Sentinel, n × BackSpace (press + release), sentinel — one flush (x11edit::Queue::begin).
    // Wire::Short (x11_edit = "short"): x11edit::editWire, closed by the second marker's press.
    // `backspaces` 0: the two markers alone (text committed at a marker press).
    bool edit(int backspaces, vt::x11edit::Wire wire = vt::x11edit::Wire::Bracket) {
        if (!ok()) return false;
        if (backspaces > 0) liftIfDown(bs_);
        if (wire != vt::x11edit::Wire::Bracket) {
            for (const vt::x11edit::Fake &f :
                 vt::x11edit::editWire(wire, backspaces, int(bs_), int(sentinel_), int(sentinel2_))) {
                if (f.code == int(sentinel2_)) secondSent_ = true;
                a().fakeKey(dpy_, unsigned(f.code), f.press ? 1 : 0, 0);
            }
            return flush();
        }
        tap(sentinel_);
        for (int i = 0; i < backspaces; ++i) tap(bs_);
        tap(sentinel_);
        return flush();
    }
    // A held key the Session did not take, typed again between two sentinels.
    bool replay(int code) {
        if (!ok() || code < 8 || code > 255) return false;
        liftIfDown(unsigned(code));
        tap(sentinel_);
        tap(unsigned(code));
        tap(sentinel_);
        return flush();
    }
    // Process of the client window behind the X input focus (x11edit::focusOwner: the window
    // with WM_STATE, not a frame around it — GNOME 44+ frames belong to mutter-x11-frames). pid
    // 0 = unknown. Called once per focus change, only where the feature could apply.
    vt::x11edit::FocusOwner focusOwner() {
        if (!ok()) return {};
        Guard g(this);
        unsigned long focus = 0;
        int revert = 0;
        a().getInputFocus(dpy_, &focus, &revert);
        // Three round trips the first time, none after (x11edit::AtomCache).
        const auto intern = [this](const char *name) { return a().internAtom(dpy_, name, 1); };
        const unsigned long pidAtom = atoms_.get("_NET_WM_PID", intern);
        const unsigned long stateAtom = atoms_.get("WM_STATE", intern);
        const unsigned long activeAtom = atoms_.get("_NET_ACTIVE_WINDOW", intern);
        // One 32-bit item of a property (0 = absent / error). Windows may vanish meanwhile:
        // errors go to the Guard's handler and read as "absent".
        auto card = [&](unsigned long w, unsigned long atom, unsigned long reqType, bool *present = nullptr) {
            if (present) *present = false;
            if (!atom || w <= 1) return 0L;
            unsigned long type = 0, nitems = 0, after = 0;
            int format = 0;
            unsigned char *prop = nullptr;
            long v = 0;
            if (a().getWindowProperty(dpy_, w, atom, 0, 1, 0, reqType, &type, &format, &nitems, &after, &prop) == 0) {
                if (present) *present = type != 0;
                if (prop && format == 32 && nitems == 1) v = *reinterpret_cast<long *>(prop);
            }
            if (prop) a().xfree(prop);
            return v;
        };
        unsigned long root = 0;
        auto tree = [&](unsigned long w, unsigned long &parent, std::vector<unsigned long> *kids) {
            unsigned long r = 0;
            unsigned long *children = nullptr;
            unsigned int n = 0;
            parent = 0;
            if (w <= 1 || !a().queryTree(dpy_, w, &r, &parent, &children, &n)) return;
            if (!root) root = r;
            if (kids && children) kids->assign(children, children + n);
            if (children) a().xfree(children);
            if (parent == r) parent = 0;  // top-level
        };
        vt::x11edit::WindowTree t;
        t.parent = [&](unsigned long w) {
            unsigned long p = 0;
            tree(w, p, nullptr);
            return p;
        };
        t.children = [&](unsigned long w) {
            unsigned long p = 0;
            std::vector<unsigned long> kids;
            tree(w, p, &kids);
            return kids;
        };
        t.isClient = [&](unsigned long w) {
            bool present = false;
            card(w, stateAtom, 0 /* AnyPropertyType */, &present);
            return present;
        };
        t.pid = [&](unsigned long w) { return card(w, pidAtom, 6 /* XA_CARDINAL */); };
        unsigned long p = 0;
        tree(focus, p, nullptr);  // learns the root
        const unsigned long active = root ? (unsigned long)card(root, activeAtom, 33 /* XA_WINDOW */) : 0;
        return vt::x11edit::focusOwner(focus, active, t);
    }

private:
    struct Api {
        bool ok = false;
        void *(*openDisplay)(const char *) = nullptr;
        int (*flush)(void *) = nullptr;
        int (*sync)(void *, int) = nullptr;
        int (*displayKeycodes)(void *, int *, int *) = nullptr;
        unsigned long *(*getMapping)(void *, unsigned char, int, int *) = nullptr;
        unsigned char (*keysymToKeycode)(void *, unsigned long) = nullptr;
        int (*xfree)(void *) = nullptr;
        int (*queryExtension)(void *, const char *, int *, int *, int *) = nullptr;
        int (*getInputFocus)(void *, unsigned long *, int *) = nullptr;
        int (*queryTree)(void *, unsigned long, unsigned long *, unsigned long *, unsigned long **,
                         unsigned int *) = nullptr;
        unsigned long (*internAtom)(void *, const char *, int) = nullptr;
        int (*getWindowProperty)(void *, unsigned long, unsigned long, long, long, int, unsigned long,
                                 unsigned long *, int *, unsigned long *, unsigned long *, unsigned char **) = nullptr;
        using ErrorHandler = int (*)(void *, void *);
        ErrorHandler (*setErrorHandler)(ErrorHandler) = nullptr;
        void (*setIOErrorExitHandler)(void *, void (*)(void *, void *), void *) = nullptr;
        int (*fakeKey)(void *, unsigned, int, unsigned long) = nullptr;
        int (*queryKeymap)(void *, char *) = nullptr;
    };
    static Api &a() {
        static Api api = [] {
            Api r;
            void *x = dlopen("libX11.so.6", RTLD_NOW | RTLD_LOCAL);
            void *t = dlopen("libXtst.so.6", RTLD_NOW | RTLD_LOCAL);
            if (!x || !t) return r;
            auto sym = [](void *h, const char *n, auto &fp) { fp = reinterpret_cast<std::decay_t<decltype(fp)>>(dlsym(h, n)); };
            sym(x, "XOpenDisplay", r.openDisplay);
            sym(x, "XFlush", r.flush);
            sym(x, "XSync", r.sync);
            sym(x, "XDisplayKeycodes", r.displayKeycodes);
            sym(x, "XGetKeyboardMapping", r.getMapping);
            sym(x, "XKeysymToKeycode", r.keysymToKeycode);
            sym(x, "XFree", r.xfree);
            sym(x, "XQueryExtension", r.queryExtension);
            sym(x, "XGetInputFocus", r.getInputFocus);
            sym(x, "XQueryTree", r.queryTree);
            sym(x, "XInternAtom", r.internAtom);
            sym(x, "XGetWindowProperty", r.getWindowProperty);
            sym(x, "XSetErrorHandler", r.setErrorHandler);
            sym(x, "XSetIOErrorExitHandler", r.setIOErrorExitHandler);  // libX11 >= 1.7
            sym(x, "XQueryKeymap", r.queryKeymap);
            sym(t, "XTestFakeKeyEvent", r.fakeKey);
            r.ok = r.openDisplay && r.flush && r.sync && r.displayKeycodes && r.getMapping && r.keysymToKeycode &&
                   r.xfree && r.queryExtension && r.getInputFocus && r.queryTree && r.internAtom &&
                   r.getWindowProperty && r.setErrorHandler && r.setIOErrorExitHandler && r.fakeKey && r.queryKeymap;
            return r;
        }();
        return api;
    }
    // Errors of our own requests are noted, never fatal.
    static bool &errorFlag() {
        static bool f = false;
        return f;
    }
    struct Guard {
        explicit Guard(X11Keys *k) : k_(k) {
            errorFlag() = false;
            prev_ = a().setErrorHandler([](void *, void *) -> int {
                errorFlag() = true;
                return 0;
            });
        }
        ~Guard() {
            a().sync(k_->dpy_, 0);  // collect errors of this batch while our handler is in place
            a().setErrorHandler(prev_);
        }
        bool failed() const { return errorFlag(); }
        X11Keys *k_;
        Api::ErrorHandler prev_;
    };

    explicit X11Keys(const std::string &name) {
        if (!a().ok) return;
        dpy_ = a().openDisplay(name.c_str());
        if (!dpy_) return;
        a().setIOErrorExitHandler(dpy_, [](void *, void *self) { static_cast<X11Keys *>(self)->dead_ = true; }, this);
        Guard g(this);
        int op = 0, ev = 0, err = 0;
        if (!a().queryExtension(dpy_, "XTEST", &op, &ev, &err)) return;
        bs_ = a().keysymToKeycode(dpy_, 0xff08);
        // Sentinel: the highest keycode with no keysym at all — the app ignores it if it ever
        // gets one, and no real key sends it.
        int lo = 8, hi = 255, per = 0;
        a().displayKeycodes(dpy_, &lo, &hi);
        if (unsigned long *map = a().getMapping(dpy_, static_cast<unsigned char>(lo), hi - lo + 1, &per)) {
            // The second marker (x11_edit = "short" only): the next unused keycode below it.
            for (int k = hi; k >= lo && !sentinel2_; --k) {
                bool none = true;
                for (int j = 0; j < per; ++j) none = none && map[(k - lo) * per + j] == 0;
                if (!none) continue;
                if (!sentinel_) sentinel_ = unsigned(k);
                else sentinel2_ = unsigned(k);
            }
            a().xfree(map);
        }
        ready_ = bs_ && sentinel_ && !g.failed();
    }
    bool ok() const { return ready_ && !dead_; }
    // The edit usually answers the press of the very key it injects (⌫ moving a tone back), whose
    // release is still to come: a fake press of a key that is down is a repeat to the server, and
    // the app dropped one ⌫ (measured: "thoại⌫" → "thoọa"). Release it first; the user's own
    // release later finds it up (passed on like any release, changes no text).
    void liftIfDown(unsigned code) {
        char keys[32] = {};
        a().queryKeymap(dpy_, keys);
        if (code < 256 && (keys[code / 8] >> (code % 8)) & 1) a().fakeKey(dpy_, code, 0, 0);
    }
    void tap(unsigned code) {
        a().fakeKey(dpy_, code, 1, 0);
        a().fakeKey(dpy_, code, 0, 0);
    }
    bool flush() {
        a().flush(dpy_);
        return !dead_;
    }

    void *dpy_ = nullptr;
    unsigned bs_ = 0, sentinel_ = 0, sentinel2_ = 0;
    bool ready_ = false, dead_ = false, secondSent_ = false;
    vt::x11edit::AtomCache atoms_;  // of this connection
};

// The X11 key-edit queue of a context while its field uses it (set by the engine), else null.
vt::x11edit::Queue *(*g_x11Queue)(fcitx::InputContext *) = [](fcitx::InputContext *) -> vt::x11edit::Queue * {
    return nullptr;
};

// Our injected keys still travelling after their field lost focus (x11edit::Orphans).
vt::x11edit::Orphans g_x11Orphans;

// Times in a row our keys did not come back (x11edit::stalled, #197), no edit having come back
// in between. Each one sends its field back to the preedit until the next focus; at the third
// X11 key edits stay off in this process: whatever takes our keys here is not a one-off.
int g_x11Stalls = 0;
constexpr int kX11MaxStalls = 3;

// /proc/<pid>/environ of the focused X client: fcitx5-gtk in sync mode?
vt::ClientSyncMode x11ClientSyncMode(long pid) {
    if (pid <= 0) return vt::ClientSyncMode::Unknown;
    std::string env;
    if (!vt::readFile("/proc/" + std::to_string(pid) + "/environ", env)) return vt::ClientSyncMode::Unknown;
    return vt::x11edit::syncModeFromEnviron(env);
}
// ---- end X11 key edits ------------------------------------------------------------------------

// The word prediction clicked in the candidate window (the engine applies it).
std::function<void(fcitx::InputContext *)> g_pickCandidate;

// The one word prediction. Selected by a click (classicui / kimpanel call select()); keys
// never select: Tab applies it (Session), digits keep typing digits.
class PredictionWord final : public fcitx::CandidateWord {
public:
    explicit PredictionWord(const std::string &word) : fcitx::CandidateWord(fcitx::Text(word)) {}
    void select(fcitx::InputContext *ic) const override {
        if (g_pickCandidate) g_pickCandidate(ic);
    }
};

// A commit on the X11 key-edit path (x11_key_edit.h "Keys and commits"). During ProcessKeyEvent
// Fcitx5 holds an engine's commits back until the reply is out (InputContextEventBlocker, for
// clients with KeyEventOrderFix — the only ones on this path); the client's main thread then
// runs on while the signal is still being read, and any number of keys can get in front of the
// text. Lifted around the commit, the signal is on the wire ahead of the reply: the client has
// it queued before its blocking call returns. Whatever was held back before goes out first, in
// order. Not during a key event there is no block (setBlockEventToClient throws on no change).
static void x11Commit(fcitx::InputContext *ic, vt::x11edit::Queue &q, const std::string &s) {
    bool lifted = false;
    if (q.inKeyEvent() && !g_x11KeyAfterCommitRaw) {
        try {
            ic->setBlockEventToClient(false);
            lifted = true;
        } catch (const std::invalid_argument &) {
        }
    }
    ic->commitString(s);
    if (lifted) ic->setBlockEventToClient(true);
    q.committed();
}

// CapabilityFlag::Multiline (bit 35, Fcitx5 ≥ 5.1; older versions never set it).
constexpr uint64_t kCapMultiline = 1ull << 35;

// fcitx::InputContext → viettelex::InputContext
class FcitxClient final : public vt::InputContext {
public:
    // cachedPrimary: the clipboard addon's in-process PRIMARY cache for selectionAtCaret
    // (false = no addon); anchorSeen: VietTelexState::anchorSeen (null = do not learn).
    using CachedPrimary = std::function<bool(std::string &)>;
    explicit FcitxClient(fcitx::InputContext *ic, CachedPrimary cachedPrimary = {}, bool *anchorSeen = nullptr)
        : ic_(ic), cachedPrimary_(std::move(cachedPrimary)), anchorSeen_(anchorSeen), x11_(g_x11Queue(ic)) {}
    ~FcitxClient() override { x11Flush(); }  // never lose text (x11Finish was not reached)

    void setPreedit(const std::string &s, bool misspelled) override {
        fcitx::Text text;
        if (!s.empty()) {
            x11Flush();
            // NoFlag = no underline: fcitx5-gtk (GTK2/3/4) and fcitx5-qt draw exactly these
            // formats; Wayland text-input-v3 clients (fcitx5 wayland_v2 frontend) draw their own.
            // Misspelled (opt-in): Fcitx5 text formats carry no colour or error style, so the
            // mark is an underline — plus italic when every preedit is underlined anyway.
            fcitx::TextFormatFlags fmt = g_preeditUnderline ? fcitx::TextFormatFlag::Underline
                                                            : fcitx::TextFormatFlag::NoFlag;
            if (misspelled) {
                fmt = fcitx::TextFormatFlag::Underline;
                if (g_preeditUnderline) fmt |= fcitx::TextFormatFlag::Italic;
            }
            text.append(s, fmt);
            text.setCursor(int(s.size()));
        }
        if (ic_->capabilityFlags().test(fcitx::CapabilityFlag::Preedit)) {
            ic_->inputPanel().setClientPreedit(text);
        } else {
            ic_->inputPanel().setPreedit(text);  // client can't draw preedit: show in the panel
        }
        ic_->updatePreedit();
        ic_->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
    }
    void commit(const std::string &s) override {
        x11Flush();
        x11Sent_ = true;
        if (x11_) x11Commit(ic_, *x11_, s);
        else ic_->commitString(s);
    }
    // Never more than the client last reported (GNOME Wayland: mutter g_assert()s it, see
    // vt::InputContext::reportedCharsBeforeCursor); nothing at all when 0 is allowed.
    void deleteBeforeCursor(int n) override {
        x11Flush();
        n = vt::clampDeleteToReport(n, reportedCharsBeforeCursor());
        if (n > 0) ic_->deleteSurroundingText(-n, unsigned(n));
    }
    // Capability without a valid text yet = nothing reported: 0.
    long reportedCharsBeforeCursor() override {
        if (!ic_->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText)) return -1;
        const auto &st = ic_->surroundingText();
        if (!st.isValid()) return 0;
        long len = 0;
        for (unsigned char c : st.text()) len += (c & 0xc0) != 0x80;
        const long cursor = long(st.cursor());  // in characters
        return cursor < len ? cursor : len;
    }
    // Direct (terminals on a D-Bus client with KeyEventOrderFix: fcitx5-gtk2/3, fcitx5-qt; see
    // vt::ClientHost). BackSpace AND the new text are forwarded keys: the client queues them
    // (gdk_event_put / QWindowSystemInterface) and commits forwarded printable keys through
    // its fallback IM context, so they stay in order. commitString would be applied at once,
    // ahead of the queued BackSpaces. Forwarded keys never pass through engines again.
    void directReplace(int backspaces, const std::string &s) override {
        if (x11_ && x11Edit(backspaces, s)) return;
        x11Sent_ = true;
        const fcitx::Key bs(FcitxKey_BackSpace);
        for (int i = 0; i < backspaces; ++i) {
            ic_->forwardKey(bs, false);
            ic_->forwardKey(bs, true);
        }
        for (size_t i = 0; i < s.size();) {
            unsigned char b = static_cast<unsigned char>(s[i]);
            size_t n = b < 0x80 ? 1 : (b >> 5) == 6 ? 2 : (b >> 4) == 14 ? 3 : 4;
            uint32_t cp = n == 1 ? b : n == 2 ? (b & 0x1f) : n == 3 ? (b & 0x0f) : (b & 0x07);
            for (size_t k = 1; k < n && i + k < s.size(); ++k) cp = (cp << 6) | (s[i + k] & 0x3f);
            i += n;
            const fcitx::Key key(fcitx::Key::keySymFromUnicode(cp));
            ic_->forwardKey(key, false);
            ic_->forwardKey(key, true);
        }
    }
    // no_underline = "forward-keys" on X11 (AppPolicy::x11KeyEdit): a change before the caret is
    // injected BackSpaces + sentinel, the commit waits for the sentinel. Text alone: while a
    // user's key press is being handled (x11Live) it is kept until the Session is done with the
    // key — x11Finish then lets the key itself type it or commits it at a marker, so that no
    // commit is in flight when the next key arrives (x11_key_edit.h "Keys and commits").
    // Elsewhere (held keys handed on at a marker, suggestions, tools) it is committed at once.
    bool x11Edit(int backspaces, const std::string &s) {
        if (backspaces <= 0) {
            if (x11Live_ && !x11Kept_ && !x11Sent_) {
                x11Kept_ = true;
                x11Text_ = s;
                return true;
            }
            x11Flush();
            x11Commit(ic_, *x11_, s);
            x11Sent_ = true;
            return true;
        }
        x11Flush();  // earlier text of this key first; the BackSpaces are at least one event behind
        x11Sent_ = true;
        X11Keys *keys = X11Keys::forDisplay(ic_->display());
        const auto wire = g_x11EditShort ? vt::x11edit::Wire::Short : vt::x11edit::Wire::Bracket;
        if (!keys || !keys->edit(backspaces, wire)) return false;  // cannot inject: Direct's own path
        x11_->begin(backspaces, s);
        return true;
    }
    // The key press now handed to the Session is the user's own, live (not a held key handed on
    // later): text the Session types for it is kept for x11Finish.
    void x11Live() { x11Live_ = x11_ != nullptr; }
    // The Session is done with that key (`handled`: it took the key). True = the text it typed
    // is exactly what the key types by itself and nothing of ours is on its way: the key must
    // NOT be filtered, the app types it (x11edit::ownKey). Otherwise kept text is committed at a
    // marker press (two markers through the X server, like an edit without BackSpaces), or at
    // once when nothing can be injected.
    enum class X11Sent { Nothing, OwnKey, Marker, Commit };
    X11Sent x11Finish(bool handled, const vt::x11edit::Key &k, uint32_t unicode, bool ctrlAltSuper) {
        x11Live_ = false;
        if (!x11Kept_) return X11Sent::Nothing;
        x11Kept_ = false;
        if (handled && !x11Sent_ &&
            vt::x11edit::ownKey(k, unicode, ctrlAltSuper, x11Text_, x11_->busy(), x11_->commitInFlight()))
            return X11Sent::OwnKey;
        x11Sent_ = true;
        X11Keys *keys = X11Keys::forDisplay(ic_->display());
        if (!x11_->busy() && keys && keys->edit(0)) {
            x11_->begin(0, x11Text_);
            return X11Sent::Marker;
        }
        x11Commit(ic_, *x11_, x11Text_);
        return X11Sent::Commit;
    }
    void x11Flush() {
        if (!x11Kept_) return;
        x11Kept_ = false;
        x11Commit(ic_, *x11_, x11Text_);
        x11Sent_ = true;
    }
    // [experimental] no_underline = "forward-keys" (Chromium/Electron on KWin Wayland, the
    // "wayland" frontend, or on GNOME Wayland through the "ibus" frontend serving gnome-shell
    // — vt::hostOrdersForwardedKeys): real BackSpace key events, then the Session commits.
    // A real keycode (X 22 = evdev KEY_BACKSPACE): the "wayland" frontend then sends
    // zwp_input_method_context_v1.key (KWin → wl_keyboard, handled in request order with
    // commit_string) and adds the release itself; the "ibus" frontend sends ForwardKeyEvent
    // with code 22 - 8 = 14 and gnome-shell's forward_key adds 8 back (code 0 would become
    // evdev key 0); the release is ours to send there.
    void forwardBackspaces(int n) override {
        const fcitx::Key bs(FcitxKey_BackSpace, fcitx::KeyStates(), 22);
        const std::string frontend = ic_->frontend() ? ic_->frontend() : "";
        const bool autoRelease = frontend == "wayland" || frontend == "wayland_v2";
        x11Flush();
        for (int i = 0; i < n; ++i) {
            ic_->forwardKey(bs, false);
            if (!autoRelease) ic_->forwardKey(bs, true);
        }
    }
    // Aux text below the (client) preedit: the input panel popup at the caret. Never the
    // client preedit itself, so the app's text is not touched until Tab.
    void showHint(const std::string &label) override {
        ic_->inputPanel().setAuxDown(fcitx::Text(label));
        ic_->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
    }
    void hideHint() override {
        ic_->inputPanel().setAuxDown(fcitx::Text());
        if (ic_->inputPanel().candidateList()) ic_->inputPanel().setCandidateList(nullptr);
        ic_->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
    }
    // Word prediction: ONE entry in the native candidate window (clickable), highlighted
    // (= Tab), no number label (digits are never taken from the user), aux text "Tab".
    void showPrediction(const std::string &word, const std::string &aux) override {
        auto list = std::make_unique<fcitx::CommonCandidateList>();
        list->setLabels(std::vector<std::string>{""});
        list->setPageSize(1);
        list->setLayoutHint(fcitx::CandidateLayoutHint::Horizontal);
        list->append<PredictionWord>(word);
        list->setGlobalCursorIndex(0);
        ic_->inputPanel().setCandidateList(std::move(list));
        ic_->inputPanel().setAuxDown(fcitx::Text(aux));
        ic_->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
    }
    bool textBeforeCursor(std::string &out) override {
        if (!ic_->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText)) return false;
        const auto &st = ic_->surroundingText();
        if (!st.isValid()) return false;
        const std::string &text = st.text();
        unsigned cursor = st.cursor();  // in characters
        size_t byte = 0;
        for (unsigned c = 0; c < cursor && byte < text.size(); ++c) {
            ++byte;
            while (byte < text.size() && (static_cast<unsigned char>(text[byte]) & 0xc0) == 0x80) ++byte;
        }
        out = text.substr(0, byte);
        return true;
    }
    // Verify-before-delete (Session) asks before every in-place edit: copy only the tail.
    bool textBeforeCursorTail(size_t maxChars, std::string &out) override {
        if (!ic_->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText)) return false;
        const auto &st = ic_->surroundingText();
        if (!st.isValid()) return false;
        const std::string &text = st.text();
        unsigned cursor = st.cursor();  // in characters
        size_t byte = 0;
        for (unsigned c = 0; c < cursor && byte < text.size(); ++c) {
            ++byte;
            while (byte < text.size() && (static_cast<unsigned char>(text[byte]) & 0xc0) == 0x80) ++byte;
        }
        size_t start = byte;
        for (size_t n = 0; start > 0 && n < maxChars; ++n) {
            --start;
            while (start > 0 && (static_cast<unsigned char>(text[start]) & 0xc0) == 0x80) --start;
        }
        out.assign(text, start, byte - start);
        return true;
    }
    // Other Fcitx5 Vietnamese addons guard the same way: an invalid surrounding text
    // cannot rule a selection out.
    bool hasSelection() override {
        if (!ic_->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText)) return false;
        const auto &st = ic_->surroundingText();
        return !st.isValid() || !st.selectedText().empty();
    }
    // Before a reach-back only (Session): GTK3 clients (fcitx5-gtk3: Firefox, Chromium, GTK3
    // apps) send anchor == cursor even with text selected — then PRIMARY against the caret.
    bool selectionAtCaret() override {
        if (!ic_->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText)) return false;
        const auto &st = ic_->surroundingText();
        if (!st.isValid()) return true;
        // Cheapest first (vt::selectionAtCaretProbe): no process spawn on the key path when
        // the host reports real anchors or the cached PRIMARY is not at the caret.
        bool scratch = false;
        bool &seen = anchorSeen_ ? *anchorSeen_ : scratch;
        std::string cached;
        const bool haveCache = cachedPrimary_ && cachedPrimary_(cached);
        // The tool lookup walks PATH: asked only when the cached PRIMARY is at the caret.
        return vt::selectionAtCaretProbeLazy(st.text(), st.cursor(), st.anchor(), seen,
                                             haveCache ? &cached : nullptr,
                                             [] { return vt::primarySelectionToolAvailable(); },
                                             [](std::string &p) { return vt::readPrimarySelection(p, 150); });
    }

private:
    fcitx::InputContext *ic_;
    CachedPrimary cachedPrimary_;
    bool *anchorSeen_;
    vt::x11edit::Queue *x11_;  // non-null while this field uses X11 key edits
    bool x11Live_ = false;     // a user's key press is being handled (x11Live … x11Finish)
    bool x11Kept_ = false;     // x11Text_ is the text of that key, not sent yet
    bool x11Sent_ = false;     // something else already went out through this client
    std::string x11Text_;
};

class VietTelexState final : public fcitx::InputContextProperty {
public:
    VietTelexState(VietTelexEngine *engine, fcitx::InputContext *ic);
    vt::Session session;
    fcitx::InputContext *ic;
    std::string appId;     // effective id (the GNOME focused app for "gnome-shell")
    std::string clientId;  // ic->program()
    bool stateLoaded = false;
    bool rememberState = true;  // AppPolicy.rememberState of the current field
    // The host reported anchor != cursor in this focus: its anchors are real, so no PRIMARY
    // probe before reach-backs (vt::selectionAtCaretProbe). Cleared at activation.
    bool anchorSeen = false;
    vt::PolicyCache policy;     // inputs of the field policy last applied (refreshFieldFlags)
    // no_underline = "forward-keys" on X11: the focused client runs fcitx5-gtk in sync mode
    // (checked once per focus), the policy chose key edits, and their ordering queue.
    vt::ClientSyncMode x11Sync = vt::ClientSyncMode::No;
    bool x11On = false;
    vt::x11edit::Queue x11;
    std::chrono::steady_clock::time_point x11Since;  // the edit on its way was sent (debug log)
    std::chrono::steady_clock::time_point x11BsDone;  // its last BackSpace press passed (debug log)
    bool x11BsDoneSet = false;
    int x11Events = 0;  // key events that came back for it, up to the commit (debug log)
    // Text tool result that arrived while this context had no focus (the tray menu took
    // it): committed on the next activation if still fresh.
    std::string pendingResult;
    std::chrono::steady_clock::time_point pendingUntil;
};

class VietTelexEngine final : public fcitx::InputMethodEngineV2 {
public:
    explicit VietTelexEngine(fcitx::Instance *instance)
        : instance_(instance), appState_(vt::appStatePath()),
          factory_([this](fcitx::InputContext &ic) { return new VietTelexState(this, &ic); }),
          runner_([this](std::function<void()> f) { dispatcher_.schedule(std::move(f)); }),
          hints_([this](std::function<void()> f) { dispatcher_.schedule(std::move(f)); }) {
        appState_.load();
        appState_.setDeferredSave(true);  // saved after the key event (onToggled), not inside it
        dispatcher_.attach(&instance_->eventLoop());
        instance_->inputContextManager().registerProperty("viettelexState", &factory_);
        modeAction_.setShortText(tr("Tiếng Việt"));
        modeAction_.connect<fcitx::SimpleAction::Activated>([this](fcitx::InputContext *ic) {
            if (!ic) return;
            auto *st = state(ic);
            FcitxClient client(ic);
            st->session.setVietnamese(!st->session.vietnamese(), client);
            onToggled(st, st->session.vietnamese());
        });
        instance_->userInterfaceManager().registerAction("viettelex-mode", &modeAction_);
        // "Công cụ…" → the six text tools (like macOS: VietTelex menu → Công cụ…).
        for (int i = 0; i < vt::kTextToolCount; ++i) {
            vt::TextTool tool = vt::textToolAt(i);
            auto &a = toolActions_[size_t(i)];
            a.connect<fcitx::SimpleAction::Activated>([this, tool](fcitx::InputContext *ic) {
                try {
                    if (ic) runTextTool(ic, tool);
                } catch (...) {
                }
            });
            instance_->userInterfaceManager().registerAction(std::string("viettelex-tool-") + vt::textToolId(tool),
                                                             &a);
            toolsMenu_.addAction(&a);
        }
        toolsAction_.setMenu(&toolsMenu_);
        instance_->userInterfaceManager().registerAction("viettelex-tools", &toolsAction_);
        // "Cài đặt…" opens the settings app, like the IBus property and the macOS menu.
        settingsAction_.setIcon("preferences-system");
        settingsAction_.connect<fcitx::SimpleAction::Activated>(
            [](fcitx::InputContext *) { fcitx::startProcess({"viettelex-settings"}); });
        instance_->userInterfaceManager().registerAction("viettelex-settings", &settingsAction_);
        updateLabels();
        if (watcher_.fd() >= 0) {
            ioEvent_ = instance_->eventLoop().addIOEvent(
                watcher_.fd(), fcitx::IOEventFlag::In,
                [this](fcitx::EventSourceIO *, int, fcitx::IOEventFlags) {
                    try {
                        if (watcher_.drain()) applySettingsToAll();
                    } catch (...) {
                    }
                    return true;
                });
        }
        // Our Vi/En hotkey (Ctrl+Space) is also Fcitx5's default trigger key, which is handled
        // before engines see keys. While VietTelex is the active IM, catch it first so it
        // toggles Việt/Anh inside VietTelex (remembered per app) instead of leaving the IM.
        hotkeyWatcher_ = instance_->watchEvent(
            fcitx::EventType::InputContextKeyEvent, fcitx::EventWatcherPhase::PreInputMethod,
            [this](fcitx::Event &e) {
                try {
                    auto &ke = static_cast<fcitx::KeyEvent &>(e);
                    auto *ic = ke.inputContext();
                    if (ke.isRelease() || instance_->inputMethod(ic) != "viettelex") return;
                    auto *st = state(ic);
                    vt::KeyEvent ev = toVt(ke);
                    if (!st->session.isToggleHotkey(ev)) return;
                    ensureAppState(st);
                    FcitxClient client(ic);
                    st->session.processKey(ev, client);
                    ke.filterAndAccept();
                } catch (...) {
                }
            });
        syncConfigFromSettings();
        g_pickCandidate = [this](fcitx::InputContext *ic) {
            try {
                if (!ic || instance_->inputMethod(ic) != "viettelex") return;
                FcitxClient client(ic, primaryCache(ic), &state(ic)->anchorSeen);
                state(ic)->session.chooseHint(client);
            } catch (...) {
            }
        };
        waylandSession_ = std::getenv("WAYLAND_DISPLAY") != nullptr;
        g_engine = this;
        g_x11Queue = [](fcitx::InputContext *ic) -> vt::x11edit::Queue * {
            auto *st = g_engine ? g_engine->state(ic) : nullptr;
            return st && st->x11On ? &st->x11 : nullptr;
        };
        gnomeSession_ = vt::gnome::isGnomeWaylandSession();
        // Watch focus changes from the start: gnome-shell refuses our own
        // GetRunningApplications (GNOME ≥ 41), so the monitor learns the focused app only from
        // the portal's call after a focus change. Started lazily, on the first gnome-shell
        // context, it missed every change before — with GTK_IM_MODULE=fcitx (GTK apps on the
        // dbus frontend) that is the first Chrome/Electron field, already focused: app stayed
        // "gnome-shell" and no_underline never applied.
        if (gnomeSession_) ensureGnomeMonitor();
    }

    ~VietTelexEngine() override {
        g_pickCandidate = nullptr;
        g_engine = nullptr;
        if (gnome_) gnome_->stop();  // joins; no callback runs after this
    }

    const vt::Settings &settings() const { return watcher_.settings(); }

    // VIETTELEX_DEBUG log (debug_log.h): header once, then the settings line when it changes.
    static vt::debuglog::Logger &debugLog() {
        static vt::debuglog::Logger log([](const std::string &l) { FCITX_INFO() << l; });
        return log;
    }
    void debugContext() {
        vt::debuglog::Frontend fe;
        fe.name = "fcitx5";
        fe.version = fcitx::Instance::version();
        const auto &group = instance_->inputMethodManager().currentGroup();
        fe.layouts = group.defaultLayout() + " [";
        bool first = true;
        for (const auto &item : group.inputMethodList()) {
            fe.layouts += (first ? "" : ",") + item.name();
            first = false;
        }
        fe.layouts += "]";
        fe.gnomeShell = gnome_ ? gnome_->shellMajor() : 0;
        debugLog().context(VT_VERSION, fe, settings());
    }

    // Session → helper (worker thread) → back here on the event loop.
    void submitHint(fcitx::InputContext *ic, const vt::HintRequest &r) {
        auto ref = ic->watch();
        uint64_t gen = r.gen;
        hints_.submit(r, [this, ref, gen](bool ok, const vt::CaretSuggestion &c) {
            try {
                auto *ic = ref.get();
                if (!ok || !ic || !ic->hasFocus() || instance_->inputMethod(ic) != "viettelex") return;
                FcitxClient client(ic);
                state(ic)->session.deliverHint(gen, c, client);
            } catch (...) {
            }
        });
    }
    bool hintsAvailable() const { return hints_.available(); }

    static vt::KeyEvent toVt(const fcitx::KeyEvent &event) {
        const fcitx::Key &key = event.key();
        vt::KeyEvent ev;
        ev.keysym = uint32_t(key.sym());
        ev.unicode = fcitx::Key::keySymToUnicode(key.sym());
        ev.release = event.isRelease();
        auto states = key.states();
        if (states.test(fcitx::KeyState::Shift)) ev.mods |= vt::VT_MOD_SHIFT;
        if (states.test(fcitx::KeyState::Ctrl)) ev.mods |= vt::VT_MOD_CTRL;
        if (states.test(fcitx::KeyState::Alt)) ev.mods |= vt::VT_MOD_ALT;
        if (states.test(fcitx::KeyState::Super) || states.test(fcitx::KeyState::Super2))
            ev.mods |= vt::VT_MOD_SUPER;
        return ev;
    }

    // Monotonic milliseconds for x11edit::Queue::sentAt / waitedTooLong.
    static long long x11Ms(std::chrono::steady_clock::time_point t) {
        return (long long)std::chrono::duration_cast<std::chrono::milliseconds>(t.time_since_epoch()).count();
    }
    static long long x11NowMs() { return x11Ms(std::chrono::steady_clock::now()); }

    static vt::x11edit::Key x11Key(const fcitx::KeyEvent &event) {
        vt::x11edit::Key k;
        k.sym = uint32_t(event.rawKey().sym());
        k.code = event.rawKey().code();
        k.states = uint32_t(event.rawKey().states());
        k.release = event.isRelease();
        return k;
    }

    // X11 key edits: our injected keys coming back, and user keys typed while they travel.
    // True = the key is dealt with (filtered or deliberately passed).
    bool x11Intercept(VietTelexState *st, fcitx::KeyEvent &event) {
        vt::x11edit::Key k = x11Key(event);
        if (!g_x11Orphans.empty()) {
            X11Keys *keys = X11Keys::forDisplay(st->ic->display());
            if (keys) k.code = vt::x11edit::markerCode(k.code, keys->sentinel(), keys->sentinel2());
            if (g_x11Orphans.take(k, keys ? keys->sentinel() : 0)) {
                event.filterAndAccept();
                return true;
            }
        }
        if (!st->x11On && !st->x11.busy()) return false;
        X11Keys *keys = X11Keys::forDisplay(st->ic->display());
        // The short form's second marker is the sentinel too, as far as the Queue goes.
        if (keys) k.code = vt::x11edit::markerCode(k.code, keys->sentinel(), keys->sentinel2());
        using V = vt::x11edit::Queue::Verdict;
        // The wait for our keys is bounded (x11edit::stalled). The clock is read only while
        // something of ours is out: nothing here for a key that meets an idle queue.
        const long long nowMs = st->x11.busy() ? x11NowMs() : 0;
        const bool waitOver = st->x11.busy() && st->x11.waitedTooLong(nowMs);
        const bool debug = vt::debuglog::enabled() && st->x11.busy();
        if (debug) ++st->x11Events;
        const V verdict = st->x11.onKey(k, keys ? keys->sentinel() : 0);
        if (debug && !st->x11BsDoneSet && st->x11.backspacesDone()) {
            st->x11BsDoneSet = true;
            st->x11BsDone = std::chrono::steady_clock::now();
        }
        switch (verdict) {
        case V::NotMine: return false;
        case V::Pass: return true;  // not filtered: the app gets it
        case V::Commit:
            event.filterAndAccept();
            g_x11Stalls = 0;  // our keys do come back here
            x11NoteEnd(st, "back");
            x11Commit(st->ic, st->x11, st->x11.takeText());
            x11Drain(st);
            x11NoteStart(st, false);
            return true;
        case V::Done:
            event.filterAndAccept();
            g_x11Stalls = 0;
            x11NoteEnd(st, "back");
            x11Drain(st);
            x11NoteStart(st, false);
            return true;
        case V::Swallow: event.filterAndAccept(); return true;
        case V::Hold:
            event.filterAndAccept();
            if (waitOver) x11Stalled(st, nowMs - st->x11.sentMs());
            return true;
        }
        return false;
    }

    // Our keys did not come back (x11edit::stalled, #197): stop waiting for them and hand the
    // user's held keys on, instead of keeping the field's keyboard dead until the focus moves.
    void x11Stalled(VietTelexState *st, long long waitedMs) {
        ++g_x11Stalls;
        // One line, also without VIETTELEX_DEBUG — counts and times only, no key, no text.
        // opened / bsLeft say which of our keys were lost: nothing came back (opened=0), the
        // BackSpaces (bsLeft > 0), or only the closing marker (opened=1 bsLeft=0).
        FCITX_WARN() << "VietTelex: x11 edit stalled kind=" << st->x11.kind() << " opened=" << int(st->x11.opened())
                     << " bsLeft=" << st->x11.backspacesLeft() << " held=" << st->x11.heldCount()
                     << " waited_ms=" << waitedMs
                     << (g_x11EditShort ? " x11Edit=short" : "") << " stalls=" << g_x11Stalls
                     << (g_x11Stalls >= kX11MaxStalls ? ": X11 key edits off until Fcitx5 restarts"
                                                      : ": preedit until the next focus");
        x11NoteEnd(st, "stalled");
        std::string text = st->x11.giveUp(g_x11Orphans);
        if (!text.empty()) x11Commit(st->ic, st->x11, text);
        {
            // The word in progress is not what the field shows (its last edit did not apply):
            // forgotten, as after a caret move. Nothing is committed in Direct mode.
            FcitxClient client(st->ic);
            st->session.finish(client, false);
        }
        // What took our keys once is likely still there: this focus goes on with the preedit
        // (x11CheckClient asks again at the next focus, up to kX11MaxStalls times).
        st->x11Sync = vt::ClientSyncMode::No;
        st->policy.invalidate();
        {
            FcitxClient client(st->ic);
            refreshFieldFlags(st, client);
        }
        x11Drain(st);
    }

    // Held user keys, in order, until one starts something new that has to come back first.
    void x11Drain(VietTelexState *st) {
        vt::x11edit::Key k;
        while (st->x11.nextHeld(k)) {
            const fcitx::Key key(fcitx::KeySym(k.sym), fcitx::KeyStates(k.states), k.code);
            const fcitx::Key norm = key.normalize();
            vt::KeyEvent ev;
            ev.keysym = uint32_t(norm.sym());
            ev.unicode = fcitx::Key::keySymToUnicode(norm.sym());
            auto states = norm.states();
            if (states.test(fcitx::KeyState::Shift)) ev.mods |= vt::VT_MOD_SHIFT;
            if (states.test(fcitx::KeyState::Ctrl)) ev.mods |= vt::VT_MOD_CTRL;
            if (states.test(fcitx::KeyState::Alt)) ev.mods |= vt::VT_MOD_ALT;
            if (states.test(fcitx::KeyState::Super) || states.test(fcitx::KeyState::Super2)) ev.mods |= vt::VT_MOD_SUPER;
            if (!k.raw) {
                FcitxClient client(st->ic);
                if (st->session.processKey(ev, client)) continue;
                if (st->x11.busy()) {  // it started an edit but is the app's: after that edit
                    st->x11.passAfter(k);
                    continue;  // nextHeld() is false until the edit is back
                }
            }
            // Not taken: the app must still get it, behind everything before it.
            if (ev.unicode >= 0x20 && ev.unicode != 0x7f && !(ev.mods & (vt::VT_MOD_CTRL | vt::VT_MOD_ALT | vt::VT_MOD_SUPER))) {
                x11Commit(st->ic, st->x11, fcitx::utf8::UCS4ToUTF8(ev.unicode));
            } else if (!st->x11On || !vt::x11edit::replayable(k)) {
                // Not typed again: a modifier / lock key (x11edit::replayable — the server has
                // its state, a fake tap would end it under the user's finger), and any key
                // after a stall (x11Stalled: our keys do not come back through this client).
            } else if (X11Keys *keys = X11Keys::forDisplay(st->ic->display()); keys && keys->replay(k.code)) {
                st->x11.replayInjected(k.code);  // the rest waits until it is back
            }
        }
    }

    // VIETTELEX_DEBUG (#197): how long injected keys take to come back through the app, and how
    // many user keys waited for them. Counts and times only.
    void x11NoteStart(VietTelexState *st, bool wasBusy) {
        if (wasBusy || !st->x11.busy()) return;
        st->x11Since = std::chrono::steady_clock::now();
        st->x11.sentAt(x11Ms(st->x11Since));
        st->x11BsDoneSet = false;
        st->x11Events = 0;
        if (vt::debuglog::enabled()) debugLog().line("x11 edit sent");
    }
    void x11NoteEnd(VietTelexState *st, const char *what) {
        if (!vt::debuglog::enabled()) return;
        const auto now = std::chrono::steady_clock::now();
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now - st->x11Since).count();
        // ev = key events that came back up to here; us = the same time in microseconds; gap_us =
        // since the last BackSpace press was let through: the app shows neither the old
        // characters nor the new ones for at most that long (-1 = not all BackSpaces came back).
        const auto us = std::chrono::duration_cast<std::chrono::microseconds>(now - st->x11Since).count();
        const long long gap =
            st->x11BsDoneSet ? std::chrono::duration_cast<std::chrono::microseconds>(now - st->x11BsDone).count() : -1;
        debugLog().line(std::string("x11 edit ") + what + " ms=" + std::to_string(ms) +
                        " held=" + std::to_string(st->x11.heldCount()) + " ev=" + std::to_string(st->x11Events) +
                        " us=" + std::to_string(us) + " gap_us=" + std::to_string(gap));
    }

    // Focus moved / field reset while keys are on their way: see Queue::abandon.
    void x11Abandon(VietTelexState *st) {
        if (!st->x11.busy()) return;
        x11NoteEnd(st, "abandoned");
        std::string text = st->x11.abandon(g_x11Orphans);
        if (!text.empty()) x11Commit(st->ic, st->x11, text);
    }

    // Keycode of the X11 edit marker for the debug log (0 = no injector).
    static int x11Sentinel(VietTelexState *st) {
        X11Keys *keys = st->x11On ? X11Keys::forDisplay(st->ic->display()) : nullptr;
        return keys ? keys->sentinel() : 0;
    }

    // Once per focus, only where no_underline could use X11 key edits.
    void x11CheckClient(VietTelexState *st) {
        st->x11Sync = vt::ClientSyncMode::No;
        if (settings().noUnderline == vt::NoUnderline::Off || waylandSession_) return;
        if (g_x11Stalls >= kX11MaxStalls) return;  // our keys keep getting lost here: preedit (x11Stalled)
        const char *fe = st->ic->frontend();
        if (!fe || std::string(fe) != "dbus" ||
            !st->ic->capabilityFlags().test(fcitx::CapabilityFlag::KeyEventOrderFix) || !vt::isChromiumApp(st->appId))
            return;
        if (X11Keys *keys = X11Keys::forDisplay(st->ic->display())) {
            const vt::x11edit::FocusOwner owner = keys->focusOwner();
            st->x11Sync = x11ClientSyncMode(owner.pid);
            if (vt::debuglog::enabled())  // pid and source only
                debugLog().line("x11 focus pid=" + std::to_string(owner.pid) + " via=" + std::to_string(int(owner.via)) +
                                " sync=" + std::to_string(int(st->x11Sync)));
        }
    }

    // MARK: InputMethodEngine

    void keyEvent(const fcitx::InputMethodEntry &, fcitx::KeyEvent &event) override {
        try {
            auto *ic = event.inputContext();
            auto *st = state(ic);
            ensureAppState(st);
            FcitxClient client(ic, primaryCache(ic), &state(ic)->anchorSeen);
            refreshFieldFlags(st, client);
            st->x11.keyEvent();
            struct X11EventDone {
                vt::x11edit::Queue &q;
                ~X11EventDone() { q.keyEventDone(); }
            } x11EventDone{st->x11};
            if (x11Intercept(st, event)) return;
            const bool x11WasBusy = st->x11.busy();
            vt::KeyEvent ev = toVt(event);
            if (st->session.isAddTonesHotkey(ev)) {
                // Consumed even when nothing is selected: the chord belongs to this tool.
                runTextTool(ic, vt::TextTool::AddTones);
                event.filterAndAccept();
                return;
            }
            // X11 key edits: keys and commits are two channels the client does not order with
            // each other — x11_key_edit.h "Keys and commits" (off: x11_key_after_commit = "raw").
            const bool x11Order = st->x11On && !g_x11KeyAfterCommitRaw && !event.isRelease();
            const vt::x11edit::Key xk = x11Key(event);
            const bool ctrlAltSuper = ev.mods & (vt::VT_MOD_CTRL | vt::VT_MOD_ALT | vt::VT_MOD_SUPER);
            const char *x11How = "";  // debug log
            if (x11Order) client.x11Live();
            const bool handled = st->session.processKey(ev, client);
            auto x11Sent = FcitxClient::X11Sent::Nothing;
            // The character the client's own fallback types for this key: from the raw keysym.
            if (x11Order) x11Sent = client.x11Finish(handled, xk, fcitx::Key::keySymToUnicode(event.rawKey().sym()), ctrlAltSuper);
            if (x11Sent == FcitxClient::X11Sent::OwnKey) {
                x11How = " x11=key";  // rule 1: not filtered, the key types its own letter
            } else if (handled) {
                event.filterAndAccept();
                if (x11Sent == FcitxClient::X11Sent::Marker) x11How = " x11=marker";  // rule 2
            } else if (!x11WasBusy && st->x11.busy() && !event.isRelease()) {
                // an X11 key edit started for a key the Session leaves to the app: after it
                st->x11.passAfter(xk);
                event.filterAndAccept();
            } else if (x11Order && st->x11.commitInFlight() && vt::x11edit::textBehindCommit(xk, ev.unicode, ctrlAltSuper)) {
                // rule 3: as a key it could land in front of text still on its way
                event.filterAndAccept();
                X11Keys *keys = X11Keys::forDisplay(ic->display());
                if (keys && keys->edit(0)) {
                    st->x11.begin(0, fcitx::utf8::UCS4ToUTF8(ev.unicode));
                } else {
                    x11Commit(ic, st->x11, fcitx::utf8::UCS4ToUTF8(ev.unicode));
                }
                x11How = " x11=text";
            }
            x11NoteStart(st, x11WasBusy);
            if (vt::debuglog::enabled()) {
                // Length only: the text before the caret is the user's (privacy contract).
                std::string before;
                bool ok = client.textBeforeCursorTail(24, before);
                debugLog().line("key " + vt::debuglog::keyLabel(ev.keysym) + " mode=" +
                                std::to_string(int(st->session.displayMode())) +
                                " dist=" + std::to_string(int(st->session.surroundingDistrusted())) +
                                " before=" + (ok ? std::to_string(before.size()) : std::string("?")) + x11How);
                // #163: why a re-edit / ⌫ re-open candidate did (not) reach back (no text).
                if (const char *note = st->session.reachBackNote()) debugLog().line(note);
            }
        } catch (...) {
            // never take fcitx5 down with us: the key simply reaches the app
        }
    }

    void activate(const fcitx::InputMethodEntry &, fcitx::InputContextEvent &event) override {
        try {
            auto *ic = event.inputContext();
            if (watcher_.changedOnDiskUnwatched()) applySettingsToAll();  // inotify fallback
            auto *st = state(ic);
            st->stateLoaded = false;
            st->anchorSeen = false;  // one context can serve several apps (GNOME Wayland)
            ensureAppState(st);
            st->session.focusIn();
            // viettelex-text-tools installed after this context was created: hints from now on.
            if (!st->session.hasHintSink() && hintsAvailable())
                st->session.setHintSink([this, ic](const vt::HintRequest &r) { submitHint(ic, r); });
            ic->statusArea().addAction(fcitx::StatusGroup::InputMethod, &modeAction_);
            updateToolsAction(ic);
            updateAction(st);
            commitPendingResult(st);
        } catch (...) {
        }
    }

    void deactivate(const fcitx::InputMethodEntry &entry, fcitx::InputContextEvent &event) override {
        reset(entry, event);
    }

    void reset(const fcitx::InputMethodEntry &, fcitx::InputContextEvent &event) override {
        try {
            auto *ic = event.inputContext();
            auto *st = state(ic);
            FcitxClient client(ic);
            // The client preedit is ALREADY committed — committing again types the word twice:
            // - FocusOut: by Fcitx5, or by the client when it has ClientUnfocusCommit;
            // - Reset from a ClientUnfocusCommit client (fcitx5-gtk2/3/4, fcitx5-qt): its reset
            //   commits the preedit before sending Reset — a click in Ptyxis/VTE gave "thửthử".
            // Any other reset (IM switch, Wayland / IBus-frontend clients, preedit shown in the
            // panel): commit it ourselves so it is not lost.
            // Both of those commit only the CLIENT preedit (Fcitx5 5.0.14 … master, instance.cpp
            // FocusOut/ReservedFirst: `inputPanel().clientPreedit().toStringForCommit()`). Without
            // CapabilityFlag::Preedit the word is in the PANEL preedit (FcitxClient::setPreedit)
            // and nobody else commits it — so we do, also on focus-out.
            const auto &caps = ic->capabilityFlags();
            const bool clientPreedit = caps.test(fcitx::CapabilityFlag::Preedit);
            bool clientCommits = caps.test(fcitx::CapabilityFlag::ClientUnfocusCommit) && clientPreedit;
            bool alreadyCommitted =
                (event.type() == fcitx::EventType::InputContextFocusOut && clientPreedit) ||
                (event.type() == fcitx::EventType::InputContextReset && clientCommits);
            x11Abandon(st);
            st->session.finish(client, !alreadyCommitted);
        } catch (...) {
        }
    }

    std::string subMode(const fcitx::InputMethodEntry &, fcitx::InputContext &ic) override {
        return tr(state(&ic)->session.vietnamese() ? "Tiếng Việt" : "English");
    }

    // Tray / panel icon follows Việt/Anh like the macOS menu bar: Vᴛ or E
    // (linux/packaging/data/icons — Scripts/make_linux_status_icons.swift).
    std::string subModeIconImpl(const fcitx::InputMethodEntry &, fcitx::InputContext &ic) override {
        return state(&ic)->session.vietnamese() ? "viettelex" : "viettelex-off";
    }
    std::string subModeLabelImpl(const fcitx::InputMethodEntry &, fcitx::InputContext &ic) override {
        return state(&ic)->session.vietnamese() ? "Vᴛ" : "E";
    }

    // MARK: config (Fcitx5 config UI → config.toml; the watcher then applies it)

    const fcitx::Configuration *getConfig() const override { return &config_; }

    void setConfig(const fcitx::RawConfig &raw) override {
        config_.load(raw, true);
        std::string text;
        vt::readFile(vt::configPath(), text);
        auto b = [](bool v) { return std::string(v ? "true" : "false"); };
        text = vt::setConfigValue(text, "typing", "input_method", *config_.vni ? "\"vni\"" : "\"telex\"");
        text = vt::setConfigValue(text, "typing", "spell_check", b(*config_.spellCheck));
        text = vt::setConfigValue(text, "typing", "auto_restore", b(*config_.autoRestore));
        text = vt::setConfigValue(text, "typing", "free_marking", b(*config_.freeMarking));
        text = vt::setConfigValue(text, "typing", "modern_tone", b(*config_.modernTone));
        text = vt::setConfigValue(text, "typing", "quick_telex", b(*config_.quickTelex));
        text = vt::setConfigValue(text, "general", "display_mode",
                                  *config_.surroundingMode ? "\"surrounding\"" : "\"preedit\"");
        text = vt::setConfigValue(text, "general", "per_app_state", b(*config_.perAppState));
        text = vt::setConfigValue(text, "general", "preedit_underline", b(*config_.preeditUnderline));
        if (!vt::writeFileAtomic(vt::configPath(), text)) {
            // Read-only / full ~/.config: nothing changed — show the real values again
            // instead of pretending the dialog's choice took effect.
            FCITX_WARN() << "VietTelex: cannot write " << vt::configPath();
            syncConfigFromSettings();
            return;
        }
        applySettingsToAll();  // don't wait for inotify
    }

    void reloadConfig() override { applySettingsToAll(); }

    VietTelexState *state(fcitx::InputContext *ic) { return ic->propertyFor(&factory_); }

    void onToggled(VietTelexState *st, bool vi) {
        // In memory only (appState_ defers its save): the key event of the hotkey is answered
        // and the indicator updated first; the file write (fsync) and the sound (a shell
        // spawn) follow from the event loop.
        if (settings().perAppState && st->rememberState) appState_.set(st->appId, vi);
        updateAction(st);
        st->ic->updateUserInterface(fcitx::UserInterfaceComponent::StatusArea);
        const bool sound = settings().switchSound;  // the user switched (hotkey / menu)
        if (!sound && !appState_.dirty()) return;
        dispatcher_.schedule([this, vi, sound] {
            try {
                appState_.flush();
                if (sound) vt::playSwitchSound(vi);
            } catch (...) {
            }
        });
    }

private:
#if defined(VT_HAVE_FCITX_CLIPBOARD)
    // Declared before its first use: the loader's return type is deduced (auto).
    FCITX_ADDON_DEPENDENCY_LOADER(clipboard, instance_->addonManager());
#endif

    // PRIMARY from the clipboard addon's in-process cache (no IPC); false = no addon. The
    // cache keeps the last text after the app drops the selection (GTK3 entry: select, then
    // End) — so a cached hit at the caret is confirmed with a short external read when a
    // tool exists (vt::selectionAtCaretProbe); a miss costs nothing.
    FcitxClient::CachedPrimary primaryCache(fcitx::InputContext *ic) {
#if defined(VT_HAVE_FCITX_CLIPBOARD)
        return [this, ic](std::string &out) {
            auto *clip = clipboard();
            if (!clip) return false;
            out = clip->call<fcitx::IClipboard::primary>(ic);
            return true;
        };
#else
        (void)ic;
        return {};
#endif
    }

    void ensureAppState(VietTelexState *st) {
        if (st->stateLoaded) return;
        st->stateLoaded = true;
        st->clientId = vt::normalizeAppId(st->ic->program());
        st->appId = effectiveAppId(st->clientId);
        const auto &s = settings();
        FcitxClient client(st->ic);
        bool vi = s.perAppState ? appState_.vietnamese(st->appId, s.defaultVietnamese) : s.defaultVietnamese;
        st->session.setVietnamese(vi, client);
        st->policy.invalidate();  // new focus: resolve and apply the policy once more
        x11CheckClient(st);
        refreshFieldFlags(st, client);
    }

    // GNOME Wayland + a shared "gnome-shell" context (Fcitx5 < 5.1.22 — newer ones name
    // the app themselves): started on first sight, then signal-driven.
    std::string effectiveAppId(const std::string &clientId) {
        if (!gnomeSession_ || !vt::gnome::isSharedShellClientId(clientId)) return clientId;
        ensureGnomeMonitor();
        return gnome_->resolve(clientId);
    }

    void ensureGnomeMonitor() {
        if (gnome_) return;
        gnome_ = std::make_unique<vt::GnomeAppMonitor>();
        gnome_->setOnChange([this] { dispatcher_.schedule([this] { onGnomeFocusChanged(); }); });
        gnome_->start();
    }

    void onGnomeFocusChanged() {
        try {
            instance_->inputContextManager().foreach([this](fcitx::InputContext *ic) {
                if (!ic->hasFocus() || instance_->inputMethod(ic) != "viettelex") return true;
                auto *st = state(ic);
                if (!st->stateLoaded || !vt::gnome::isSharedShellClientId(st->clientId)) return true;
                std::string id = gnome_->resolve(st->clientId);
                if (id == st->appId) return true;
                st->appId = id;
                FcitxClient client(ic);
                // Vi/En memory of the new app; never flipped under a word being typed.
                if (!st->session.composing()) {
                    const auto &s = settings();
                    st->session.setVietnamese(
                        s.perAppState ? appState_.vietnamese(id, s.defaultVietnamese) : s.defaultVietnamese, client);
                }
                refreshFieldFlags(st, client);
                updateAction(st);
                ic->updateUserInterface(fcitx::UserInterfaceComponent::StatusArea);
                return true;
            });
        } catch (...) {
        }
    }

    // Password fields, [app_modes] and surrounding capability can change per focus. Called
    // before every key: the policy is resolved again only when one of its inputs changed.
    void refreshFieldFlags(VietTelexState *st, FcitxClient &client) {
        auto caps = st->ic->capabilityFlags();
        // Proven = advertised AND the client actually sent a valid text for this field.
        bool surrounding = caps.test(fcitx::CapabilityFlag::SurroundingText) && st->ic->surroundingText().isValid();
        const int shellMajor = gnome_ ? gnome_->shellMajor() : 0;
        if (st->policy.unchanged(st->appId, watcher_.generation(), uint64_t(caps.toInteger()), surrounding,
                                 shellMajor, st->ic->frontend() ? st->ic->frontend() : "", st->ic->program()))
            return;
        vt::FieldHints field;
        field.terminal = caps.test(fcitx::CapabilityFlag::Terminal);
        field.urlOrEmail = caps.test(fcitx::CapabilityFlag::Url) || caps.test(fcitx::CapabilityFlag::Email);
        field.numeric = caps.test(fcitx::CapabilityFlag::Digit) || caps.test(fcitx::CapabilityFlag::Number) ||
                        caps.test(fcitx::CapabilityFlag::Dialable);
        field.sensitive = caps.test(fcitx::CapabilityFlag::Sensitive);
        field.x11Sync = st->x11Sync;
        // "ibus" frontend: gnome-shell's own context (GNOME Wayland) vs any other IBus client.
        field.host = vt::fcitxClientHost(st->ic->frontend() ? st->ic->frontend() : "",
                                         caps.test(fcitx::CapabilityFlag::KeyEventOrderFix), st->ic->program(),
                                         gnomeSession_);
        // gnome-shell turns our forwarded keys into mutter events — dropped by mutter 50.
        if (field.host == vt::ClientHost::FcitxGnomeWayland)
            field.forwardedKeysDropped = !vt::gnome::mutterDeliversForwardedKeys(gnome_ ? gnome_->shellMajor() : 0);
        auto policy = vt::resolveAppPolicy(st->appId, settings(), surrounding, field);
        st->rememberState = policy.rememberState;
        bool password = caps.test(fcitx::CapabilityFlag::Password);
        st->session.setPassthrough(password || policy.off || policy.passthrough, client);
        st->session.setDisplayMode(policy.mode, client);
        st->session.setDeleteWithKeys(policy.deleteWithKeys);
        st->x11On = policy.x11KeyEdit;
        if (!st->x11On) x11Abandon(st);
        st->session.setSurroundingEdits(policy.allowSurroundingEdits);
        // Auto text (period / capitals / quotes / prediction): never in terminals, code
        // editors, URL / e-mail fields; text start counts as a sentence start only multi-line.
        st->session.setAutoTextAllowed(vt::autotext::appAllowed(st->appId) && !field.terminal && !field.urlOrEmail);
        // Email-domain suggestion (part of word_prediction): e-mail / URL fields included.
        st->session.setEmailDomainsAllowed(vt::autotext::appAllowed(st->appId) && !field.terminal);
        st->session.setMultiline((caps.toInteger() & kCapMultiline) != 0);
        // VIETTELEX_DEBUG=1 in Fcitx5's environment: why a field got its mode (journal / stderr).
        if (vt::debuglog::enabled()) {
            debugContext();
            const char *fe = st->ic->frontend();
            debugLog().line("field program=" + st->ic->program() + " app=" + st->appId + " fe=" + (fe ? fe : "") +
                            " host=" + std::to_string(int(field.host)) +
                            " sCap=" + std::to_string(int(caps.test(fcitx::CapabilityFlag::SurroundingText))) +
                            " sValid=" + std::to_string(int(st->ic->surroundingText().isValid())) +
                            " keysDropped=" + std::to_string(int(field.forwardedKeysDropped)) +
                            " term=" + std::to_string(int(field.terminal)) + " url=" +
                            std::to_string(int(field.urlOrEmail)) + " mode=" + std::to_string(int(policy.mode)) +
                            " delKeys=" + std::to_string(int(policy.deleteWithKeys)) +
                            " x11Sync=" + std::to_string(int(st->x11Sync)) + " x11Keys=" + std::to_string(int(st->x11On)) +
                            " sentinel=" + std::to_string(x11Sentinel(st)) + (g_x11EditShort ? " x11Edit=short" : "") +
                            (g_x11KeyAfterCommitRaw ? " x11KeyAfterCommit=raw" : ""));
        }
    }

    void applySettingsToAll() {
        const auto &s = watcher_.reload();
        syncConfigFromSettings();
        updateLabels();
        if (vt::debuglog::enabled()) debugContext();  // settings line, only when it changed
        instance_->inputContextManager().foreach([this, &s](fcitx::InputContext *ic) {
            auto *st = state(ic);
            st->session.applySettings(s);
            if (ic->hasFocus() && instance_->inputMethod(ic) == "viettelex") {
                updateToolsAction(ic);
                updateAction(st);
                ic->updateUserInterface(fcitx::UserInterfaceComponent::StatusArea);
            }
            return true;
        });
    }

    bool english() const { return vt::isEnglishUi(settings().uiLanguage); }
    std::string tr(const char *vi) const { return vt::uiText(vi, english()); }

    void updateLabels() {
        toolsAction_.setShortText(tr("Công cụ…"));
        toolsAction_.setLongText(tr("Công cụ văn bản cho chữ đang bôi đen"));
        for (int i = 0; i < vt::kTextToolCount; ++i)
            toolActions_[size_t(i)].setShortText(vt::textToolLabel(vt::textToolAt(i), english()));
        settingsAction_.setShortText(tr("Cài đặt…"));
        settingsAction_.setLongText(tr("Mở VietTelex Settings"));
    }

    // "Hiện công cụ văn bản trong menu" (and only when the helper is installed); "Cài đặt…"
    // always comes last.
    void updateToolsAction(fcitx::InputContext *ic) {
        auto &area = ic->statusArea();
        area.removeAction(&toolsAction_);
        area.removeAction(&settingsAction_);
        if (settings().textToolsMenu && vt::textToolAvailable())
            area.addAction(fcitx::StatusGroup::InputMethod, &toolsAction_);
        area.addAction(fcitx::StatusGroup::InputMethod, &settingsAction_);
    }

    // MARK: text tools (Công cụ…) — see linux/common/include/viettelex/text_tools.h

    void runTextTool(fcitx::InputContext *ic, vt::TextTool tool) {
        auto *st = state(ic);
        ensureAppState(st);
        auto caps = ic->capabilityFlags();
        // Password / sensitive fields: never read them. Terminals: typing over a selection
        // replaces nothing there — the result would land at the prompt.
        if (caps.test(fcitx::CapabilityFlag::Password) || caps.test(fcitx::CapabilityFlag::Sensitive) ||
            caps.test(fcitx::CapabilityFlag::Terminal) || vt::isTerminalApp(st->appId) || runner_.busy())
            return;
        FcitxClient client(ic);
        st->session.finish(client, true);
        vt::TextToolRunner::Source source;
        const auto &sur = ic->surroundingText();
        std::string primary;
#if defined(VT_HAVE_FCITX_CLIPBOARD)
        if (auto *clip = clipboard()) primary = clip->call<fcitx::IClipboard::primary>(ic);
#endif
        if (caps.test(fcitx::CapabilityFlag::SurroundingText) && sur.isValid()) {
            // The app reports its text: its selection is authoritative.
            std::string sel = sur.selectedText();
            if (!sel.empty()) {
                source = [sel](std::string &out) {
                    out = sel;
                    return true;
                };
            } else {
                // No selection reported — GTK3 never reports one (no anchor): PRIMARY, but
                // only when it touches the caret, else nothing to do.
                source = [text = sur.text(), cursor = sur.cursor(), primary](std::string &out) {
                    std::string p = primary;
                    if (p.empty() && !vt::readPrimarySelection(p)) return false;
                    if (!vt::primaryAdjacentToCursor(text, cursor, p)) return false;
                    out = std::move(p);
                    return true;
                };
            }
        } else if (!primary.empty()) {
            source = [primary](std::string &out) {
                out = primary;
                return true;
            };
        } else {
            source = [](std::string &out) { return vt::readPrimarySelection(out); };
        }
        auto ref = ic->watch();
        runner_.start(tool, std::move(source),
                      [this, ref](bool changed, const std::string &input, const std::string &result) {
                          try {
                              onToolResult(ref.get(), changed, input, result);
                          } catch (...) {
                          }
                      });
    }

    void onToolResult(fcitx::InputContext *ic, bool changed, const std::string &input, const std::string &result) {
        if (!ic || !changed) return;
        auto *st = state(ic);
        // The selection changed while the helper ran: never overwrite something else.
        const auto &sur = ic->surroundingText();
        if (ic->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText) && sur.isValid() &&
            !sur.selectedText().empty() && sur.selectedText() != input)
            return;
        if (ic->hasFocus()) {
            commitToolResult(st, result);
        } else {
            st->pendingResult = result;
            st->pendingUntil = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        }
    }

    void commitToolResult(VietTelexState *st, const std::string &result) {
        FcitxClient client(st->ic);
        st->session.finish(client, true);
        // Typing over the selection replaces it (GTK, Qt, Chromium, LibreOffice…).
        if (st->x11On) x11Commit(st->ic, st->x11, result);
        else st->ic->commitString(result);
        st->session.focusIn();  // the text around the caret changed: forget the old word context
    }

    void commitPendingResult(VietTelexState *st) {
        if (st->pendingResult.empty()) return;
        std::string r;
        r.swap(st->pendingResult);
        if (std::chrono::steady_clock::now() <= st->pendingUntil) commitToolResult(st, r);
    }

    void syncConfigFromSettings() {
        const auto &s = settings();
        config_.vni.setValue(s.vni);
        config_.surroundingMode.setValue(s.displayMode == vt::DisplayMode::Surrounding);
        config_.preeditUnderline.setValue(s.preeditUnderline);
        g_preeditUnderline = s.preeditUnderline;
        g_x11EditShort = s.x11EditShort;
        g_x11KeyAfterCommitRaw = s.x11KeyAfterCommitRaw;
        config_.spellCheck.setValue(s.spellCheck);
        config_.autoRestore.setValue(s.autoRestore);
        config_.freeMarking.setValue(s.freeMarking);
        config_.modernTone.setValue(s.modernTone);
        config_.quickTelex.setValue(s.quickTelex);
        config_.perAppState.setValue(s.perAppState);
    }

    void updateAction(VietTelexState *st) {
        bool vi = st->session.vietnamese();
        modeAction_.setShortText(tr(vi ? "Tiếng Việt" : "English"));
        modeAction_.setLongText(tr(vi ? "Đang gõ tiếng Việt — bấm để chuyển sang English"
                                      : "Đang gõ English — bấm để chuyển sang tiếng Việt"));
        modeAction_.setIcon(vi ? "viettelex" : "viettelex-off");
        modeAction_.update(st->ic);
    }

    fcitx::Instance *instance_;
    vt::SettingsWatcher watcher_;
    vt::AppStateStore appState_;
    fcitx::FactoryFor<VietTelexState> factory_;
    fcitx::SimpleAction modeAction_;
    fcitx::SimpleAction toolsAction_;
    fcitx::Menu toolsMenu_;
    fcitx::SimpleAction settingsAction_;
    std::array<fcitx::SimpleAction, vt::kTextToolCount> toolActions_;
    std::unique_ptr<fcitx::EventSourceIO> ioEvent_;
    std::unique_ptr<fcitx::HandlerTableEntry<fcitx::EventHandler>> hotkeyWatcher_;
    VietTelexConfig config_;
    bool gnomeSession_ = false;
    bool waylandSession_ = false;  // X11 key edits only on an X11 session
    fcitx::EventDispatcher dispatcher_;               // declared before gnome_: outlives it
    std::unique_ptr<vt::GnomeAppMonitor> gnome_;
    vt::TextToolRunner runner_;                       // after dispatcher_: destroyed before it
    vt::HintService hints_;                           // after dispatcher_: destroyed before it
};

VietTelexState::VietTelexState(VietTelexEngine *engine, fcitx::InputContext *ic_) : ic(ic_) {
    session.applySettings(engine->settings());
    session.onToggle = [engine, this](bool vi) { engine->onToggled(this, vi); };
    if (engine->hintsAvailable())
        session.setHintSink([engine, this](const vt::HintRequest &r) { engine->submitHint(ic, r); });
}

class VietTelexFactory final : public fcitx::AddonFactory {
public:
    fcitx::AddonInstance *create(fcitx::AddonManager *manager) override {
        return new VietTelexEngine(manager->instance());
    }
};

}  // namespace

FCITX_ADDON_FACTORY(VietTelexFactory);
