// settings_scroll.h — keyboard scrolling of the Settings page (app/src/settings_window.cpp),
// as a pure function of the key, what has the focus and the scroll state. Portable and
// unit-tested (tests/settings_pages_tests.cpp).
//
// 2026-12 report: Page Down / Page Up did nothing in the Settings window (the page handled
// only the mouse wheel and its scroll bar). Like a Windows settings page:
//   * Page Up / Page Down scroll one page (less a line of overlap), Home / End (with or
//     without Ctrl) go to the top / bottom — unless the focus is a control that uses those
//     keys itself (an edit box, a combo box — open or closed — a list): never stolen;
//   * Up / Down scroll one line only when no control has the focus (the page, the window,
//     after a click on an empty area). On a switch or a button they keep their dialog
//     meaning (focus moves to the next / previous control, which is then scrolled into
//     view: revealScroll);
//   * Alt or Shift with any of them: not ours.
#pragma once
#include <algorithm>

namespace vtx::app {

enum class ScrollKey { PageUp, PageDown, Home, End, Up, Down, Other };

// What has the keyboard focus in the Settings window.
enum class ScrollFocus {
    None,    // no control: the page, the window, the navigation column
    Button,  // a switch, a push / link / expander button, an icon tile
    Owner,   // a control that uses those keys itself: edit, combo box, list view, list box
};

constexpr int kNoScroll = -1;

inline int clampScroll(int pos, int viewH, int contentH) {
    const int maxScroll = std::max(0, contentH - viewH);
    return std::max(0, std::min(pos, maxScroll));
}

// The new scroll position for this key, or kNoScroll when the key is not the page's (the
// focused control or the dialog manager gets it). `line` = one line step (px).
inline int keyScroll(ScrollKey key, bool ctrl, bool altOrShift, ScrollFocus focus, int scroll, int viewH,
                     int contentH, int line) {
    if (key == ScrollKey::Other || altOrShift || focus == ScrollFocus::Owner) return kNoScroll;
    const int page = std::max(line, viewH - line);
    int pos;
    switch (key) {
        case ScrollKey::PageUp:
        case ScrollKey::PageDown:
            if (ctrl) return kNoScroll;  // Ctrl+PgUp/PgDn: tab switching elsewhere, not a scroll
            pos = key == ScrollKey::PageUp ? scroll - page : scroll + page;
            break;
        case ScrollKey::Home: pos = 0; break;
        case ScrollKey::End: pos = contentH; break;
        case ScrollKey::Up:
        case ScrollKey::Down:
            if (ctrl || focus != ScrollFocus::None) return kNoScroll;
            pos = key == ScrollKey::Up ? scroll - line : scroll + line;
            break;
        default: return kNoScroll;
    }
    return clampScroll(pos, viewH, contentH);
}

// Scroll that shows a control spanning [top, bottom) in page coordinates (before scrolling)
// with `margin` around it — the smallest move; a control taller than the view shows its
// top. Unchanged when it is already in view.
inline int revealScroll(int top, int bottom, int scroll, int viewH, int contentH, int margin) {
    int pos = scroll;
    if (bottom - top + 2 * margin > viewH || top - margin < scroll) pos = top - margin;
    else if (bottom + margin > scroll + viewH) pos = bottom + margin - viewH;
    return clampScroll(pos, viewH, contentH);
}

// The mouse wheel over a combo box (#225). Windows sends the wheel to the control under the
// pointer, and a CLOSED combo box takes each notch as "pick the next entry": scrolling the
// page with the pointer over a drop-down silently turned Telex into VNI and Ctrl+Shift into
// Win+Space — after which Ctrl+Shift did nothing in any app. Closed: the page scrolls, focused
// or not. Open: the list scrolls.
enum class WheelTarget { Page, List };
inline WheelTarget comboWheelTarget(bool droppedDown) { return droppedDown ? WheelTarget::List : WheelTarget::Page; }

}  // namespace vtx::app
