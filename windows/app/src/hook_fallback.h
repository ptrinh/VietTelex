// hook_fallback.h — per-app keyboard-hook fallback (spec §5.3, mode "hookFallback").
//
// For the rare app without usable TSF (old Java/Qt, some games, RDP-like canvases):
// while such an app is in the FOREGROUND, and the VietTelex keyboard (vi-VN) is its
// active input method, and the app is in Vietnamese mode, a WH_KEYBOARD_LL hook runs
// the same TypingSession (in-place) and types with SendInput(KEYEVENTF_UNICODE).
// Everything else: no keyboard hook. With the Ctrl+Shift switch key the chord is also
// watched while another keyboard is active (input_switch.h) — from Raw Input, which Windows
// posts without waiting for us (chord_watch.h, 2026-12; before that an observe-only
// keyboard hook stayed in for good). Self-injected events carry a marker in
// dwExtraInfo and are ignored; a RateBreaker stops any synthetic-event cascade.
#pragma once
#include <windows.h>

#include <string>

#include "settings.h"

namespace vtx::app {

void hookConfigure(const Settings& s);  // (re)apply settings; starts/stops watching
void hookShutdown();
// The TIP found a field it cannot type into without an underline (CUAS/IMM app,
// xterm.js, unflagged console): the hook types there until the foreground changes.
// `adoptTyped` (kDirectAdoptTyped, 1.3.16): the word in progress reached the app as typed
// (WPF list); the hook takes it over at its first key (word_adopt.h).
// `inlineAutocomplete` (kDirectInlineAutocomplete, #173): a Chromium address bar — replaces
// go out as U+202F, Backspace x (N + 1), text (direct_policy.h usesPlaceholderEdit).
void hookSetDirectFromTip(bool on, bool adoptTyped, bool inlineAutocomplete);
// Direct proved unusable in the current field (echo verification): stop hooking it.
void hookDisableCurrentField();
// Called (UI thread) when a hook-mode app is elevated above VietTelex.exe: SendInput
// cannot reach it (UIPI). The app shows a non-modal notice.
// `composes` (#225): the TIP composes in that app (its handover to the hook is blocked) —
// a different text from "nothing types there" (explicit hook-fallback app).
void hookSetElevationNotifier(void (*notify)(const std::wstring& exe, bool composes));
// AppCommand::DirectBlocked: the TIP in the foreground app could not ask for the hook (UIPI).
void hookNoteHandoverBlocked();
// Game / fullscreen / Chế độ game (game_mode.cpp): the hook types nothing while on.
void hookSetSuspended(bool on);
// Ctrl+Shift watcher (input_switch.h): post `msg` to `wnd` (UI thread) when the chord
// completes, whatever input method is active. Call before hookConfigure.
void hookSetChordTarget(HWND wnd, UINT msg);
// (#225) The hook thread typed for a window that is not the one in front (a foreground
// update lost, or one that named another window): it posts `msg` to `wnd` (UI thread), whose
// handler calls hookForegroundResync(). Rate-limited (direct_policy.h ForegroundResync).
// Call before hookConfigure.
void hookSetResyncTarget(HWND wnd, UINT msg);
// UI thread: evaluate the window in front now, like a foreground change. Returns that window
// when it is another one than the UI thread had (the tray state follows it), else null.
HWND hookForegroundResync();

}  // namespace vtx::app
