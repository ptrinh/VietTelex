// omnibox_guess.h — "the caret is probably in the browser's address bar", for the hook when
// no TIP tells it (#225, 2026-12). Pure, header-only; unit-tested on any OS.
//
// The installed build knows a Chromium address bar from the TIP (IS_URL, #173) and types its
// replaces there as U+202F, Backspace x (N + 1), text (direct_policy.h usesPlaceholderEdit):
// with an inline autocomplete suggestion selected after the caret, a plain first Backspace
// only removes the suggestion. The portable build has no TIP, and an explicit hook rule on a
// browser keeps the TIP out: the hook sent plain Backspaces there. Field report (portable,
// address bar with a suggestion showing): VNI "tuoi6" -> "tuoôi", "tuoi3" -> "tuoỏi", Telex
// "tuooir" -> "tuoổi".
//
// The hook cannot ask the browser where the focus is: UI Automation / MSAA switch the
// browser's accessibility mode on (never done here), a Chromium window has no Win32 caret,
// and its caret WinEvents come from the top-level window for the address bar and the page
// alike. Typing the placeholder everywhere is not an option either: page fields may refuse
// or rewrite it (a full maxlength, input filters, editors that act on whitespace) and the
// extra Backspace would then eat a letter.
//
// So the hook GUESSES from what the user did, using only what the window manager shows:
//   on    a mouse press on the foreground browser window, OUTSIDE its web content (the
//         visible Chrome_RenderWidgetHostHWND children), while the pointer is the system
//         I-beam: a text field of the browser's own UI. (A press whose pointer was not the
//         I-beam yet is looked at once more at the first key, if the pointer did not move.)
//         A press that brought the browser window to the front counts the same way.
//   on    Ctrl+L / Alt+D, and Ctrl+T (a new tab opens with the address bar focused; the
//         browser keeps that shortcut from the page), in a window that has a toolbar strip
//         above its web content.
//   off   Enter, Tab, Esc, any other shortcut or function key, any other mouse press,
//         another window in front, the hook not typing.
// Wrong guesses: "off" in the address bar is the old behaviour (a doubled letter while a
// suggestion shows): the new-tab BUTTON, a browser window that just opened, F6, coming back
// with Alt+Tab leave no evidence the hook may use. "on" outside it means the placeholder sequence in another field: in
// the browser's own text fields (find bar, bookmark name) it types and deletes exactly;
// in a page it needs a page that took Ctrl+L / Alt+D for itself — code editors and
// terminals, which take any character.
#pragma once
#include <cstddef>
#include <cstdint>

#include "keymap.h"

namespace vtx::app {

struct Px {
    long x = 0, y = 0;
};
struct PxRect {
    long left = 0, top = 0, right = 0, bottom = 0;
    bool has(Px p) const { return p.x >= left && p.x < right && p.y >= top && p.y < bottom; }
    bool empty() const { return right <= left || bottom <= top; }
};

// Is `p` on the browser's own UI? Inside the window and outside every web-content rect
// (`content`: the visible Chrome_RenderWidgetHostHWND children — the page, a side panel,
// docked DevTools). A window showing no web content at all is not a browser window we know.
inline bool onBrowserUi(const PxRect& window, const PxRect* content, size_t n, Px p) {
    if (!window.has(p)) return false;
    bool any = false;
    for (size_t i = 0; i < n; ++i) {
        if (content[i].empty()) continue;
        any = true;
        if (content[i].has(p)) return false;
    }
    return any;
}

// Height in pixels of the browser's strip (tabs + toolbar) above its web content; 0 when
// there is no web content or it starts at / above the window's top (fullscreen).
inline long toolbarStripPx(const PxRect& window, const PxRect* content, size_t n) {
    bool any = false;
    long top = 0;
    for (size_t i = 0; i < n; ++i) {
        if (content[i].empty()) continue;
        if (!any || content[i].top < top) top = content[i].top;
        any = true;
    }
    return any && top > window.top ? top - window.top : 0;
}

// A tabbed browser window's strip (tabs + toolbar, or the toolbar alone) is at least this
// tall; an installed web app's title bar and a fullscreen window are not. In DIPs.
constexpr long kMinToolbarStripDip = 44;
inline bool hasToolbarStrip(long stripPx, unsigned dpi) {
    return dpi != 0 && stripPx * 96 >= kMinToolbarStripDip * static_cast<long>(dpi);
}

enum class OmniboxKey : uint8_t {
    Keep,   // typing, editing, moving within the field, modifiers
    Focus,  // the browser's "go to the address bar" shortcut
    Leave,  // the focus may be anywhere after it
};

// What a key (down) says about the address bar. `m`: the modifiers held, this key excluded.
inline OmniboxKey omniboxKeyEffect(uint32_t vkCode, const Modifiers& m) {
    if (isModifierVk(vkCode)) return OmniboxKey::Keep;
    if (m.win) return OmniboxKey::Leave;
    if (m.ctrl && m.alt) return OmniboxKey::Leave;  // AltGr / a shortcut: unknown
    if (m.ctrl || m.alt) {
        if (!m.shift && m.ctrl && vkCode == 'L') return OmniboxKey::Focus;
        if (!m.shift && m.alt && vkCode == 'D') return OmniboxKey::Focus;
        // A new tab starts in the address bar. Tabbed windows never give Ctrl+T to the page
        // (a window without the toolbar strip — an installed web app — may: see key()).
        if (!m.shift && m.ctrl && vkCode == 'T') return OmniboxKey::Focus;
        if (m.alt) return OmniboxKey::Leave;  // Alt+Left, Alt+Enter, menus...
        // Editing shortcuts that stay in the field (Ctrl, Ctrl+Shift).
        switch (vkCode) {
            case 'A': case 'C': case 'V': case 'X': case 'Z': case 'Y':
            case vk::Left: case vk::Right: case vk::Home: case vk::End:
            case vk::Back: case vk::Delete: case vk::Insert:
                return OmniboxKey::Keep;
            default: return OmniboxKey::Leave;
        }
    }
    switch (classifyKey(vkCode, m).kind) {
        case KeyKind::Char:
        case KeyKind::Backspace:
        case KeyKind::Navigation:  // arrows walk the suggestions / the text
        case KeyKind::Modifier:
            return OmniboxKey::Keep;
        default:
            return OmniboxKey::Leave;  // Enter, Tab, Esc, F-keys, anything unknown
    }
}

class OmniboxGuess {
public:
    // The pointer may drift this far between a press and the first key after it.
    static constexpr long kPressSlopPx = 6;

    // A mouse button went down. `browserUi`: on the foreground browser window, outside its
    // web content (onBrowserUi). `ibeam`: the pointer is the system I-beam.
    void press(bool browserUi, bool ibeam, Px at) {
        on_ = browserUi && ibeam;
        pending_ = browserUi && !ibeam;
        at_ = at;
    }
    // A press on the browser's UI whose pointer was not the I-beam (the browser had not
    // handled the pointer's move yet): the first key after it asks for the pointer again.
    bool wantsPointer() const { return pending_; }
    void pointerAtFirstKey(bool ibeam, Px now) {
        if (!pending_) return;
        pending_ = false;
        on_ = ibeam && closeTo(now.x, at_.x) && closeTo(now.y, at_.y);
    }
    // A key went down. `toolbar`: the window has a toolbar strip (hasToolbarStrip); only
    // asked for OmniboxKey::Focus.
    void key(OmniboxKey e, bool toolbar) {
        if (e == OmniboxKey::Keep) return;
        pending_ = false;
        on_ = e == OmniboxKey::Focus && toolbar;
    }
    // Another window in front, the hook not typing, input the hook cannot account for.
    void clear() { on_ = pending_ = false; }
    bool on() const { return on_; }

private:
    static bool closeTo(long a, long b) { return (a > b ? a - b : b - a) <= kPressSlopPx; }
    bool on_ = false;
    bool pending_ = false;
    Px at_;
};

// A click on a browser window in the background brings it to the front; the hook learns of
// the new foreground window a moment AFTER that press. A press this recent is taken for the
// one that did it (and is then judged like any press on that window).
// `onThisWindow`: the window under the pointer WHEN the button went down was this browser
// window — not another window above it that the press closed (a dialog's button over the
// browser's toolbar).
constexpr uint32_t kActivationPressMs = 1000;
inline bool pressActivatedWindow(uint32_t pressTick, uint32_t nowTick, bool onThisWindow) {
    return onThisWindow && nowTick - pressTick <= kActivationPressMs;  // tick counts wrap: unsigned difference
}

// Windows whose hook typing may use the guess: a Chromium browser's own top-level window
// (app_policy.h isChromiumNativeOmniboxBrowser decides the exe), and only when no TIP said
// what the field is. `windowClass`: of the foreground window.
inline bool isChromiumBrowserWindowClass(const char* windowClass) {
    static const char kPrefix[] = "Chrome_WidgetWin_";
    if (!windowClass) return false;
    for (size_t i = 0; kPrefix[i]; ++i)
        if (windowClass[i] != kPrefix[i]) return false;
    return true;
}
inline const char* kChromiumContentClass() { return "Chrome_RenderWidgetHostHWND"; }

}  // namespace vtx::app
