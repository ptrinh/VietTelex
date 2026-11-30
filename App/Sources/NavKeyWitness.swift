import Foundation

/// Word tables (Facebook report 22/08/2026, maintainer repro 23/08) swallow the
/// Tab/arrow cell-navigation WITHOUT forwarding the key to the IME: handle() never
/// sees a boundary, the controller keeps composing the previous cell's word, and
/// the next tone edit replaces text at the OLD anchor — Word's offsets are
/// document-global, so that write lands in the previous cell and yanks the caret
/// back there.
///
/// The CGEventTap DOES see every physical key (same process). It stamps navigation
/// keycodes here (tap thread); the IMKit controller consumes at handle() entry
/// (main thread):
/// - the SAME keycode arriving = the app delivered the key normally → the Tab/arrow
///   boundary path runs exactly as before (auto-restore on Tab etc. intact).
/// - a DIFFERENT key arriving while a stamp is pending = the app swallowed the nav
///   key → the word this key would continue was in fact ended somewhere else; the
///   controller must drop its composition before processing the key.
/// Mouse clicks already have this contract via .telexResetComposition — that is why
/// clicking into the next cell worked while Tab did not.
///
/// Without Accessibility (no tap) there is no witness and the Word-table case
/// stays broken — same dependency as every other tap-assisted repair.
enum NavKeyWitness {
    /// Tab, Home, PgUp, End, PgDn, ←, →, ↓, ↑ — keys that move the caret/focus.
    /// ⌘/⌃/⌥ chords never reach stamp() (the tap's chord block returns first);
    /// Shift is allowed — Shift+Tab is the back-cell navigation in Word tables.
    static let navKeycodes: Set<Int64> = [48, 115, 116, 119, 121, 123, 124, 125, 126]

    /// Return (36) and keypad Enter (76). iPhone Mirroring sends the message on
    /// Return WITHOUT forwarding the key to the IME (contributor log 30/11/2026, PR
    /// #187: no boundary-key line, iPhone field cleared, caret back to 0). The
    /// controller kept composing the previous message's last word, so
    /// "mà em ăn sáng chưa"⏎ + "nayx" rewrote "chưa"+"nayx" at the old offset → the
    /// phone appended → "nayxchuawnayx".
    ///
    /// Return is witnessed far more carefully than the nav keys, because it so often
    /// follows the last key of a word within milliseconds:
    /// - only for clients known to swallow it (`swallowsReturn`, decided by the
    ///   caller from ClientPolicy) — everywhere else a Return stamp is discarded;
    /// - the tap runs AHEAD of IMKit delivery: fast "tieengs⏎" in a slow app stamps
    ///   Return before handle() has seen the "s". A key is "after the swallowed
    ///   Return" only once the tap has seen a key after it (`keysAfterReturn`);
    ///   until then the stamp stays pending and the word keeps composing.
    static let returnKeycodes: Set<Int64> = [36, 76]

    private static let lock = NSLock()
    private static var pending: Int64 = -1
    private static var keysAfterReturn = 0

    /// Tap thread, once per physical keyDown that the tap passes through.
    static func stamp(keycode: Int64) {
        let nav = navKeycodes.contains(keycode), ret = returnKeycodes.contains(keycode)
        lock.lock(); defer { lock.unlock() }
        if nav || ret {
            pending = keycode; keysAfterReturn = 0
        } else if pending >= 0, returnKeycodes.contains(pending) {
            keysAfterReturn += 1
        }
    }

    /// Controller (main thread) at handle() entry, for every real keyDown.
    /// Returns true iff a stamped key was never delivered to the IME — the caller
    /// must drop its composition before handling `keycode`.
    /// `swallowsReturn`: this client is known to act on Return without forwarding it.
    static func consume(keycode: Int64, swallowsReturn: Bool = false) -> Bool {
        lock.lock(); defer { lock.unlock() }
        guard pending >= 0 else { return false }
        if returnKeycodes.contains(pending) {
            if pending == keycode || !swallowsReturn { pending = -1; return false }
            // A key typed BEFORE the Return, delivered late: keep waiting.
            if keysAfterReturn == 0 { return false }
            pending = -1
            return true
        }
        let swallowed = pending != keycode
        pending = -1
        return swallowed
    }

    /// Focus moved to another client (activateServer): a stamp left by the previous
    /// app must not leak a drop into the next app's first key.
    static func reset() {
        lock.lock(); pending = -1; keysAfterReturn = 0; lock.unlock()
    }
}
