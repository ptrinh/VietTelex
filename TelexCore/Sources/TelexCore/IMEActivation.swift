// IMEActivation.swift
// Tracks whether VietTelex is the active input source, robust to IMK calling
// activateServer / deactivateServer OUT OF ORDER across clients.
//
// The hazard: when focus moves between two clients that both use VietTelex (common
// with macOS "automatically switch to a document's input source" enabled), IMK may
// call the NEW client's activateServer BEFORE the OLD client's deactivateServer.
// Both write one shared "is VietTelex active" flag, so a naive `deactivate → false`
// clobbers the fresh activate: the tap goes dormant while VietTelex is STILL the
// selected input source, and typing silently passes through until a clean focus
// cycle re-runs activateServer last. (Reproduced in iTerm2: leave to another app and
// come back and Vietnamese typing works again, with nothing else changed.)
//
// Fix: the OS-selected input source is the single source of truth; the lifecycle
// calls are only hints. deactivate() turns the flag off ONLY when VietTelex is no
// longer the OS-selected source, so a stale out-of-order deactivate can't clobber it.
// A TIS selection-changed notification recomputes authoritatively (and covers the
// case where per-document switching skips activateServer entirely).
public struct IMEActivation: Sendable, Equatable {
    public private(set) var isActive: Bool
    /// A real key reached the IMK controller since the last lifecycle / TIS event
    /// (activate, deactivate, selection-changed notification). IMKit routes keys ONLY to
    /// the selected input method, so this is proof VietTelex is selected NOW — stronger
    /// than a TIS read. Issue #217: see `reconcileNotSelected()`.
    public private(set) var imkKeySinceSwitch = false

    public init(isActive: Bool = false) { self.isActive = isActive }

    /// activateServer: VietTelex is active for the focused client.
    public mutating func activate() { isActive = true; imkKeySinceSwitch = false }

    /// deactivateServer: a client lost VietTelex. `stillSelected` = whether VietTelex
    /// is STILL the OS-selected keyboard input source at this instant. A late,
    /// out-of-order deactivate from a previously focused client fires while VietTelex
    /// is still selected → ignore it so it can't turn the tap off under our feet.
    public mutating func deactivate(stillSelected: Bool) {
        if !stillSelected { isActive = false }
        imkKeySinceSwitch = false
    }

    /// TIS "selected keyboard input source changed" notification — authoritative.
    public mutating func selectionChanged(isVietTelex: Bool) {
        isActive = isVietTelex
        imkKeySinceSwitch = false
    }

    /// A real key reached the IMK controller (turn-ON self-heal). Returns true when this
    /// flipped a stale `isActive == false` back on. NOT a switch event: it records the
    /// proof instead of clearing it.
    @discardableResult
    public mutating func noteIMKKey() -> Bool {
        imkKeySinceSwitch = true
        guard !isActive else { return false }
        isActive = true
        return true
    }

    public enum ReconcileOutcome: Equatable, Sendable {
        /// Already inactive — nothing to do.
        case alreadyInactive
        /// Stale `isActive` corrected to false (a missed switch away from VietTelex).
        case deactivated
        /// TIS says another source, but an IMK key since the last switch event proves
        /// VietTelex is selected: the TIS read is wrong, stay active.
        case contradictedByIMKKey
    }

    /// The tap's throttled self-heal found the TIS selection is NOT VietTelex. It exists
    /// for a switch whose events all read the OUTGOING source — after such a switch no
    /// key reaches IMK any more, so `imkKeySinceSwitch` is false (the switch event
    /// cleared it) and the stale flag is corrected.
    ///
    /// Issue #217 (macOS 26.6.2, Chromium page): the TIS read in our process reported
    /// another source while VietTelex WAS selected. Every reconcile flipped the tap
    /// dormant, the very next key slipped to IMK (raw, unseen by the tap engine) and
    /// self-healed — once per word: "we" → "ưe", "was" → "ứa", "war" → "ửa"/"war".
    /// A key that reached IMK since the last switch event outranks that read.
    public mutating func reconcileNotSelected() -> ReconcileOutcome {
        guard isActive else { return .alreadyInactive }
        if imkKeySinceSwitch { return .contradictedByIMKKey }
        isActive = false
        return .deactivated
    }
}
