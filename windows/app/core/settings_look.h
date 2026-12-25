// settings_look.h — two pure pieces of how the Settings window looks
// (app/src/settings_window.cpp), unit-tested in tests/settings_pages_tests.cpp:
//
//   * the colours it paints with while Windows' contrast theme (high contrast) is on: only
//     the system colours the user chose, always in the pairs Windows defines (text on its
//     own background), never a brand colour;
//   * where the window goes on the screen: never larger than the monitor's work area and
//     never under the taskbar or off a monitor (1280×720 report: the bottom edge sat under
//     the taskbar).
#pragma once
#include <algorithm>
#include <cstdint>

namespace vtx::app {

// 0x00BBGGRR, as Windows' COLORREF.
using Rgb = std::uint32_t;

// Everything the window paints with.
struct SettingsColors {
    Rgb bg = 0, card = 0, cardBorder = 0, text = 0, subtext = 0, navHover = 0, navSelected = 0, accent = 0,
        accentText = 0, ctrlBg = 0, toggleOffBorder = 0, divider = 0, ctrlBorder = 0, danger = 0;
    Rgb dangerText = 0;       // text on a danger button
    Rgb navSelectedText = 0;  // text of the selected navigation item
    Rgb btnBg = 0, btnText = 0;  // secondary push button, icon tile
    Rgb link = 0;             // link text
    Rgb disabledText = 0;
    Rgb focus = 0;            // focus ring on the page / card background
};

// The system colours a contrast theme defines (GetSysColor).
struct SystemColors {
    Rgb window = 0, windowText = 0, highlight = 0, highlightText = 0, btnFace = 0, btnText = 0, grayText = 0,
        hotlight = 0;
};

// Contrast theme: surfaces are COLOR_WINDOW with COLOR_WINDOWTEXT text and borders, what is
// on / selected / primary is COLOR_HIGHLIGHT with COLOR_HIGHLIGHTTEXT, push buttons are
// COLOR_BTNFACE with COLOR_BTNTEXT, links COLOR_HOTLIGHT, disabled COLOR_GRAYTEXT. Cards
// are told apart by their border, not by a shade.
constexpr SettingsColors highContrastColors(const SystemColors& s) {
    SettingsColors c;
    c.bg = c.card = c.ctrlBg = c.navHover = s.window;
    c.text = c.subtext = c.cardBorder = c.toggleOffBorder = c.divider = c.focus = s.windowText;
    c.accent = c.navSelected = s.highlight;
    c.accentText = c.navSelectedText = s.highlightText;
    c.btnBg = c.danger = s.btnFace;
    c.btnText = c.dangerText = c.ctrlBorder = s.btnText;
    c.link = s.hotlight;
    c.disabledText = s.grayText;
    return c;
}

// ---------------------------------------------------------------- window placement
struct PlaceRect {
    int left = 0, top = 0, right = 0, bottom = 0;
    constexpr int width() const { return right - left; }
    constexpr int height() const { return bottom - top; }
};

// Device-independent pixels -> pixels at `dpi` (96 = 100 %), rounded like MulDiv.
constexpr int dipToPx(int dip, int dpi) { return (dip * dpi + (dip >= 0 ? 48 : -48)) / 96; }

// `want` moved (and, when it is larger than the work area, shrunk) so that all of it is
// inside `work` — the work area of the monitor the window is, or was, nearest to. A
// position on a monitor that is gone ends up fully on the one given. The window keeps its
// place when it already fits.
constexpr PlaceRect fitToWorkArea(const PlaceRect& want, const PlaceRect& work) {
    const int w = std::max(0, std::min(want.width(), work.width()));
    const int h = std::max(0, std::min(want.height(), work.height()));
    const int x = std::max(work.left, std::min(want.left, work.right - w));
    const int y = std::max(work.top, std::min(want.top, work.bottom - h));
    return {x, y, x + w, y + h};
}

// A window of `outer` size centred in `work` (then fitted).
constexpr PlaceRect centredIn(int outerW, int outerH, const PlaceRect& work) {
    const int x = work.left + (work.width() - outerW) / 2, y = work.top + (work.height() - outerH) / 2;
    return fitToWorkArea({x, y, x + outerW, y + outerH}, work);
}

}  // namespace vtx::app
