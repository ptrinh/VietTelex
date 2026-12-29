// app_policy.h — per-application typing mode (spec §5.1), equivalent of macOS
// manualAppModes + the shipped typing-modes table.
//
//   InPlace      (default since 1.0.9) no composition; verified edits of the text
//                before the caret. Per field it falls back to composition when that text
//                cannot be read or does not verify.
//   Composition  TSF composition with an invisible display attribute (per-app choice).
//   HookFallback the TIP stays out of the way; VietTelex.exe's low-level keyboard
//                hook types for this app while it is in the foreground.
//   Off          always English (games, remote-desktop clients).
#pragma once
#include <cstdint>
#include <map>
#include <string>

namespace vtx {

//   Direct       (1.1.3) no underline where TSF cannot edit in place (consoles, IMM/CUAS
//                apps, xterm.js): like hook-based input methods, VietTelex.exe's low-level hook
//                eats the key and sends N backspaces + Unicode text in one SendInput
//                batch; the engine tracks the word itself. Needs VietTelex.exe running —
//                otherwise the TIP composes.
enum class AppMode : uint8_t { Composition = 0, InPlace = 1, HookFallback = 2, Off = 3, Direct = 4 };
// Keys typed by the hook itself carry this in dwExtraInfo; nobody (hook, TIP) may
// process them again.
constexpr uintptr_t kInjectedMagic = 0x56545831;  // "VTX1"
inline bool isOwnInjected(uintptr_t extraInfo) { return extraInfo == kInjectedMagic; }
// Window property VietTelex.exe sets on a field where Direct mode proved unusable
// (echo mismatches, SendInput refused): the TIP composes there instead (1.1.4).
constexpr const wchar_t* kNoDirectProp = L"VietTelex.NoDirect";
// (1.1.5) Set by VietTelex.exe's hook thread on the foreground top-level window while it
// types there in Direct mode. The TIP stays out of a field ONLY when this is present —
// never on the strength of a rule or a request alone (the handover race left words raw).
constexpr const wchar_t* kDirectOnProp = L"VietTelex.DirectOn";
// (1.1.5) Set by the TIP on its focus root window: 1 = active + Vietnamese, 2 = active +
// English; removed on deactivation. The hook and the tray read it — a console window's
// GetWindowThreadProcessId names the CLIENT (cmd.exe) thread, whose keyboard layout says
// nothing about conhost's input method.
constexpr const wchar_t* kTipLangProp = L"VietTelex.Lang";
// (2.0.8) A field that takes its keys AS TYPED — a program's file name, the key of a
// shortcut: Settings -> Ứng dụng turned "notepad.exe" into "notepad.ễ". The process that
// owns the field marks it: SetProp(field, kAsTypedProp, its own process id). The text
// service (it runs in that process) classifies such a field Literal, exactly like a
// read-only or disabled one; the portable build's hook passes its keys through like a
// password box's. The value must name the window's own process: a mark another process put
// on a window it does not own means nothing. Compared on 32 bits (a process id).
constexpr const wchar_t* kAsTypedProp = L"VietTelex.AsTyped";
inline bool fieldMarkedAsTyped(uintptr_t propValue, uint32_t windowProcessId) {
    return windowProcessId != 0 && static_cast<uint32_t>(propValue) == windowProcessId;
}
// (2026-11) kDirectOnProp and kSuspendProp (game_ipc.h) sit on OTHER processes' windows and
// are removed only by a clean exit of VietTelex.exe. Their value is the app's main window
// (kAppWindowClass), and the TIP honours one only while that is the live app window: after
// the app was killed, a stale DirectOn would leave a field to nobody and a stale Suspend
// would pass every key there. Compared on 32 bits: a WOW64 (x86) TIP reads a 64-bit app's
// value truncated, and HWNDs fit in 32 bits.
inline bool propFromLiveApp(uintptr_t propValue, uintptr_t liveAppWindow) {
    return static_cast<uint32_t>(liveAppWindow) != 0 &&
           static_cast<uint32_t>(propValue) == static_cast<uint32_t>(liveAppWindow);
}
// (#206, Excel cell) The ack alone said "the hook types here" from the moment the hook was
// engaged; engaged MID-FOCUS (a TIP handover) the hook only types after a word boundary it
// sees itself (direct_policy.h HookArming). The low-level hook sees a key when it is typed,
// the TIP when the app gets to it — later, a burst later in a busy app (the first key of an
// Excel cell opens the cell editor). A space that went past the hook before it was engaged
// never armed it, and the TIP, seeing the ack, stayed out of the next word: typed by nobody
// ("tieengs" stayed raw in the cell; keys from software, LLKHF_INJECTED, never arm it at all).
// So the hook also publishes WHEN it started typing: this property on the same window as
// kDirectOnProp, value = kArmedSinceEngaged (a fresh foreground: every key of this window)
// or the message time (ms, GetTickCount clock) of the key / click that armed it. Absent =
// engaged but not typing yet. The TIP stays out of a word start only for a key typed at or
// after that time — every key before it went past the hook untouched and is the TIP's.
// (Handovers whose word the hook adopts at its first key — kDirectAdoptTyped — keep the ack
// alone: there the TIP composes nothing.)
constexpr const wchar_t* kDirectArmedProp = L"VietTelex.DirectArmed";
constexpr uint32_t kArmedSinceEngaged = 1;
inline uint32_t armedPropValue(bool sinceEngaged, uint32_t armedAtMs) {
    if (sinceEngaged) return kArmedSinceEngaged;
    return armedAtMs < 2 ? 2 : armedAtMs;  // 0 = absent, 1 = since engaged
}
// TIP, at a key: did the hook (acked here) already handle this key — typed it, or let it
// through on purpose? `armedProp` = kDirectArmedProp read on the window (0 = absent),
// `keyTimeMs` = GetMessageTime of the key. Compared on 32 bits with wrap-around. A key in the
// same millisecond as the arming key counts as the hook's: a word typed by both would be
// garbage, one typed by nobody only stays raw.
inline bool hookTookKey(uintptr_t armedProp, uint32_t keyTimeMs) {
    const uint32_t v = static_cast<uint32_t>(armedProp);
    if (v == 0) return false;
    if (v == kArmedSinceEngaged) return true;
    return static_cast<int32_t>(keyTimeMs - v) >= 0;
}

// (#206) Typing into a SELECTED Excel cell (not in edit mode): the first key reaches the TIP
// in the grid (focus class EXCEL7); the composition it starts makes Excel open the cell
// editor (EXCEL6; the formula bar, EXCEL<, with in-cell editing off) and move the focus
// there — the composition left in the grid's context never reaches the cell ("vieetj" ->
// "iệt"). Such a focus change carries the word in progress over: the TIP composes it again
// in the editor. Only this transition, only a composing word (`exe` lower-case, as
// config::exeName; classes as GetClassNameW).
inline bool excelCellEditorOpened(const std::string& exe, const std::u16string& fromClass,
                                  const std::u16string& toClass) {
    return exe == "excel.exe" && fromClass == u"EXCEL7" && (toClass == u"EXCEL6" || toClass == u"EXCEL<");
}
inline bool carriesWordAcrossFocus(const std::string& exe, const std::u16string& fromClass,
                                   const std::u16string& toClass, bool wordActive, bool composing) {
    return wordActive && composing && excelCellEditorOpened(exe, fromClass, toClass);
}

// The hook (not the TIP) types for this mode.
inline bool hookTypes(AppMode m) { return m == AppMode::HookFallback || m == AppMode::Direct; }

// ---- Website rules (same table as the per-app modes, key "@host") -----------------------
// "Vietnamese off" for one site inside a browser (a web remote desktop / terminal page that
// must get the raw keys) — equivalent of macOS HostRules. The key is "@" + host so it can
// never equal an exe name; the only mode a site takes is Off. A rule covers the host and
// its subdomains ("example.com" also "a.example.com"); never a bare TLD through a parent.
// The TIP reads the page URL from the text store at a word start (Chromium-family browsers
// expose it) and lets the keys through when a rule matches.
inline bool isHostKey(const std::string& key) { return !key.empty() && key[0] == '@'; }
// Host out of what the user typed or a page URL: bare host, host:port or a whole URL.
// Lowercase; "" when it is not a plausible host (needs a dot, or "localhost").
std::string normalizeHost(const std::string& input);
// Is the text typed into "add a row" a website rather than an executable name? A name
// ending in ".exe" (or a path) is an app; a URL or a dotted host is a site.
bool looksLikeHost(const std::string& text);
// True when the table holds at least one website rule (so the URL is worth reading).
bool hasHostRules(const std::map<std::string, AppMode>& overrides);
// True when `urlOrHost` falls under a website rule set to Off.
bool hostIsOff(const std::string& urlOrHost, const std::map<std::string, AppMode>& overrides);

const char* appModeName(AppMode m);
bool parseAppMode(const std::string& s, AppMode& out);

// "C:\\Program Files\\App\\Foo.EXE" -> "foo.exe" (ASCII lowercase; non-ASCII kept).
std::string normalizeExeName(const std::string& pathOrName);

// Which app a TSF context belongs to. Inside msedgewebview2.exe (new Teams, new Outlook,
// many WebView2 apps) the process says nothing: use the exe owning the root window.
// Both arguments normalized; `rootOwnerExe` may be empty (unknown).
std::string appIdentity(const std::string& processExe, const std::string& rootOwnerExe);

// Built-in default for `exe` (normalized), or false when the table has no entry.
bool builtInAppMode(const std::string& exe, AppMode& out);
// Apps a TSF/IMM composition must never enter (AutoCAD: a composition started in its
// command-line Edit crashed acad.exe — field log 01/12/2026). Their rule is Direct; when the
// hook is not typing there (VietTelex.exe not running, handover not acked yet) the keys pass
// through as typed instead of being composed. `mode` = the resolved mode: a user who sets
// such an app to another mode in Settings gets exactly that mode.
bool compositionCrashesApp(const std::string& exe);
inline bool composeWhileHookAbsent(AppMode mode, const std::string& exe) {
    return !(mode == AppMode::Direct && compositionCrashesApp(exe));
}

// User override first, then built-in table, then InPlace (explicit per-app choices —
// including "composition" picked before 1.0.9 — are kept as they are).
AppMode resolveAppMode(const std::string& exe, const std::map<std::string, AppMode>& overrides);

// What a text CONTEXT allows, decided per focused field at each word start.
//   TF_SS_TRANSITORY alone means NOTHING about readability: Chromium's TSF store
//   (Chrome, Edge, Brave, Electron, WebView2) always reports TRANSITORY|NOHIDDENTEXT and
//   is fully readable (1.1.1 regression). Mozc's rule (tip_transitory_extension.cc):
//     not transitory                      -> full context
//     transitory + TRANSITORYEXTENSION    -> use the PARENT context if it is not transitory
//       parent (classic Edit / RichEdit)     (full), else none
//     transitory + CUAS-emulated          -> legacy IMM32 app: no surrounding text
//       (compartment {A94C5FD2-...} & 1)
//     transitory, otherwise               -> TSF app that says transitory: full (Chromium)
struct ContextInfo {
    bool hasContext = true;       // a focused document/context exists
    bool keyboardDisabled = false;// GUID_COMPARTMENT_KEYBOARD_DISABLED / EMPTYCONTEXT set
    bool readOnly = false;        // TF_SD_READONLY
    bool console = false;         // TIP activated with TF_TMAE_CONSOLE
    bool transitory = false;      // TF_SS_TRANSITORY on this context
    bool cuasEmulated = false;    // IMM32 app through CUAS (focused field not Edit/RichEdit)
    bool hasParent = false;       // GUID_COMPARTMENT_TRANSITORYEXTENSION_PARENT document
    bool parentTransitory = true; // that parent's context status
    bool unicodeWindow = true;    // IsWindowUnicode(focus); ANSI windows mangle Unicode
    bool editControl = true;      // focus window is an Edit / RichEdit (isEditControlClass)
    bool wpf = false;             // focus window is a WPF HwndSource (isWpfWindowClass)
    bool asTyped = false;         // the field's own process marked it kAsTypedProp (2.0.8)
};

enum class HostText : uint8_t {
    Normal,           // app policy decides (in-place by default, verified)
    NormalViaParent,  // read / edit through the transitory-extension parent context
    CompositionOnly,  // no usable surrounding text: compose, never read back
    Literal,          // keys pass through untouched (read-only, disabled, ANSI window,
                      // a field marked "as typed")
    Ignore,           // no context at all: do not eat keys
};
HostText classifyContext(const ContextInfo& c);

// "Bảng mã: TCVN3 (ABC)" (tcvn3.h) in a window that is not Unicode — the old apps and games
// the setting is for. The TIP still types nothing there (Literal: what it inserts goes through
// the window's ANSI code page). VietTelex.exe's hook can: it sends, for each TCVN3 byte, the
// character that code page maps to it (tcvn3.h AnsiMap), so the window gets the byte itself.
// True = hand this field to the hook (Direct), the keys passing as typed until it acks; with
// Unicode output an ANSI window stays as it always was (English only). Never a disabled or
// read-only context.
inline bool ansiWindowGoesToHook(bool tcvn3, const ContextInfo& c) {
    return tcvn3 && c.hasContext && !c.unicodeWindow && !c.keyboardDisabled && !c.readOnly && !c.asTyped;
}

// Focus window is a classic Edit / RichEdit control or a superclass of one (WinForms
// "WindowsForms10.EDIT…", "RichEdit20W", "RICHEDIT50W", Delphi "TEdit" / "TMemo"…):
// `realClass` = RealGetWindowClassW (the system class a superclass derives from),
// `className` = GetClassNameW. Case-insensitive "edit" / "memo" in either.
bool isEditControlClass(const std::u16string& realClass, const std::u16string& className);

// Focus window is a WPF window (an HwndSource: class "HwndWrapper[<app>;<…>;<guid>]").
// WPF hosts all of its elements in that one window; a Win32 control hosted inside it
// (HwndHost: a WinForms / Edit child) has its own window and class.
bool isWpfWindowClass(const std::u16string& className);

// WPF feeds keys to TSF itself (TextServicesManager): a key the TIP claims in OnTestKeyDown
// is marked Key.ImeProcessed and, when OnKeyDown then lets it through, WPF marks its KeyDown
// handled — the message is never translated, no TextInput: the TextBox never gets it.
// In-place typing lets the first letter of every word (and the Space / "@" / "." / Enter
// ending it) through, so in a WPF TextBox nearly every key was lost (One Commander field
// report, 1.3.14: an e-mail address, a folder rename). True for a WPF element's OWN text
// store (not transitory: TextBox, RichTextBox, PasswordBox…): compose from the first key
// and never let a claimed key through — the boundary goes out with the word, other keys
// are retyped (session.h setHostDropsPassedKeys, the #134 path). A transitory-extension
// parent (a WPF list on WPF's default store) keeps the passedKeysReachApp rule.
bool wpfOwnsClaimedKeys(const ContextInfo& c, HostText host);

// WPF's default text store (1.3.16): a WPF window whose focused element has no text of its
// own (a file list with type-to-filter, One Commander) — WPF keeps a transitory context with
// a non-transitory transitory-extension parent there (NormalViaParent, no Edit). The app
// takes the keys as text input; the store never shows them, and a composition there types
// nothing. The TIP latches "not a text field" at the FIRST word start (session.h
// markNotTextField: keys pass as typed) and asks the hook (Direct: backspaces + Unicode,
// which the list does take) — instead of losing two words to the empty-store evidence.
bool wpfDefaultStore(const ContextInfo& c, HostText host);

// (2.0.8) A context pushed onto / popped off a document (ITfThreadMgrEventSink::OnPushContext
// / OnPopContext): does it concern what is being typed? Every push or pop of the thread used
// to drop the word in progress. Settings' search box showed why that is wrong: its first
// letter rebuilds the page, which destroys the text box the focus came from (the "Nội dung"
// box of Gõ tắt), and Windows then pops THAT box's context — the word being composed in the
// search box was dropped mid-word, its tone key started a "new word" and the field went to
// the hook half way: `gox tawts` gave `gotát` (debug log on Windows 11, 2.0.7).
//   Popped: only the contexts the word lives in count — the one the last key came in, the
// transitory-extension parent it is edited through, the composition's, the one the text-edit
// sink listens on. A popped context is often off its stack already (no document to ask).
//   Pushed: a new top over the focused document, or over the parent's, covers what is typed;
// so does a push whose document cannot be read.
// Addresses as integers; 0 = none / unknown. A null context concerns the word (as before).
struct ContextChange {
    bool popped = false;
    uintptr_t context = 0;             // the context pushed / popped
    uintptr_t document = 0;            // its document manager (0: unknown / off its stack)
    uintptr_t focusDocument = 0;       // the thread's focused document
    uintptr_t keyContext = 0;          // where the last key was handled
    uintptr_t editContext = 0;         // transitory-extension parent in use (0: none)
    uintptr_t editDocument = 0;        // ...and its document
    uintptr_t compositionContext = 0;  // open composition's context (0: none)
    uintptr_t sinkContext = 0;         // the text-edit sink's context
};
inline bool contextChangeConcernsTyping(const ContextChange& c) {
    if (!c.context) return true;
    if (c.context == c.keyContext || c.context == c.editContext || c.context == c.compositionContext ||
        c.context == c.sinkContext)
        return true;
    if (c.popped) return false;
    if (!c.document) return true;  // a push that cannot be placed: as before
    return c.document == c.focusDocument || c.document == c.editDocument;
}

// (1.3.16) Does a Direct handover survive a TSF focus change (ITfThreadMgrEventSink::
// OnSetFocus)? WPF hosts every element in one HwndSource and moves TSF focus between its
// own documents inside it (the filter bar appearing, a list refresh): the handover asked
// for that window stays. Released when the focus window changes, when the window is no
// longer the foreground one, or when the handover was not asked for a WPF window — a
// Chromium / Electron window (VS Code: xterm.js terminal and the editor share one HWND)
// must re-evaluate its next field, where the hook's blind retype would lose letters.
// Window handles as integers; 0 = none.
bool directSurvivesFocusChange(uintptr_t requestedFocus, bool requestedInWpf, uintptr_t newFocus,
                               bool newFocusInForeground);

// (2026-12, TCVN3 in an ANSI Edit) Windows can activate the SAME text service object again:
// the keyboard switched away and back (Win+Space). No focus change is reported to it while it
// is deactivated, and the hook drops a handover at the window change in between ("a new
// window: the TIP re-evaluates its field"). The object went on waiting for an ack that could
// not come and asked nothing: raw keys in an ANSI window, where the TIP cannot compose
// either. A handover asked in an earlier activation is void — the field is evaluated, and the
// hook asked, afresh at the next word start.
inline bool handoverAskStands(bool asked, uint32_t askedInActivation, uint32_t activation) {
    return asked && askedInActivation == activation;
}

// (2.0.8, Edge: garbage after Win+Space in the address bar) A handover is known to two sides:
// this text service ("I asked the hook") and VietTelex.exe's hook ("the TIP asked me"). The
// 2026-12 rule above forgot the ask on this side only. Still in the same window, the hook
// went on typing (address-bar mode included) while the text service — nothing asked, no
// focus change to release at — typed too once the focus moved to a field it composes in: both
// typed every word of a page's text box until a window switch.
// The ask ends where the keyboard is switched away (Deactivate; again at a re-activation, in
// case it was not), on BOTH sides: forgotten here, and released on the hook's side when this
// thread's window is the one in front. Not in front = the hook dropped it at the window
// change, and what it holds now belongs to another window — never released from here.
// Window handles as integers; 0 = none.
enum class HandoverEnd : uint8_t {
    Nothing,          // nothing asked
    Forget,           // forgotten here; the hook's side belongs to the window in front
    ForgetAndRelease  // forgotten here and the hook told (AppCommand::DirectMode, 0)
};
inline HandoverEnd handoverEndsWithoutFocusChange(bool asked, uintptr_t focusRoot, uintptr_t foreground) {
    if (!asked) return HandoverEnd::Nothing;
    return focusRoot != 0 && focusRoot == foreground ? HandoverEnd::ForgetAndRelease : HandoverEnd::Forget;
}

// One debug-log line describing a classified context (1.3.16, once per focus change):
// "context: transitory 1 hasParent 1 parentTransitory 0 editControl 0 wpf 1 cuasEmulated 0
// host 1 class HwndWrapper[...]". Non-ASCII class characters are written as '?'.
std::string describeContext(const ContextInfo& c, HostText host, const std::u16string& focusClass);

// Does a key the TIP claims (OnTestKeyDown) and then lets through still reach the app in
// this context? Decides what "the store shows none of the letters let through" means
// (session.h setPassedKeysReachApp):
//   Normal, not transitory      a TSF-native app's own store (Word, Firefox): the app
//                               always gets an uneaten key -> the store is not the focused
//                               element's text. Not WPF (wpfOwnsClaimedKeys): there a
//                               claimed key let through is lost.
//   NormalViaParent, no Edit    a transitory-extension parent that is not a classic Edit's
//                               mirror (WPF's default text store keeps that extension) -> same.
//   everything else             IMM32 hosts through CUAS (transitory): the claimed key may
//                               have become VK_PROCESSKEY and be gone (#134) -> compose.
bool passedKeysReachApp(const ContextInfo& c, HostText host);

// Can VietTelex.exe's hook (SendInput) type into THIS process? UIPI drops input from a
// LOWER-integrity sender, so not when this process runs above the app (an app started
// "as administrator": MISA SME, #134), nor when the app's integrity cannot be read.
// Integrity = mandatory-label RID (0x1000 low, 0x2000 medium, 0x3000 high, 0x4000 system).
// The TIP itself runs inside the process, so it is never blocked: there it composes.
inline bool hookReachesThisProcess(bool appIntegrityKnown, uint32_t appIntegrity, uint32_t ownIntegrity) {
    return appIntegrityKnown && ownIntegrity <= appIntegrity;
}

// Input-scope policy (spec §4.2). Values are InputScope enum numbers from InputScope.h.
enum class FieldPolicy : uint8_t { Normal, Literal };
FieldPolicy classifyInputScopes(const int* scopes, size_t count);

// Chromium's NATIVE address bar (views::Textfield / OmniboxViewViews) cannot take an
// in-place replace while inline autocomplete shows (2026-10 field report, Edge: "thế" ->
// "theêz"). The suggestion is selected REVERSED — OnInlineAutocompleteTextMaybeChanged
// selects {text end, user text end} — and TSFTextStore commits our SetText as
// ExtendSelectionAndDelete(n, 0) + InsertText; Textfield::ExtendSelectionAndDelete extends
// that reversed range, so it deletes inside the suggestion and the typed "e" survives.
// Composition never deletes outside its range, and the omnibox moves the suggestion out
// of the text while an IME composes (SetImeInlineAutocompletion) — the path every CJK IME
// uses there. So: Chromium-family browser process + IS_URL field (the omnibox reports
// TEXT_INPUT_TYPE_URL -> IS_URL for non-CJK input locales) -> compose this field.
// Not Vivaldi/Firefox: their address bars are not views::Textfield (both fine per report).
bool isChromiumNativeOmniboxBrowser(const std::string& exe);
//
// (#173, InPrivate) A private window (InPrivate, incognito, guest) answers {IS_PRIVATE} for
// EVERY field — tsf_input_scope.cc CreateInputScope drops the type scopes when the client
// says "do not learn" — so its address bar is not IS_URL and typed in-place ("oong" ->
// "oôngm": the replace ate the inline suggestion instead of the "o"). What still tells the
// browser's own text field from a page field is the store's URL attribute (kPropUrl in
// text_service.cpp): a page field answers its frame's URL, a views::Textfield an empty
// string. `Unknown` (attribute not supported, read failed) changes nothing.
enum class PageUrl { Unknown, Empty, Present };
// True = the scopes alone cannot say (private window of such a browser): read the URL.
bool omniboxNeedsPageUrl(const std::string& exe, const int* scopes, size_t count);
bool fieldPrefersComposition(const std::string& exe, const int* scopes, size_t count,
                             PageUrl pageUrl = PageUrl::Unknown);

// (#173) But the browser's native text field draws an underline under ANY composition,
// whatever the display attribute says (Edge, Windows 10 22H2). So in that field the TIP
// first hands the field to VietTelex.exe's hook (Direct, AppCommand::DirectMode with
// kDirectAdoptTyped | kDirectInlineAutocomplete): the hook types every replace as U+202F
// (cancels the inline suggestion), Backspace x (N + 1), text — direct_policy.h
// directEditEvents. Composition (as before #173) stays the fallback. Decided at each word
// start while the field is offered to the hook (omniboxOfferedToHook below):
//   Refused   (no VietTelex.exe, UIPI, the field marked NoDirect) -> Compose (as before)
//   Acked     (kDirectOnProp from the live app on the window)     -> HookTypes: key passes
//   Pending   (asked, no ack yet), waited < kOmniboxAckWaitMs      -> PassAsTyped: the key
//             reaches the field raw and is recorded (typed_word.h); the hook adopts the
//             word at its first key (word_adopt.h). The TIP never composes a word the hook
//             could then type over — the handover race of 1.1.5.
//   Pending   for kOmniboxAckWaitMs or more (app hung)             -> GiveUp: release the
//             request, compose for the rest of the focus.
// (1.3.31) Offered at every word start of the address bar until composition was settled for
// this focus (Refused / GiveUp), whatever composition preference the field inherited: one
// lagging web field made every async store of the browser prefer composition
// (session.h setAsyncStore), the address bar with them, until the browser restarted.
// `inPlaceButForPreference` = session.h; `composeSettled` = Refused / GiveUp this focus.
inline bool omniboxOfferedToHook(bool isOmnibox, bool inPlaceButForPreference, bool composeSettled) {
    return isOmnibox && inPlaceButForPreference && !composeSettled;
}
// (#225) A Java AWT / Swing window (focus window class "SunAwt…": SunAwtFrame, SunAwtDialog,
// SunAwtCanvas): a CUAS host with no text store, so its fields go to the hook. The hook was
// asked at the first key of the first word after every focus change and that word was
// composed here meanwhile ("composing until the hook acks", then the hook waited for a
// boundary). A Swing text pane that rewrites its document while a composition is open kept
// the composed letters and got the word again on top: "vie65t" -> "viêviệt". Here the first
// word takes the address-bar route instead (omniboxStepAtWordStart): its keys pass as typed,
// recorded for the hook, which adopts the word at its first key — nothing is ever composed
// while the hook can come. Refused (no app, UIPI, NoDirect) / no ack in kOmniboxAckWaitMs:
// composition for the rest of the focus, as before.
inline bool javaAwtWindow(const std::u16string& focusClass) { return focusClass.compare(0, 6, u"SunAwt") == 0; }

enum class DirectAsk : uint8_t { Refused, Pending, Acked };
enum class OmniboxStep : uint8_t { Compose, PassAsTyped, HookTypes, GiveUp };
constexpr uint64_t kOmniboxAckWaitMs = 500;
inline OmniboxStep omniboxStepAtWordStart(DirectAsk ask, uint64_t waitedMs) {
    switch (ask) {
        case DirectAsk::Acked: return OmniboxStep::HookTypes;
        case DirectAsk::Pending: return waitedMs < kOmniboxAckWaitMs ? OmniboxStep::PassAsTyped : OmniboxStep::GiveUp;
        case DirectAsk::Refused: break;
    }
    return OmniboxStep::Compose;
}

// Windows search (Start / taskbar search: SearchHost, SearchApp, StartMenuExperienceHost)
// on an ASYNC store (a Chromium/WebView2 context: transitory, readable). 2026-11 field
// report: the first word lost its tone key after "aa" ("taafng" -> "tâfng", "taangf" ->
// "tângf") while every later word worked — the #139 path: the store lags right after the
// first in-place replace, the edit key goes through as typed, and only then the field
// composes. The search box is opened afresh for each search, so each search paid that
// first word. There the TIP composes from the first letter (as the later words already
// did). `app` = the app identity (WebView2: the owning app). Sync stores: unchanged.
bool shellSearchPrefersComposition(const std::string& app, bool asyncStore);

// (2026-11, 1.3.19 report) Word's own UI text boxes — the Navigation pane search box
// (Ctrl+F), the ribbon search. The debug log of 1.3.18–1.3.20 shows the Navigation search
// box as focus class "RICHEDIT60W" (Office's RichEdit, its own TSF store, sync, not
// transitory); "NetUIHWND" (the NetUI host) is kept. The document body is "_WwG": not this.
// That box offers every key we let through a second time before inserting it (tip_caches.h
// KeyEventRepeat), and re-sets its text while a search runs, so in place it lost marks
// ("đầu mối" -> "đâù môí"); composition never lets a letter through or edits committed
// text: compose there from the first letter. Sync stores only; `exe` = lowercase name.
bool officeUiPrefersComposition(const std::string& exe, const std::u16string& focusClass, bool asyncStore);

// (2026-11) Control kinds of THIS app where in-place proved unreliable on a sync store
// (session.h takeFieldUnreliable: the app undid our replace, or dropped its deletion — Word's
// Navigation search box). One TIP instance serves one app, so the key is the focus window
// class alone; the next time such a control gets focus it composes from the first letter
// instead of paying one damaged word again. In memory only (gone when the app quits); a
// few entries at most (an unknown / empty class is never remembered).
class UnreliableControls {
public:
    void remember(const std::u16string& cls) {
        if (cls.empty() || has(cls)) return;
        if (n_ == kMax) n_ = 0;  // full: overwrite from the oldest (never grows)
        cls_[n_++] = cls;
        if (count_ < kMax) ++count_;
    }
    bool has(const std::u16string& cls) const {
        if (cls.empty()) return false;
        for (size_t i = 0; i < count_; ++i)
            if (cls_[i] == cls) return true;
        return false;
    }
    size_t size() const { return count_; }

private:
    static constexpr size_t kMax = 8;
    std::u16string cls_[kMax];
    size_t n_ = 0, count_ = 0;
};

}  // namespace vtx
