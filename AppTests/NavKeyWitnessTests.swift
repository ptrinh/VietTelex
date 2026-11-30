import XCTest
@testable import VietTelex
import TelexCore

/// Word-table cell-jump (maintainer repro 23/08/2026): Word swallows Tab/arrow
/// cell-navigation without forwarding it to the IME, the controller keeps composing
/// the previous cell's word, and the next tone edit writes into the OLD cell. The
/// tap witnesses every physical key and stamps navigation keycodes; the controller
/// consumes at handle() entry and drops its composition when the stamped key was
/// never delivered.
final class NavKeyWitnessTests: XCTestCase {

    override func setUp() {
        super.setUp()
        NavKeyWitness.reset()
    }

    /// The bug: Tab swallowed by Word's table navigation — the next letter must
    /// report the swallow so the controller drops the previous cell's composition.
    func testSwallowedTabThenLetterDrops() {
        NavKeyWitness.stamp(keycode: 48)                       // Tab, never delivered
        XCTAssertTrue(NavKeyWitness.consume(keycode: 45))      // 'n' arrives → drop
        XCTAssertFalse(NavKeyWitness.consume(keycode: 45))     // one-shot: cleared
    }

    /// Normal apps deliver Tab to the IME: same keycode consumes the stamp with NO
    /// drop, so the Tab boundary path (auto-restore, forgetLastCommit) is untouched.
    func testDeliveredTabDoesNotDrop() {
        NavKeyWitness.stamp(keycode: 48)
        XCTAssertFalse(NavKeyWitness.consume(keycode: 48))     // the Tab itself
        XCTAssertFalse(NavKeyWitness.consume(keycode: 45))     // next letter: clean
    }

    /// The reporter's second trigger: → (right arrow) to the next cell.
    func testSwallowedRightArrowDrops() {
        NavKeyWitness.stamp(keycode: 124)
        XCTAssertTrue(NavKeyWitness.consume(keycode: 45))
    }

    /// Held arrow key (autorepeat) in a normal app: every delivery matches the
    /// latest stamp — never a drop.
    func testAutorepeatArrowNeverDrops() {
        for _ in 0..<3 {
            NavKeyWitness.stamp(keycode: 123)
            XCTAssertFalse(NavKeyWitness.consume(keycode: 123))
        }
    }

    /// Letter keycodes never stamp: plain typing leaves no pending state.
    func testLetterKeysNeverStamp() {
        NavKeyWitness.stamp(keycode: 9)                        // 'v'
        XCTAssertFalse(NavKeyWitness.consume(keycode: 48))
    }

    /// activateServer resets: a stamp from the previous client must not drop the
    /// first word typed in the next app.
    func testResetClearsPendingStamp() {
        NavKeyWitness.stamp(keycode: 48)
        NavKeyWitness.reset()
        XCTAssertFalse(NavKeyWitness.consume(keycode: 45))
    }

    /// iPhone Mirroring (PR #187): Return sends the message without reaching the
    /// IME — the next letter must drop the previous message's word ("nayxchuawnayx").
    func testSwallowedReturnThenLetterDrops() {
        NavKeyWitness.stamp(keycode: 36)                       // Return, sent by the app
        NavKeyWitness.stamp(keycode: 45)                       // tap sees 'n'
        XCTAssertTrue(NavKeyWitness.consume(keycode: 45, swallowsReturn: true))
        XCTAssertFalse(NavKeyWitness.consume(keycode: 45, swallowsReturn: true))   // one-shot
    }

    /// Keypad Enter swallowed the same way.
    func testSwallowedKeypadEnterDrops() {
        NavKeyWitness.stamp(keycode: 76)
        NavKeyWitness.stamp(keycode: 45)
        XCTAssertTrue(NavKeyWitness.consume(keycode: 45, swallowsReturn: true))
    }

    /// Fast "tieengs⏎" in a slow app: the tap stamps Return BEFORE handle() has seen
    /// the "s". That late key belongs to the word — no drop, and the stamp survives
    /// for the key that really follows the Return.
    func testKeyTypedBeforeReturnButDeliveredLateDoesNotDrop() {
        NavKeyWitness.stamp(keycode: 1)                        // 's' (tap)
        NavKeyWitness.stamp(keycode: 36)                       // Return (tap), 's' not handled yet
        XCTAssertFalse(NavKeyWitness.consume(keycode: 1, swallowsReturn: true))    // late 's'
        NavKeyWitness.stamp(keycode: 45)                       // next message: 'n'
        XCTAssertTrue(NavKeyWitness.consume(keycode: 45, swallowsReturn: true))
    }

    /// Every other app: a Return stamp never drops anything, delivered or not.
    func testReturnIsIgnoredOutsideSwallowingClients() {
        NavKeyWitness.stamp(keycode: 36)
        NavKeyWitness.stamp(keycode: 45)
        XCTAssertFalse(NavKeyWitness.consume(keycode: 45))
        NavKeyWitness.stamp(keycode: 48)                       // Tab still works after it
        XCTAssertTrue(NavKeyWitness.consume(keycode: 45))
    }

    /// A client that does deliver Return: the Return boundary path runs as before.
    func testDeliveredReturnDoesNotDrop() {
        NavKeyWitness.stamp(keycode: 36)
        XCTAssertFalse(NavKeyWitness.consume(keycode: 36, swallowsReturn: true))
        NavKeyWitness.stamp(keycode: 45)
        XCTAssertFalse(NavKeyWitness.consume(keycode: 45, swallowsReturn: true))
    }

    /// reset() also forgets the keys counted after a Return.
    func testResetClearsReturnCount() {
        NavKeyWitness.stamp(keycode: 36); NavKeyWitness.stamp(keycode: 45)
        NavKeyWitness.reset()
        NavKeyWitness.stamp(keycode: 36)
        XCTAssertFalse(NavKeyWitness.consume(keycode: 45, swallowsReturn: true))   // nothing seen after it yet
    }

    func testOnlyIPhoneMirroringSwallowsReturn() {
        XCTAssertTrue(ClientPolicy.swallowsReturn("com.apple.ScreenContinuity"))
        XCTAssertFalse(ClientPolicy.swallowsReturn("com.apple.Notes"))
        XCTAssertFalse(ClientPolicy.swallowsReturn(nil))
    }

    /// The nav set is exactly the caret/focus movers; Return/Enter live apart.
    func testNavKeycodeSet() {
        XCTAssertEqual(NavKeyWitness.navKeycodes, [48, 115, 116, 119, 121, 123, 124, 125, 126])
        XCTAssertEqual(NavKeyWitness.returnKeycodes, [36, 76])
    }
}
