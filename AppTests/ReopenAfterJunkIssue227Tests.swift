import XCTest
import TelexCore
@testable import VietTelex

// Issue #227 (25/12/2026, macOS 2.0.0, Chrome page content): "thaay" ␣ `s` ⌫ ⌫ `s` gave
// "thâys" — Space a key too early, the tone key after it, both taken back, the tone key
// again 89–374ms later. The fix re-opens the word at the ⌫ that deletes the boundary,
// by exact accounting of the stray characters (ReopenAfterJunk). The pure machine is
// pinned rule by rule first; then the tap's wiring is replayed on a model screen.

private typealias Junk = ReopenAfterJunk

// MARK: - The accounting machine

final class ReopenAfterJunkTests: XCTestCase {

    private let key = Junk.Key()
    private let one = Junk.Emit.oneCharacter

    /// W ␣ — armed by the same rule as the #163 keystream trust.
    private func armed(_ boundary: Character = " ") -> Junk {
        Junk.afterBoundary(armed: true, boundary: boundary)
    }

    /// W ␣ + `n` plain letters.
    private func typed(_ n: Int) -> Junk {
        var j = armed()
        for i in 0..<n {
            XCTAssertNil(j.noteWordKey(key, engineWasEmpty: i == 0, emit: one, engineIsEmpty: false))
        }
        return j
    }

    /// W ␣ + `n` letters, all deleted again.
    private func ready(_ n: Int = 1) -> Junk {
        var j = typed(n)
        for i in 0..<n {
            XCTAssertNil(j.noteBackspace(key, emit: .init(deleted: 1, inserted: 0), engineIsEmpty: i == n - 1))
        }
        XCTAssertTrue(j.expectsBoundaryDelete)
        return j
    }

    // MARK: Arming

    func testIdleStaysIdle() {
        var j = Junk.idle
        XCTAssertFalse(j.isArmed)
        XCTAssertNil(j.noteWordKey(key, engineWasEmpty: true, emit: one, engineIsEmpty: false))
        XCTAssertNil(j.noteBackspace(key, emit: .init(deleted: 1, inserted: 0), engineIsEmpty: true))
        XCTAssertEqual(j, .idle)
        XCTAssertFalse(j.expectsBoundaryDelete)
        XCTAssertEqual(j.refusalBeforeScreen(key, reEditEnabled: true, canReopenParked: true), .engineState)
    }

    /// Only the boundary `ReopenKeystreamTrust.arms` accepted (plain printable ASCII, no
    /// rewrite, no smart quote, backspace mode, a snapshot to re-open) starts the count.
    func testArmsOnlyBehindTheKeystreamTrustRule() {
        XCTAssertEqual(armed().phase, .boundary)
        XCTAssertEqual(armed(",").boundary, UInt8(ascii: ","))
        XCTAssertEqual(Junk.afterBoundary(armed: false, boundary: " "), .idle)
        XCTAssertEqual(Junk.afterBoundary(armed: true, boundary: "“"), .idle)
        for (mode, quoted, rewrote, canReopen) in [(TapEmit.emptyReset, false, false, true),
                                                   (.selection, false, false, true),
                                                   (.backspace, true, false, true),     // smart quote
                                                   (.backspace, false, true, true),     // shortcut / auto-restore / retro
                                                   (.backspace, false, false, false)] { // second boundary, restored word
            let ok = ReopenKeystreamTrust.arms(emitMode: mode, boundary: " ", smartQuoted: quoted,
                                               rewrote: rewrote, canReopen: canReopen)
            XCTAssertEqual(Junk.afterBoundary(armed: ok, boundary: " "), .idle)
        }
        // Return / Tab never arm (not printable).
        XCTAssertFalse(ReopenKeystreamTrust.arms(emitMode: .backspace, boundary: "\t", smartQuoted: false,
                                                 rewrote: false, canReopen: true))
    }

    // MARK: The reported sequence

    func testOneStrayKeyThenOneBackspaceIsReady() {
        var j = armed()
        XCTAssertFalse(j.expectsBoundaryDelete)           // K = 0 is the #163 path, not this one
        XCTAssertNil(j.noteWordKey(key, engineWasEmpty: true, emit: one, engineIsEmpty: false))
        XCTAssertEqual(j.phase, .typing)
        XCTAssertEqual(j.keys, 1); XCTAssertEqual(j.onScreen, 1); XCTAssertEqual(j.peak, 1)
        XCTAssertFalse(j.expectsBoundaryDelete)
        XCTAssertNil(j.noteBackspace(key, emit: .init(deleted: 1, inserted: 0), engineIsEmpty: true))
        XCTAssertEqual(j.phase, .ready)
        XCTAssertTrue(j.expectsBoundaryDelete)
        XCTAssertNil(j.refusalBeforeScreen(key, reEditEnabled: true, canReopenParked: true))
    }

    /// Characters on screen are counted, not keys: "aa" is two keys and one "â".
    func testCountsCharactersOnScreenNotKeys() {
        var j = armed()
        XCTAssertNil(j.noteWordKey(key, engineWasEmpty: true, emit: one, engineIsEmpty: false))
        XCTAssertNil(j.noteWordKey(key, engineWasEmpty: false, emit: .init(deleted: 1, inserted: 1),
                                   engineIsEmpty: false))
        XCTAssertEqual(j.keys, 2); XCTAssertEqual(j.onScreen, 1); XCTAssertEqual(j.peak, 1)
        XCTAssertNil(j.noteBackspace(key, emit: .init(deleted: 1, inserted: 0), engineIsEmpty: true))
        XCTAssertTrue(j.expectsBoundaryDelete)
    }

    func testSeveralStrayKeysNeedAsManyBackspaces() {
        var j = typed(3)
        XCTAssertEqual(j.onScreen, 3)
        XCTAssertNil(j.noteBackspace(key, emit: .init(deleted: 1, inserted: 0), engineIsEmpty: false))
        XCTAssertEqual(j.phase, .deleting)
        XCTAssertFalse(j.expectsBoundaryDelete)
        XCTAssertNil(j.noteBackspace(key, emit: .init(deleted: 1, inserted: 0), engineIsEmpty: false))
        XCTAssertFalse(j.expectsBoundaryDelete)
        XCTAssertNil(j.noteBackspace(key, emit: .init(deleted: 1, inserted: 0), engineIsEmpty: true))
        XCTAssertTrue(j.expectsBoundaryDelete)
        XCTAssertEqual(j.peak, 3)
    }

    /// A ⌫ that recomposes instead of deleting one character (tone removed, freeze
    /// lifted…) is still counted from what it emitted.
    func testBackspaceThatRecomposesKeepsTheCount() {
        var j = typed(3)
        XCTAssertNil(j.noteBackspace(key, emit: .init(deleted: 3, inserted: 2), engineIsEmpty: false))
        XCTAssertEqual(j.onScreen, 2)
        XCTAssertEqual(j.phase, .deleting)
    }

    // MARK: Disarm rules

    func testCapOnStrayKeys() {
        var j = typed(Junk.maxKeys)
        XCTAssertTrue(j.isArmed)
        XCTAssertEqual(j.noteWordKey(key, engineWasEmpty: false, emit: one, engineIsEmpty: false), .tooManyKeys)
        XCTAssertEqual(j, .idle)
        XCTAssertEqual(Junk.maxKeys, 8)
    }

    func testEmitModeOtherThanBackspaceDisarmsAtEveryStep() {
        for mode in [TapEmit.selection, .emptyReset] {
            let k = Junk.Key(emitMode: mode)
            var a = armed()
            XCTAssertEqual(a.noteWordKey(k, engineWasEmpty: true, emit: one, engineIsEmpty: false), .emitMode)
            XCTAssertEqual(a, .idle)
            var b = typed(1)
            XCTAssertEqual(b.noteBackspace(k, emit: .init(deleted: 1, inserted: 0), engineIsEmpty: true), .emitMode)
            XCTAssertEqual(b, .idle)
            XCTAssertEqual(ready().refusalBeforeScreen(k, reEditEnabled: true, canReopenParked: true), .emitMode)
        }
    }

    /// activateServer / app activation since the previous key (ReEditRefocus ≠ stable).
    func testFocusChangeDisarmsAtEveryStep() {
        let k = Junk.Key(focusStable: false)
        var a = armed()
        XCTAssertEqual(a.noteWordKey(k, engineWasEmpty: true, emit: one, engineIsEmpty: false), .focusChanged)
        var b = typed(2)
        XCTAssertEqual(b.noteBackspace(k, emit: .init(deleted: 1, inserted: 0), engineIsEmpty: false), .focusChanged)
        XCTAssertEqual(b, .idle)
        XCTAssertEqual(ready().refusalBeforeScreen(k, reEditEnabled: true, canReopenParked: true), .focusChanged)
    }

    /// A held key (letters or ⌫) is not this gesture.
    func testKeyRepeatDisarmsAtEveryStep() {
        let k = Junk.Key(isRepeat: true)
        var a = typed(1)
        XCTAssertEqual(a.noteWordKey(k, engineWasEmpty: false, emit: one, engineIsEmpty: false), .keyRepeat)
        var b = typed(2)
        XCTAssertEqual(b.noteBackspace(k, emit: .init(deleted: 1, inserted: 0), engineIsEmpty: false), .keyRepeat)
        XCTAssertEqual(ready().refusalBeforeScreen(k, reEditEnabled: true, canReopenParked: true), .keyRepeat)
    }

    func testAutoCapitalisedOrDeadKeyDisarms() {
        var a = armed()
        XCTAssertEqual(a.noteWordKey(key, engineWasEmpty: true, emit: one, engineIsEmpty: false,
                                     autoCapitalized: true), .autoCapitalized)
        XCTAssertEqual(a, .idle)
        var b = armed()
        XCTAssertEqual(b.noteWordKey(key, engineWasEmpty: true, emit: one, engineIsEmpty: false,
                                     deadKey: true), .deadKey)
        XCTAssertEqual(b, .idle)
    }

    /// "W␣ab⌫c…": K keys then K+1 ⌫ with nothing in between — a letter after a ⌫ ends it.
    func testLetterAfterBackspaceDisarms() {
        var j = typed(2)
        XCTAssertNil(j.noteBackspace(key, emit: .init(deleted: 1, inserted: 0), engineIsEmpty: false))
        XCTAssertEqual(j.noteWordKey(key, engineWasEmpty: false, emit: one, engineIsEmpty: false),
                       .wordKeyAfterDelete)
        XCTAssertEqual(j, .idle)
        var r = ready()
        XCTAssertEqual(r.noteWordKey(key, engineWasEmpty: true, emit: one, engineIsEmpty: false),
                       .wordKeyAfterDelete)
    }

    /// A key that put nothing on screen (engine `.none`), a ⌫ the engine did not apply
    /// (overflowed word → not a replace).
    func testKeyThatDidNotApplyDisarms() {
        var a = armed()
        XCTAssertEqual(a.noteWordKey(key, engineWasEmpty: true, emit: nil, engineIsEmpty: false), .notApplied)
        var b = typed(1)
        XCTAssertEqual(b.noteBackspace(key, emit: nil, engineIsEmpty: false), .notApplied)
        XCTAssertEqual(b, .idle)
    }

    func testCountsThatDisagreeWithTheEngineDisarm() {
        // A key that deletes more than the stray characters on screen would reach the boundary.
        var a = typed(1)
        XCTAssertEqual(a.noteWordKey(key, engineWasEmpty: false, emit: .init(deleted: 2, inserted: 1),
                                     engineIsEmpty: false), .countMismatch)
        // A key after which the engine is empty.
        var b = armed()
        XCTAssertEqual(b.noteWordKey(key, engineWasEmpty: true, emit: one, engineIsEmpty: true), .countMismatch)
        // A key that leaves nothing on screen.
        var c = typed(1)
        XCTAssertEqual(c.noteWordKey(key, engineWasEmpty: false, emit: .init(deleted: 1, inserted: 0),
                                     engineIsEmpty: false), .countMismatch)
        // ⌫: count says 0 but the engine still holds keys — and the reverse.
        var d = typed(1)
        XCTAssertEqual(d.noteBackspace(key, emit: .init(deleted: 1, inserted: 0), engineIsEmpty: false), .countMismatch)
        var e = typed(2)
        XCTAssertEqual(e.noteBackspace(key, emit: .init(deleted: 1, inserted: 0), engineIsEmpty: true), .countMismatch)
        var f = typed(1)
        XCTAssertEqual(f.noteBackspace(key, emit: .init(deleted: 2, inserted: 0), engineIsEmpty: true), .countMismatch)
        for j in [a, b, c, d, e, f] { XCTAssertEqual(j, .idle) }
    }

    /// The first stray key must find the engine empty (a re-edit seed put a word there
    /// otherwise); later keys must find the stray word in it (a reset happened otherwise).
    func testEngineStateMustMatchThePhase() {
        var a = armed()
        XCTAssertEqual(a.noteWordKey(key, engineWasEmpty: false, emit: one, engineIsEmpty: false), .engineState)
        var b = typed(1)
        XCTAssertEqual(b.noteWordKey(key, engineWasEmpty: true, emit: one, engineIsEmpty: false), .engineState)
        var c = armed()
        XCTAssertEqual(c.noteBackspace(key, emit: .init(deleted: 1, inserted: 0), engineIsEmpty: true), .engineState)
        var d = ready()
        XCTAssertEqual(d.noteBackspace(key, emit: .init(deleted: 1, inserted: 0), engineIsEmpty: true), .engineState)
        // The final ⌫ only from .ready.
        XCTAssertEqual(typed(1).refusalBeforeScreen(key, reEditEnabled: true, canReopenParked: true), .engineState)
        XCTAssertEqual(armed().refusalBeforeScreen(key, reEditEnabled: true, canReopenParked: true), .engineState)
    }

    func testFinalBackspaceNeedsTheSettingAndTheSnapshot() {
        XCTAssertEqual(ready().refusalBeforeScreen(key, reEditEnabled: false, canReopenParked: true), .featureOff)
        XCTAssertEqual(ready().refusalBeforeScreen(key, reEditEnabled: true, canReopenParked: false), .noSnapshot)
    }

    // MARK: Screen evidence

    func testVerdictTable() {
        XCTAssertEqual(Junk.verdict(screen: .agrees, axDetectApp: true), .reopen(screenChecked: true))
        XCTAssertEqual(Junk.verdict(screen: .agrees, axDetectApp: false), .reopen(screenChecked: true))
        XCTAssertEqual(Junk.verdict(screen: .disagrees, axDetectApp: true), .refuse(.screenDisagrees))
        XCTAssertEqual(Junk.verdict(screen: .disagrees, axDetectApp: false), .refuse(.screenDisagrees))
        XCTAssertEqual(Junk.verdict(screen: .unreadable, axDetectApp: false), .refuse(.screenUnreadable))
        // AX-blind editor (Codex composer, plain terminal): the keystream count alone.
        XCTAssertEqual(Junk.verdict(screen: .noCaret, axDetectApp: false), .reopen(screenChecked: false))
        // Browser without a caret: an unreliable read, not a blind editor — refused (#163 rule kept).
        XCTAssertEqual(Junk.verdict(screen: .noCaret, axDetectApp: true), .refuse(.browserWithoutCaret))
    }

    func testScreenAgreesOnlyOnWordPlusBoundary() {
        let j = ready()                                   // one stray character was on screen
        XCTAssertEqual(j.screenWindow(wordLength: 4), 6)
        XCTAssertTrue(j.screenAgrees(textBeforeCaret: "thây ", word: "thây"))
        XCTAssertTrue(j.screenAgrees(textBeforeCaret: "em thây ", word: "thây"))
        // AX has not applied the last ⌫ yet (#62 lag): the stray letter is still shown.
        XCTAssertTrue(j.screenAgrees(textBeforeCaret: "thây s", word: "thây"))
        // …but never more stale characters than were ever on screen,
        XCTAssertFalse(j.screenAgrees(textBeforeCaret: "thây sa", word: "thây"))
        // …and never something that is not a letter after the boundary.
        XCTAssertFalse(j.screenAgrees(textBeforeCaret: "thây  ", word: "thây"))
        XCTAssertFalse(j.screenAgrees(textBeforeCaret: "thây 1", word: "thây"))
        // The app changed the word (autocorrect), swallowed the boundary, or has a different one.
        XCTAssertFalse(j.screenAgrees(textBeforeCaret: "thấy ", word: "thây"))
        XCTAssertFalse(j.screenAgrees(textBeforeCaret: "Thây ", word: "thây"))
        XCTAssertFalse(j.screenAgrees(textBeforeCaret: "thây", word: "thây"))
        XCTAssertFalse(j.screenAgrees(textBeforeCaret: "thây,", word: "thây"))
        XCTAssertFalse(j.screenAgrees(textBeforeCaret: "ây ", word: "thây"))          // shorter than the word
        XCTAssertFalse(j.screenAgrees(textBeforeCaret: "", word: "thây"))
        XCTAssertFalse(j.screenAgrees(textBeforeCaret: "thây ", word: ""))
        // NFD field ("a" + U+0302): canonically equal, not the same UTF-16 — refused.
        XCTAssertFalse(j.screenAgrees(textBeforeCaret: "tha\u{302}y ", word: "thây"))
    }

    func testScreenLagAllowanceIsThePeakOnScreen() {
        var j = armed(",")
        XCTAssertNil(j.noteWordKey(key, engineWasEmpty: true, emit: one, engineIsEmpty: false))
        XCTAssertNil(j.noteWordKey(key, engineWasEmpty: false, emit: one, engineIsEmpty: false))
        XCTAssertNil(j.noteBackspace(key, emit: .init(deleted: 1, inserted: 0), engineIsEmpty: false))
        XCTAssertNil(j.noteBackspace(key, emit: .init(deleted: 1, inserted: 0), engineIsEmpty: true))
        XCTAssertEqual(j.peak, 2)
        XCTAssertTrue(j.screenAgrees(textBeforeCaret: "toan,", word: "toan"))
        XCTAssertTrue(j.screenAgrees(textBeforeCaret: "toan,a", word: "toan"))
        XCTAssertTrue(j.screenAgrees(textBeforeCaret: "toan,ab", word: "toan"))
        XCTAssertFalse(j.screenAgrees(textBeforeCaret: "toan,abc", word: "toan"))
        XCTAssertFalse(j.screenAgrees(textBeforeCaret: "toan ab", word: "toan"))      // boundary was ","
    }

    func testEmitOfEngineActions() {
        XCTAssertEqual(TerminalTapController.junkEmit(.passthrough, isBackspace: false), .oneCharacter)
        XCTAssertNil(TerminalTapController.junkEmit(.none, isBackspace: false))
        XCTAssertEqual(TerminalTapController.junkEmit(.replace(backspaces: 2, insert: "ấy"), isBackspace: false),
                       .init(deleted: 2, inserted: 2))
        XCTAssertEqual(TerminalTapController.junkEmit(.replace(backspaces: 1, insert: ""), isBackspace: true),
                       .init(deleted: 1, inserted: 0))
        // ⌫ the engine did not apply (overflowed word): the tap swallows that key.
        XCTAssertNil(TerminalTapController.junkEmit(.passthrough, isBackspace: true))
        XCTAssertNil(TerminalTapController.junkEmit(.none, isBackspace: true))
    }

    func testReasonsNameNoText() {
        XCTAssertTrue(Junk.Disarm.tooManyKeys.reason.contains("8"))
        XCTAssertEqual(Junk.Disarm.browserWithoutCaret.reason, "no AX caret; browser, keystream not trusted")
        XCTAssertEqual(Junk.Disarm.screenDisagrees.reason, "screen disagrees")
    }

    /// Hot path: the stored value is copied and cleared on every key — it must stay tiny.
    func testTrackerIsAFewBytes() {
        XCTAssertLessThanOrEqual(MemoryLayout<Junk>.size, 8)
    }
}

// MARK: - The tap's wiring, replayed on a model screen

/// The key handling of `TerminalTapController.handle` that touches re-open / re-edit,
/// step for step (same order, same pure functions), with the app's text as a String.
/// Timing is explicit so the reporter's 89–374ms can be replayed.
private struct TapModel {
    enum AX { case live, lagging(String), blind, unreadable }

    var engine: TelexEngine = {
        var e = TelexEngine()
        e.freeMarking = true; e.simpleTelex = true; e.liveSpellCheck = true
        return e
    }()
    var screen = ""
    var emitMode = TapEmit.backspace
    var axDetectApp = true                    // Chrome page content, like the report
    var ax = AX.live
    var reEditEnabled = true
    var nowMs: UInt64 = 10_000
    var focusStable = true

    private var armed = false
    private var junk = Junk.idle
    private var lastWasBoundary = false
    private var lastDeleteMs: UInt64 = 0
    private(set) var verdicts: [ReEditTapGate.Verdict] = []
    private(set) var reopens = 0
    private(set) var refusals: [Junk.Disarm] = []

    private var key: Junk.Key { .init(emitMode: emitMode, focusStable: focusStable, isRepeat: false) }

    private mutating func apply(_ a: TelexAction, typed: Character?) {
        switch a {
        case .passthrough: if let typed { screen.append(typed) }
        case .none: break
        case let .replace(bs, insert): screen.removeLast(bs); screen += insert
        }
    }

    private func axText() -> String? {
        switch ax {
        case .live: return screen
        case let .lagging(s): return s
        case .blind, .unreadable: return nil
        }
    }

    /// tryReopenAfterJunkTap.
    private mutating func reopenAfterJunk(_ j: Junk) -> Bool {
        if let why = j.refusalBeforeScreen(key, reEditEnabled: reEditEnabled,
                                           canReopenParked: engine.canReopenParkedCommit) {
            engine.forgetLastCommit(); refusals.append(why); return false
        }
        if case .blind = ax {
            if case let .refuse(why) = Junk.verdict(screen: .noCaret, axDetectApp: axDetectApp) {
                engine.forgetLastCommit(); refusals.append(why); return false
            }
            return engine.reopenParkedCommit() != nil
        }
        guard let word = engine.reopenParkedCommit() else { refusals.append(.noSnapshot); return false }
        let screenState: Junk.Screen = axText().map {
            j.screenAgrees(textBeforeCaret: String($0.suffix(j.screenWindow(wordLength: word.count))), word: word)
                ? .agrees : .disagrees
        } ?? .unreadable
        if case let .refuse(why) = Junk.verdict(screen: screenState, axDetectApp: false) {
            engine.reset(); refusals.append(why); return false
        }
        return true
    }

    /// One physical key, `gap` ms after the previous one. "\u{8}" = ⌫.
    mutating func press(_ ch: Character, gap: UInt64 = 150) {
        nowMs += gap
        let wasArmed = armed; armed = false
        var j = junk; junk = .idle
        if ch == "\u{8}" {
            lastWasBoundary = false
            lastDeleteMs = nowMs
            if engine.isEmpty {
                var reopened = false
                if j.expectsBoundaryDelete {
                    reopened = reopenAfterJunk(j)
                } else if reEditEnabled, engine.canReopenLastCommit {
                    // tryReopenLastCommitTap, AX-verified branch (K = 0, unchanged).
                    if emitMode == .backspace, let text = axText(), let word = engine.reopenLastCommit() {
                        if text.dropLast().hasSuffix(word) { reopened = true } else { engine.reset() }
                    } else if emitMode == .backspace, case .blind = ax,
                              ReopenKeystreamTrust.allows(armed: wasArmed, emitMode: emitMode, axDetectApp: axDetectApp) {
                        reopened = engine.reopenLastCommit() != nil
                    } else {
                        engine.forgetLastCommit()
                    }
                }
                if reopened { reopens += 1 } else { engine.resetContext() }
                if !screen.isEmpty { screen.removeLast() }          // the real ⌫ reaches the app
                return
            }
            let a = engine.backspace()
            apply(a, typed: nil)
            if j.isArmed {
                if let why = j.noteBackspace(key, emit: TerminalTapController.junkEmit(a, isBackspace: true),
                                             engineIsEmpty: engine.isEmpty) { refusals.append(why) }
                junk = j
            }
            return
        }
        guard let ascii = ch.asciiValue, ch.isLetter else {
            // Boundary path (space / punctuation).
            lastWasBoundary = true
            let a = engine.commitBoundary(autoRestore: true, boundary: ch)
            apply(a, typed: nil)
            screen.append(ch)
            armed = ReopenKeystreamTrust.arms(emitMode: emitMode, boundary: ch, smartQuoted: false,
                                              rewrote: a != .none, canReopen: engine.canReopenLastCommit)
            junk = .afterBoundary(armed: armed, boundary: ch)
            return
        }
        // Word key: the re-edit gate first (unchanged), then the engine.
        let tone = TelexInputController.isDiacriticOnlyKey(ascii, vni: false)
        let verdict = ReEditTapGate.verdict(
            engineIsEmpty: engine.isEmpty, reEditEnabled: reEditEnabled, isDiacriticKey: tone,
            emitMode: emitMode, lastKeyWasBoundary: lastWasBoundary,
            msSinceDelete: nowMs - lastDeleteMs)
        if verdict != .notCandidate { verdicts.append(verdict) }
        if case .open = verdict, let text = axText(), let word = TelexInputController.trailingWord(text) {
            _ = engine.seed(word)                                   // tryReEditWordTap
        }
        lastWasBoundary = false
        let wasEmpty = engine.isEmpty
        let a = engine.feed(ch)
        if j.isArmed {
            j.noteWordKey(key, engineWasEmpty: wasEmpty, emit: TerminalTapController.junkEmit(a, isBackspace: false),
                          engineIsEmpty: engine.isEmpty)
            junk = j
        }
        apply(a, typed: ch)
    }

    mutating func type(_ s: String, gap: UInt64 = 150) { for c in s { press(c, gap: gap) } }

    // Keys / events that never reach the two continuing paths: the tap clears both
    // memories at the top of the keyDown (or in the click branch) and does this.
    mutating func click() { nowMs += 150; armed = false; junk = .idle; lastWasBoundary = false; engine.reset() }
    mutating func chord() {                               // ⌘V, ⌘Z, ⌃A…
        nowMs += 150; armed = false; junk = .idle
        if !engine.isEmpty || engine.canReopenLastCommit { engine.reset() }
    }
    mutating func navigation() {                          // ← → Home End ↑ ↓ forward-delete
        nowMs += 150; armed = false; junk = .idle; lastWasBoundary = true
        apply(engine.commitBoundary(autoRestore: true), typed: nil)
        engine.forgetLastCommit()
    }
    mutating func returnOrTab() {
        nowMs += 150; armed = false; junk = .idle; lastWasBoundary = true
        apply(engine.commitBoundary(autoRestore: true), typed: nil)
        engine.forgetLastCommit()
    }
}

final class Issue227TapFlowTests: XCTestCase {

    private let bs: Character = "\u{8}"

    /// The report, at each of the six logged gaps between the last ⌫ and the tone key.
    func testReporterSequenceAtEveryLoggedTiming() {
        for ms: UInt64 in [89, 128, 134, 166, 230, 374] {
            var m = TapModel()
            m.type("thaay s")
            XCTAssertEqual(m.screen, "thây s")
            m.press(bs); m.press(bs)
            XCTAssertEqual(m.screen, "thây")
            XCTAssertEqual(m.reopens, 1, "\(ms)ms")
            XCTAssertEqual(m.engine.composed, "thây")
            m.press("s", gap: ms)
            XCTAssertEqual(m.screen, "thấy", "\(ms)ms")
            // The only re-edit candidate was the stray `s` right after the space; the
            // tone key after the two ⌫ is a mid-word key now — no seed, no cooldown.
            XCTAssertEqual(m.verdicts, [.skip(.boundary)], "\(ms)ms")
            XCTAssertEqual(m.refusals, [])
        }
    }

    /// Before the fix (same keys, accounting unavailable): the log lines of the report.
    func testWithoutTheAccountingTheOldCooldownSkipIsWhatHappens() {
        for ms: UInt64 in [89, 128, 134, 166, 230, 374] {
            var m = TapModel()
            m.reEditEnabled = true
            m.type("thaay s")
            m.press(bs)
            m.chord()                                     // anything in between: old behaviour
            m.press(bs)
            XCTAssertEqual(m.reopens, 0)
            m.press("s", gap: ms)
            XCTAssertEqual(m.screen, "thâys")
            XCTAssertEqual(m.verdicts, [.skip(.boundary), .skip(.deleteCooldown(ms: ms))])
        }
    }

    /// AX still shows the stray letter (it lags the ⌫, #62): corroborated all the same.
    func testLaggingAXTreeStillAgrees() {
        var m = TapModel()
        m.type("thaay s")
        m.press(bs)
        m.ax = .lagging("thây s")
        m.press(bs)
        XCTAssertEqual(m.reopens, 1)
        m.ax = .live
        m.press("s", gap: 89)
        XCTAssertEqual(m.screen, "thấy")
    }

    /// The app rewrote the word on space (autocorrect) and AX shows it: no re-open,
    /// and the tone key meets the old cooldown gate.
    func testScreenThatDisagreesKeepsOldBehaviour() {
        var m = TapModel()
        m.type("thaay s")
        m.press(bs)
        m.ax = .lagging("Thầy ")
        m.press(bs)
        XCTAssertEqual(m.reopens, 0)
        XCTAssertEqual(m.refusals, [.screenDisagrees])
        XCTAssertTrue(m.engine.isEmpty)
        XCTAssertFalse(m.engine.canReopenParkedCommit)
        m.press("s", gap: 120)
        XCTAssertEqual(m.verdicts.last, .skip(.deleteCooldown(ms: 120)))
    }

    /// AX-blind editor that is not a browser (Codex composer, plain terminal): the
    /// keystream count alone, as #163 RC2 does for ⌫ right after the boundary.
    func testAXBlindEditorUsesTheKeystreamCount() {
        var m = TapModel()
        m.axDetectApp = false
        m.ax = .blind
        m.type("toan s")
        m.press(bs); m.press(bs)
        XCTAssertEqual(m.reopens, 1)
        m.press("s", gap: 89)
        XCTAssertEqual(m.screen, "toán")
    }

    /// Browser field with no AX caret: refused, exactly like the K = 0 rule.
    func testBrowserWithoutAXCaretIsRefused() {
        var m = TapModel()
        m.ax = .blind
        m.type("toan s")
        m.press(bs); m.press(bs)
        XCTAssertEqual(m.reopens, 0)
        XCTAssertEqual(m.refusals, [.browserWithoutCaret])
        m.press("s", gap: 89)
        XCTAssertEqual(m.screen, "toans")
    }

    func testAXTextUnreadableIsRefused() {
        var m = TapModel()
        m.type("toan s")
        m.press(bs)
        m.ax = .unreadable
        m.press(bs)
        XCTAssertEqual(m.reopens, 0)
        XCTAssertEqual(m.refusals, [.screenUnreadable])
    }

    /// "Sửa dấu từ đã gõ" off: nothing re-opens (the setting this rides on).
    func testFeatureOffNeverReopens() {
        var m = TapModel()
        m.reEditEnabled = false
        m.type("thaay s")
        m.press(bs); m.press(bs)
        XCTAssertEqual(m.reopens, 0)
        m.press("s", gap: 600)
        XCTAssertEqual(m.screen, "thâys")
    }

    /// Omnibox emit modes never arm (excluded as everywhere).
    func testOmniboxModesNeverArm() {
        for mode in [TapEmit.selection, .emptyReset] {
            var m = TapModel()
            m.emitMode = mode
            m.type("thaay s")
            m.press(bs); m.press(bs)
            XCTAssertEqual(m.reopens, 0)
            m.press("s", gap: 600)
            XCTAssertEqual(m.screen, "thâys")
        }
    }

    /// Two keys that composed ONE character ("aa" → "â"): one ⌫ empties the stray
    /// word, the next one deletes the space.
    func testStrayKeysThatComposedOneCharacter() {
        var m = TapModel()
        m.type("toan aa")
        XCTAssertEqual(m.screen, "toan â")
        m.press(bs)
        XCTAssertEqual(m.screen, "toan ")
        m.press(bs)
        XCTAssertEqual(m.reopens, 1)
        m.press("s", gap: 89)
        XCTAssertEqual(m.screen, "toán")
    }

    func testThreeStrayKeysThreeBackspacesPlusOne() {
        var m = TapModel()
        m.type("toan, abc")
        m.press(bs); m.press(bs)
        XCTAssertEqual(m.reopens, 0)
        m.press(bs)
        XCTAssertEqual(m.screen, "toan, ")               // "W," then a space: two boundaries
        XCTAssertEqual(m.reopens, 0)
        var n = TapModel()
        n.type("toan,abc")
        n.press(bs); n.press(bs); n.press(bs)
        XCTAssertEqual(n.screen, "toan,")
        n.press(bs)
        XCTAssertEqual(n.reopens, 1)
        n.press("s", gap: 100)
        XCTAssertEqual(n.screen, "toán")
    }

    /// The (K+2)th ⌫ deletes into the re-opened word like any ⌫ in a word, and the
    /// word goes on from there.
    func testOneMoreBackspaceEditsTheReopenedWord() {
        var m = TapModel()
        m.type("thaay s")
        m.press(bs); m.press(bs); m.press(bs)
        XCTAssertEqual(m.screen, "thâ")
        XCTAssertEqual(m.engine.composed, "thâ")
        m.type("ys")
        XCTAssertEqual(m.screen, "thấy")
    }

    /// More stray keys than the cap: an ordinary next word; deleting it all and the
    /// space re-opens nothing.
    func testMoreThanEightStrayKeysIsJustTheNextWord() {
        var m = TapModel()
        m.type("toan bcdghklmn")                          // 9 letters
        for _ in 0..<10 { m.press(bs) }
        XCTAssertEqual(m.screen, "toan")
        XCTAssertEqual(m.reopens, 0)
        m.press("s", gap: 600)                            // past the cooldown: the AX seed, as before
        XCTAssertEqual(m.screen, "toán")
        XCTAssertEqual(m.verdicts.last, .open(afterNavigation: false))
    }

    /// A second boundary among the stray keys ("W␣x␣"): the word is no longer the last
    /// one — the first ⌫ re-opens "x" (the unchanged #40 path), nothing re-opens W.
    func testSecondBoundaryAmongTheStrayKeys() {
        var m = TapModel()
        m.type("thaay x ")
        m.press(bs)
        XCTAssertEqual(m.reopens, 1)
        XCTAssertEqual(m.engine.composed, "x")
        m.press(bs); m.press(bs)
        XCTAssertEqual(m.screen, "thây")
        XCTAssertEqual(m.reopens, 1)
        m.press("s", gap: 100)
        XCTAssertEqual(m.screen, "thâys")
        XCTAssertEqual(m.verdicts.last, .skip(.deleteCooldown(ms: 100)))
    }

    /// A letter after a ⌫ ("W␣ab⌫c"): not K keys then K+1 ⌫.
    func testLetterBetweenTheBackspaces() {
        var m = TapModel()
        m.type("toan ab")
        m.press(bs)
        m.press("c")
        m.press(bs); m.press(bs); m.press(bs)
        XCTAssertEqual(m.screen, "toan")
        XCTAssertEqual(m.reopens, 0)
    }

    /// Click, chord (paste / undo / app switch), navigation, Return / Tab anywhere in
    /// the sequence: old behaviour, key for key.
    func testAnythingElseInBetweenDisarms() {
        let interruptions: [(String, (inout TapModel) -> Void)] = [
            ("click", { $0.click() }), ("chord", { $0.chord() }),
            ("navigation", { $0.navigation() }), ("return", { $0.returnOrTab() }),
        ]
        for (name, interrupt) in interruptions {
            for at in 0..<3 {                             // after the space / the stray key / the first ⌫
                var m = TapModel()
                m.type("thaay ")
                if at == 0 { interrupt(&m) }
                m.press("s")
                if at == 1 { interrupt(&m) }
                m.press(bs)
                if at == 2 { interrupt(&m) }
                m.press(bs)
                XCTAssertEqual(m.reopens, 0, "\(name) at \(at)")
                m.press("s", gap: 100)
                XCTAssertFalse(m.screen.contains("ấ"), "\(name) at \(at)")   // the tone never reached the word
            }
        }
    }

    func testFocusChangeDuringTheSequenceDisarms() {
        var m = TapModel()
        m.type("thaay s")
        m.focusStable = false
        m.press(bs)
        m.focusStable = true
        m.press(bs)
        XCTAssertEqual(m.reopens, 0)
        XCTAssertEqual(m.refusals, [.focusChanged])
    }

    /// The 7 "previous key was a boundary" lines of the report: a tone key right after
    /// the space with NO ⌫ stays the first letter of a new word (unchanged, #38).
    func testToneKeyRightAfterTheSpaceStillStartsANewWord() {
        var m = TapModel()
        m.type("thaay s")
        XCTAssertEqual(m.screen, "thây s")
        XCTAssertEqual(m.verdicts, [.skip(.boundary)])
        XCTAssertEqual(m.reopens, 0)
    }

    /// Ordinary typing is untouched: words after words, and a typo fixed inside the
    /// next word.
    func testOrdinaryTypingIsUnchanged() {
        var m = TapModel()
        m.type("thaay vieejt nam ")
        XCTAssertEqual(m.screen, "thây việt nam ")
        XCTAssertEqual(m.reopens, 0)
        XCTAssertEqual(m.refusals, [])
        var n = TapModel()
        n.type("toi ddi")
        n.press(bs)
        n.type("ang")
        XCTAssertEqual(n.screen, "toi đang")
        XCTAssertEqual(n.reopens, 0)
    }

    /// ⌫ right after the boundary (K = 0) is the unchanged #40 / #163 path.
    func testBackspaceRightAfterTheBoundaryIsTheOldPath() {
        var m = TapModel()
        m.type("thasy ")
        m.press(bs)
        XCTAssertEqual(m.reopens, 1)
        m.press("a")
        XCTAssertEqual(m.screen, "thấy")
    }
}
