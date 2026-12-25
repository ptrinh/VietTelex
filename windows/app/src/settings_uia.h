// settings_uia.h — UI Automation for the Settings window's own controls: the Win32 half of
// core/settings_a11y.h. A control answers WM_GETOBJECT with a small provider that asks the
// control (kMsgA11yNode) what it is right now, so the one source of truth is the window's
// own model. Nothing here runs, and uiautomationcore.dll / oleacc.dll are not loaded, until
// an assistive-technology client asks (Narrator, NVDA, Voice Access, a test script).
#pragma once
#include <windows.h>

#include <string>

#include "settings_a11y.h"

namespace vtx::app {

// Sent to a control by its provider (any thread; SendMessage brings it to the UI thread):
// lParam = A11yNode* to fill, returns 1 when filled.
constexpr UINT kMsgA11yNode = WM_APP + 0x3A1;
// Posted to a control by its provider: do what Space does (press, flip, open, choose).
constexpr UINT kMsgA11yPress = WM_APP + 0x3A2;

// WM_GETOBJECT for a control that fills an A11yNode: true when answered (*out = the result).
bool uiaGetObject(HWND h, WPARAM wp, LPARAM lp, LRESULT* out);
// The control is being destroyed (WM_NCDESTROY).
void uiaForget(HWND h);
// A switch was flipped / a tile or row became the chosen one: tell listening clients.
void uiaNotifyToggle(HWND h, bool on);
void uiaNotifySelected(HWND h);

// A native control (combo box, edit, list view) keeps Windows' own provider; it only gets
// the name and help text it has no label for.
void uiaAnnotate(HWND h, const std::wstring& name, const std::wstring& help);
void uiaClearAnnotation(HWND h);
// The window is gone: drop the annotation service (and the COM apartment it needed).
void uiaShutdown();

}  // namespace vtx::app
