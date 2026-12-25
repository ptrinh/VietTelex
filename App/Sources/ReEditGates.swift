// ReEditGates.swift
// Issue #163 (13/11/2026, macOS 1.9.9): "Sửa dấu từ đã gõ" looked dead in Codex and
// Safari while the debug log said nothing — most gates exited silently. The pure
// decisions behind re-edit (tone key on an empty engine reaches back into the word
// before the caret) and ⌫ re-open (issue #40) live here so every exit has a named
// reason for the log and a regression test. Log policy unchanged: reasons, counts
// and timings only — never typed text.

import Foundation
import Carbon.HIToolbox

// MARK: - Tap re-edit gate

/// Everything about WHETHER the tap may attempt re-edit that needs no live AX tree.
/// See `TerminalTapController.reEditGateOpen` for the history of each rule
/// (#38 boundary, #62 ⌫ cooldown + synthetic queue).
enum ReEditTapGate {
    enum Skip: Equatable {
        /// Per-field browser modes (omnibox .selection / .emptyReset): inline
        /// autocomplete rewrites text underneath us — blocked by design (RC1).
        case emitMode
        /// The previous physical key ended a word (#38): AX may still lag the keystream.
        case boundary
        /// Navigation re-arm (#163 RC5) refused: the tone key followed the navigation
        /// key too quickly for a laggy AX tree to have caught up.
        case navigationSettle(ms: UInt64)
        /// Our synthetic burst is still in flight (#62).
        case syntheticInFlight
        /// Within `deleteCooldownMs` of a physical ⌫ (#62).
        case deleteCooldown(ms: UInt64)

        var reason: String {
            switch self {
            case .emitMode: return "emitMode not backspace"
            case .boundary: return "previous key was a boundary"
            case let .navigationSettle(ms): return "navigation \(ms)ms ago < \(ReEditTapGate.navigationSettleMs)ms settle"
            case .syntheticInFlight: return "synthetic keys in flight"
            case let .deleteCooldown(ms): return "⌫ \(ms)ms ago < \(ReEditTapGate.deleteCooldownMs)ms cooldown"
            }
        }
    }

    enum Verdict: Equatable {
        /// Not a re-edit candidate at all (mid-word, feature off, plain letter): the
        /// overwhelmingly common case — no log, no AX.
        case notCandidate
        /// A candidate refused by a gate — the caller logs `reason`.
        case skip(Skip)
        /// Attempt the AX seed. `afterNavigation`: re-armed by ←/→/Home/End (log tag).
        case open(afterNavigation: Bool)
    }

    /// Issue #62 cooldown after a physical ⌫. Kept at 500ms (#163 RC3): there is no
    /// reliable "the app has applied our ⌫" signal to bypass it with —
    /// `SyntheticKeyboard.queueDrained()` only says our own events came back through
    /// the TAP, i.e. before the app processed them, and the physical ⌫ passes with
    /// no acknowledgement at all; the Zalo AX tree that produced "asa" lagged the
    /// app, not the tap. Skips are logged instead, so a field log shows them.
    static let deleteCooldownMs: UInt64 = 500

    /// #163 RC5: minimum gap between a navigation key and the tone key for the
    /// navigation re-arm. A click re-arms with no gap because moving the hand to the
    /// mouse is never that fast; arrows are, and a laggy AX tree (#38: JetBrains)
    /// could still report the caret/text from before the navigation.
    static let navigationSettleMs: UInt64 = 200

    /// ←/→/Home/End: caret moves within the line without inserting text — the keys
    /// a user presses to go back to the end of a word (#163 RC5). ↑/↓/PageUp/Down
    /// and forward-delete stay plain boundaries (line/page jumps, text edits).
    static func navigationRearms(keyCode: Int) -> Bool {
        keyCode == kVK_LeftArrow || keyCode == kVK_RightArrow
            || keyCode == kVK_Home || keyCode == kVK_End
    }

    /// `isVowelKey`: a / e / o (Telex) when the engine did NOT just commit a word by
    /// keyboard (`TelexInputController.isVowelReEditKey && !canReopenLastCommit`) —
    /// #169 on the tap (#207 macOS cross-check: Chrome "tieng|" + "e" "s" → "tiếng").
    /// Same gates as a tone key; the caller only logs refusals of tone keys (a vowel
    /// is far more often just the first letter of a new word).
    static func verdict(engineIsEmpty: Bool, reEditEnabled: Bool, isDiacriticKey: Bool,
                        isVowelKey: Bool = false,
                        emitMode: TapEmit, lastKeyWasBoundary: Bool,
                        afterNavigationKey: Bool = false, msSinceNavigation: UInt64 = .max,
                        queueDrained: Bool = true, msSinceDelete: UInt64 = .max) -> Verdict {
        guard engineIsEmpty, reEditEnabled, isDiacriticKey || isVowelKey else { return .notCandidate }
        guard emitMode == .backspace else { return .skip(.emitMode) }
        var viaNavigation = false
        if lastKeyWasBoundary {
            // Navigation still forgets the last commit and still counts as a
            // boundary (#38 keystream rule); it only re-arms the AX-verified seed,
            // exactly like a click, once the AX tree has had time to settle.
            guard afterNavigationKey else { return .skip(.boundary) }
            guard msSinceNavigation >= navigationSettleMs else {
                return .skip(.navigationSettle(ms: msSinceNavigation))
            }
            viaNavigation = true
        }
        guard queueDrained else { return .skip(.syntheticInFlight) }
        guard msSinceDelete >= deleteCooldownMs else { return .skip(.deleteCooldown(ms: msSinceDelete)) }
        return .open(afterNavigation: viaNavigation)
    }
}

// MARK: - Focus anchor vs. an app round trip (#207, macOS cross-check)

/// FocusAnchor (#111) refuses re-edit(tap) for the first key after ANY activateServer
/// since the previous physical key/click — the guard against an in-app focus move
/// (Zalo: click another conversation, Electron's AX still shows the OLD field). An
/// app round trip trips it too: "vieet" in a Chrome page, ⌘Tab away and back (or
/// click the Chrome window, or Mission Control), "j" ⇒ Chrome's activateServer is
/// newer than the last key ⇒ "viêtj" — the macOS twin of Windows #207.
///
/// What tells the two apart is an APP activation (NSWorkspace) since that anchor:
/// an in-app focus move never activates an app; a round trip always does. The
/// focused field of an app that comes back is the one it had — its AX tree was
/// built long ago — so the AX-verified seed may run, but only after `settleMs`
/// (the field and its caret are restored as the app activates). A click that
/// brought the app back still has to land inside the focused field (#135
/// ReEditClickCheck, checked by the caller); a stale focus fails that check.
enum ReEditRefocus {
    static let settleMs: UInt64 = 200

    enum Verdict: Equatable {
        /// No activateServer since the previous key/click — as before.
        case stable
        /// activateServer explained by an app activation, settled.
        case appReturn
        /// activateServer with no app activation (in-app focus move, #111).
        case focusChanged
        /// App came back less than `settleMs` ago.
        case appReturnSettle(ms: UInt64)
    }

    /// `appActivatedSinceAnchor`: the NSWorkspace activation count differs from the
    /// one recorded at the previous physical key/click. `msSinceActivation`: since
    /// the latest app activation.
    static func verdict(focusStable: Bool, appActivatedSinceAnchor: Bool,
                        msSinceActivation: UInt64) -> Verdict {
        if focusStable { return .stable }
        guard appActivatedSinceAnchor else { return .focusChanged }
        guard msSinceActivation >= settleMs else { return .appReturnSettle(ms: msSinceActivation) }
        return .appReturn
    }
}

/// Monotonic ns → whole ms elapsed, saturating at 0 when `then` is AFTER `now`
/// (a stamp taken on another thread a moment later). Never wraps the way
/// `(now &- then) / 1e6` does.
@inline(__always)
func msElapsed(now: UInt64, since then: UInt64) -> UInt64 {
    now >= then ? (now - then) / 1_000_000 : 0
}

// MARK: - ⌫ re-open on the tap without an AX caret (#163 RC2)

/// Apps whose editor never exposes `AXSelectedTextRange` (Codex's composer, field
/// log #163: `no AX caret` even after a relaunch + fresh AXManualAccessibility
/// poke) can still re-open the last word on ⌫ — by trusting the KEYSTREAM, the
/// way `ShortcutUndo` (⌫ right after a shortcut expansion) already does for apps
/// AX can't read. The engine knows the word it committed; this decides whether
/// the screen can be assumed to be "<that word><one boundary char>|".
///
/// Safety rules (mirroring ShortcutUndo / ShortcutTail anchoring):
///  • ⌫ is the VERY NEXT physical key after the boundary that committed the word —
///    any other key, click, focus change, ⌘-chord, navigation or pass-through
///    disarms (the tap clears the flag at the top of every keyDown and on click;
///    each of those paths also resets/forgets the engine snapshot);
///  • the boundary was ONE plain printable ASCII char typed through the normal
///    boundary path — not Return/Tab/Esc (they forget the snapshot), not a smart
///    quote, not a double-space period / "--" em dash replacement, not a shortcut
///    expansion or retro/auto-restore rewrite (`rewrote`);
///  • emit mode .backspace only (omnibox modes excluded as everywhere);
///  • never for axDetect browsers: their page content has AX, so "no caret" there
///    means the read is unreliable, not that the editor is blind (same exclusion
///    as `tryUndoShortcutTap`).
/// Risk (accepted, see #163): an app that rewrites the word or swallows the
/// boundary on its own with no AX to show it (autocorrect on space, fish/zsh
/// abbreviation expansion in an AX-blind terminal) gets its next tone key's
/// backspace-retype applied to the wrong characters. Re-edit after a CLICK is
/// still unsupported there — with no AX caret nothing says which word the caret
/// landed after.
enum ReopenKeystreamTrust {
    static func arms(emitMode: TapEmit, boundary: Character, smartQuoted: Bool,
                     rewrote: Bool, canReopen: Bool) -> Bool {
        guard emitMode == .backspace, canReopen, !smartQuoted, !rewrote,
              let a = boundary.asciiValue else { return false }
        return a >= 0x20 && a < 0x7F       // printable: never \t \n \r or DEL
    }

    static func allows(armed: Bool, emitMode: TapEmit, axDetectApp: Bool) -> Bool {
        armed && emitMode == .backspace && !axDetectApp
    }
}

// MARK: - ⌫ re-open after a stray word typed and deleted again (#227)

/// Field report #227 (25/12/2026, macOS 2.0.0, Chrome page content): "thaay" ␣ `s`
/// ⌫ ⌫ `s` — Space pressed a key too early, the tone key landed after it, two ⌫ took
/// both back, the tone key again 89–374ms later → "thâys". The first ⌫ emptied the
/// stray word, the second found no snapshot (the stray key's `feed` had erased it),
/// and the tone key fell to the AX seed inside its 500ms ⌫ cooldown (#62, kept on
/// purpose: AX lags after ⌫).
///
/// This is `ReopenKeystreamTrust` widened by EXACT ACCOUNTING, nothing else: after
/// the one plain boundary that committed word W, the user typed a stray word through
/// the normal engine path and deleted every character of it again; the next ⌫ then
/// deletes the boundary and the screen is "W|" by construction — W goes back into the
/// engine at that ⌫ (`TelexEngine.reopenParkedCommit`), so the tone key that follows
/// is an ordinary mid-word edit: no AX seed, no cooldown.
///
/// What is counted is CHARACTERS ON SCREEN, from what each key actually emitted
/// (`bs` / inserted counts of the engine's action — "aa" is two keys and one "â"),
/// cross-checked against the engine being empty exactly when the count is 0.
///
/// The tap copies this value and clears the stored one at the top of EVERY physical
/// keyDown and on every click; only the two paths below write it back. So anything
/// that is not "a word key fed to the engine" or "⌫ applied by the engine" disarms
/// with no code of its own: click, ⌘/⌃/⌥ chord (paste, undo, app switch), ←↑→↓ /
/// Home / End / PageUp / PageDown / forward-delete / F-keys, Return / Tab / Esc, a
/// second boundary (space, digit, punctuation, smart quote, double-space period,
/// "--" dash, shortcut expansion, auto-restore and retro rewrites all live on the
/// boundary path), a key taken by a caret hint, secure fields, machine typing, the
/// stall breaker, an overlay launcher, IME off. The rules that need a test of their
/// own are the `Disarm` cases.
///
/// Screen evidence at the final ⌫ (`screen(...)`, `verdict(...)`):
///  • AX caret readable (Chrome / Electron page content — the report): the text
///    before the caret must still END with W + the boundary, allowing up to `peak`
///    trailing letters for an AX tree that has not applied the previous ⌫ yet (the
///    #62 lag). AX is corroboration that W and its boundary are there unchanged — the
///    caret position comes from the keystream, and every tap edit targets the live
///    caret. An app that autocorrected W or swallowed the boundary fails this.
///  • No AX caret, not a browser (Codex composer, plain terminals): keystream trust,
///    the #163 RC2 rule and its accepted risk, unchanged in kind.
///  • No AX caret in an axDetect browser: refused, as before — "no caret" there means
///    an unreliable read (canvas editors), not a blind editor.
struct ReopenAfterJunk: Equatable {
    /// Stray keys / characters this follows. Past it the word is simply the next word.
    static let maxKeys = 8

    enum Phase: UInt8 {
        case idle
        /// The plain boundary that committed W was the previous key (nothing typed yet).
        case boundary
        /// ≥ 1 stray key fed, its characters are on screen.
        case typing
        /// ≥ 1 ⌫ applied by the engine, stray characters remain.
        case deleting
        /// Every stray character is deleted: the next ⌫ deletes the boundary.
        case ready
    }

    enum Disarm: Equatable {
        case emitMode, focusChanged, keyRepeat, autoCapitalized, deadKey
        /// A word key after a ⌫ ("W␣ab⌫c"): not "K keys then K+1 ⌫".
        case wordKeyAfterDelete
        case tooManyKeys
        /// The key put nothing on screen / the ⌫ was not applied by the engine.
        case notApplied
        /// Emitted counts and the engine disagree about what is on screen.
        case countMismatch
        /// The engine was not in the state the phase implies (a re-edit seed ran, …).
        case engineState
        case featureOff, noSnapshot
        case browserWithoutCaret, screenUnreadable, screenDisagrees

        var reason: String {
            switch self {
            case .emitMode: return "emitMode not backspace"
            case .focusChanged: return "focus changed"
            case .keyRepeat: return "key repeat"
            case .autoCapitalized: return "auto-capitalised key"
            case .deadKey: return "dead key"
            case .wordKeyAfterDelete: return "letter typed after ⌫"
            case .tooManyKeys: return "more than \(ReopenAfterJunk.maxKeys) keys after the boundary"
            case .notApplied: return "a key did not apply as one edit"
            case .countMismatch: return "character count mismatch"
            case .engineState: return "engine state"
            case .featureOff: return "re-edit off"
            case .noSnapshot: return "no word to re-open"
            case .browserWithoutCaret: return "no AX caret; browser, keystream not trusted"
            case .screenUnreadable: return "AX text unreadable"
            case .screenDisagrees: return "screen disagrees"
            }
        }
    }

    /// What one key put on screen: characters deleted before the caret, then inserted.
    struct Emit: Equatable {
        let deleted: Int
        let inserted: Int
        /// A key the app (or our 0-backspace emit) typed as itself.
        static let oneCharacter = Emit(deleted: 0, inserted: 1)
    }

    /// Facts every key of the sequence must satisfy.
    struct Key: Equatable {
        var emitMode: TapEmit = .backspace
        /// No activateServer / app activation since the previous physical key.
        var focusStable = true
        var isRepeat = false
    }

    private(set) var phase: Phase = .idle
    /// Boundary character after W (ASCII, printable — `ReopenKeystreamTrust.arms`).
    private(set) var boundary: UInt8 = 0
    private(set) var keys: UInt8 = 0
    /// Stray characters on screen right now.
    private(set) var onScreen: UInt8 = 0
    /// Most stray characters that were on screen at once (AX lag allowance).
    private(set) var peak: UInt8 = 0

    static let idle = ReopenAfterJunk()

    @inline(__always) var isArmed: Bool { phase != .idle }
    /// The ⌫ being handled (engine empty) deletes the boundary after W.
    @inline(__always) var expectsBoundaryDelete: Bool { phase == .ready }

    /// After the boundary key: `armed` is `ReopenKeystreamTrust.arms(...)` for it.
    static func afterBoundary(armed: Bool, boundary: Character) -> ReopenAfterJunk {
        guard armed, let a = boundary.asciiValue else { return .idle }
        var j = ReopenAfterJunk()
        j.phase = .boundary
        j.boundary = a
        return j
    }

    private func common(_ k: Key) -> Disarm? {
        if k.emitMode != .backspace { return .emitMode }
        if !k.focusStable { return .focusChanged }
        if k.isRepeat { return .keyRepeat }
        return nil
    }

    @discardableResult
    private mutating func drop(_ why: Disarm) -> Disarm { self = .idle; return why }

    /// A word key went through `engine.feed`. `emit` nil = the engine answered `.none`
    /// (nothing reached the screen). Returns the reason when this disarms (self → idle).
    @discardableResult
    mutating func noteWordKey(_ k: Key, engineWasEmpty: Bool, emit: Emit?, engineIsEmpty: Bool,
                              autoCapitalized: Bool = false, deadKey: Bool = false) -> Disarm? {
        guard isArmed else { return nil }
        if let why = common(k) { return drop(why) }
        if autoCapitalized { return drop(.autoCapitalized) }
        if deadKey { return drop(.deadKey) }
        guard phase == .boundary || phase == .typing else { return drop(.wordKeyAfterDelete) }
        // First stray key: the engine must be empty (no re-edit seed put a word there);
        // later keys: it must hold the stray word.
        guard engineWasEmpty == (phase == .boundary) else { return drop(.engineState) }
        guard Int(keys) < Self.maxKeys else { return drop(.tooManyKeys) }
        guard let emit else { return drop(.notApplied) }
        guard emit.deleted >= 0, emit.inserted >= 0, emit.deleted <= Int(onScreen) else {
            return drop(.countMismatch)
        }
        let now = Int(onScreen) - emit.deleted + emit.inserted
        guard now >= 1, now <= Self.maxKeys, !engineIsEmpty else { return drop(.countMismatch) }
        phase = .typing
        keys += 1
        onScreen = UInt8(now)
        if onScreen > peak { peak = onScreen }
        return nil
    }

    /// ⌫ on the stray word, applied by `engine.backspace()`. `emit` nil = the engine
    /// did not answer with a replace (overflowed word, nothing to delete).
    @discardableResult
    mutating func noteBackspace(_ k: Key, emit: Emit?, engineIsEmpty: Bool) -> Disarm? {
        guard isArmed else { return nil }
        if let why = common(k) { return drop(why) }
        guard phase == .typing || phase == .deleting else { return drop(.engineState) }
        guard let emit else { return drop(.notApplied) }
        guard emit.deleted >= 0, emit.inserted >= 0, emit.deleted <= Int(onScreen) else {
            return drop(.countMismatch)
        }
        let now = Int(onScreen) - emit.deleted + emit.inserted
        guard now <= Self.maxKeys, (now == 0) == engineIsEmpty else { return drop(.countMismatch) }
        onScreen = UInt8(now)
        if onScreen > peak { peak = onScreen }
        phase = now == 0 ? .ready : .deleting
        return nil
    }

    /// The final ⌫, before any AX read: nil = go on and look at the screen.
    func refusalBeforeScreen(_ k: Key, reEditEnabled: Bool, canReopenParked: Bool) -> Disarm? {
        guard phase == .ready, onScreen == 0 else { return .engineState }
        if let why = common(k) { return why }
        if !reEditEnabled { return .featureOff }
        if !canReopenParked { return .noSnapshot }
        return nil
    }

    enum Screen: Equatable {
        /// The focused element exposes no AX caret.
        case noCaret
        case unreadable
        case agrees
        case disagrees
    }

    enum Verdict: Equatable {
        /// `screenChecked`: AX agreed; false = keystream trust alone (AX-blind editor).
        case reopen(screenChecked: Bool)
        case refuse(Disarm)
    }

    static func verdict(screen: Screen, axDetectApp: Bool) -> Verdict {
        switch screen {
        case .agrees: return .reopen(screenChecked: true)
        case .disagrees: return .refuse(.screenDisagrees)
        case .unreadable: return .refuse(.screenUnreadable)
        case .noCaret: return axDetectApp ? .refuse(.browserWithoutCaret) : .reopen(screenChecked: false)
        }
    }

    /// UTF-16 units to read before the caret for `screenAgrees`.
    func screenWindow(wordLength: Int) -> Int { wordLength + 1 + Int(peak) }

    /// Does the text before the caret still end with W + its boundary? Exact UTF-16
    /// compare (never `==`: canonical equivalence would let an NFD field through).
    /// Up to `peak` LETTERS may follow — a lagging AX tree still showing stray
    /// characters whose ⌫ it has not applied; anything else after the boundary, a
    /// different word, a missing boundary: no.
    func screenAgrees(textBeforeCaret: String, word: String) -> Bool {
        let t = Array(textBeforeCaret.utf16), w = Array(word.utf16)
        guard !w.isEmpty, boundary != 0 else { return false }
        for stale in 0...Int(peak) {
            let need = w.count + 1 + stale
            guard t.count >= need else { return false }
            let start = t.count - need
            guard t[start + w.count] == UInt16(boundary),
                  t[start..<(start + w.count)].elementsEqual(w) else { continue }
            let tail = t[(start + w.count + 1)...]
            if tail.allSatisfy({ u in
                Unicode.Scalar(u).map { CharacterSet.letters.contains($0) } ?? false
            }) { return true }
        }
        return false
    }
}

// MARK: - IMKit re-edit acceptance (#163 RC4)

enum ReEditIMKAcceptance {
    /// Which IMKit clients may seed the engine from the text before the caret.
    /// The edit that follows a seed is the ordinary in-place replace —
    /// `insertText(_:replacementRange:)` on the tracked range, the same call every
    /// mid-word tone edit already makes there — so re-edit is safe exactly where
    /// that channel is trusted:
    ///  • learned/built-in in-place apps (the original rule);
    ///  • apps the user PINNED to In-place — a decision, like `replacesCommittedText`;
    ///  • WebKit page content (Safari, Safari web apps): routed to IMKit in-place by
    ///    the #44 carve-out precisely because WebKit honors insertText
    ///    (replacementRange:) while it drops the tap's synthetic burst. Re-edit on
    ///    this path posts NO synthetic events, so the WebKit swallow does not apply.
    ///    The omnibox is excluded per field by the caller (wantsSelection), marked
    ///    fields (Docs in Safari) by `usesMarkedNow`.
    static func appAllowed(learnedInPlace: Bool, manualInPlace: Bool, webKitPage: Bool) -> Bool {
        learnedInPlace || manualInPlace || webKitPage
    }

    /// Slate-class composers pinned In-place append instead of replacing at offset
    /// 0/1 (`edgeTapEligible`, Discord) — a seeded word starting there would hit the
    /// same bug, so it is refused.
    static func edgeZoneBlocks(offset0AppendApp: Bool, manualInPlace: Bool, wordStart: Int) -> Bool {
        offset0AppendApp && manualInPlace && wordStart <= 1
    }
}
