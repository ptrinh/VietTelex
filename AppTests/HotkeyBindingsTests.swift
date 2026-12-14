import XCTest
import Carbon.HIToolbox
@testable import VietTelex

// Phím tắt tự ghi của VTX: chuỗi lưu phải đọc lại đúng, thiếu khoá thì về mặc định,
// chuỗi rỗng là người dùng đã bỏ phím. Phím Việt/Anh tự ghi đi qua targetFlags.
final class HotkeyBindingsTests: XCTestCase {

    func testComboRoundTripsThroughStorage() {
        let combo = KeyCombo(keyCode: Int64(kVK_ANSI_K), modifiers: [.maskControl, .maskAlternate], label: "K")
        XCTAssertEqual(KeyCombo(stored: combo.stored), combo)
        XCTAssertEqual(combo.display, "⌃⌥ K")
    }

    func testComboDropsIrrelevantFlagsAndNeedsAModifier() {
        let caps = KeyCombo(keyCode: 18, modifiers: [.maskControl, .maskAlphaShift], label: "1")
        XCTAssertEqual(caps.modifiers, .maskControl)
        XCTAssertNil(KeyCombo(stored: "18:0:1"), "a bare key would swallow ordinary typing")
        XCTAssertNil(KeyCombo(stored: "garbage"))
    }

    func testModifierOnlyChordBindings() {
        let ctrlShift = KeyCombo.chord([.maskControl, .maskShift])
        XCTAssertTrue(ctrlShift.isChord)
        XCTAssertEqual(KeyCombo(stored: ctrlShift.stored), ctrlShift)
        XCTAssertEqual(ctrlShift.display, "⌃ ⇧")
        XCTAssertNil(KeyCombo(stored: KeyCombo.chord(.maskCommand).stored),
                     "one modifier alone would fire on every ⌘ tap")
        let table = HotkeyBindings.resolve(stored: ["layoutToggle": ctrlShift.stored])
        XCTAssertEqual(table[.layoutToggle], ctrlShift)
    }

    func testResolveUsesDefaultsAndHonoursCleared() {
        let table = HotkeyBindings.resolve(stored: ["slot2": "", "layoutToggle": "40:524288:K"])
        XCTAssertEqual(table[.slot1], HotkeyAction.slot1.defaultCombo)
        XCTAssertNil(table[.slot2], "empty string = the user cleared it")
        XCTAssertEqual(table[.layoutToggle]?.keyCode, 40)
        XCTAssertEqual(table[.layoutToggle]?.modifiers, .maskAlternate)
    }

    func testDefaultsAreControlDigitsAndControlGrave() {
        XCTAssertEqual(HotkeyAction.slot1.defaultCombo.keyCode, Int64(kVK_ANSI_1))
        XCTAssertEqual(HotkeyAction.slot4.defaultCombo.keyCode, Int64(kVK_ANSI_4))
        XCTAssertEqual(HotkeyAction.layoutToggle.defaultCombo.keyCode, Int64(kVK_ANSI_Grave))
        XCTAssertEqual(HotkeyAction.layoutToggle.defaultCombo.modifiers, .maskControl)
        XCTAssertEqual(HotkeyAction.slot3.slot, 3)
        XCTAssertNil(HotkeyAction.layoutToggle.slot)
    }

    func testRecordedModifierChordForVietEnglish() {
        let optCmd: CGEventFlags = [.maskAlternate, .maskCommand]
        XCTAssertEqual(SwitchHotkey.targetFlags(for: "mods:\(optCmd.rawValue)"), optCmd)
        XCTAssertNil(SwitchHotkey.targetFlags(for: "mods:\(CGEventFlags.maskShift.rawValue)"),
                     "one modifier alone would fire on every ⇧ tap")
        XCTAssertNil(SwitchHotkey.targetFlags(for: "mods:abc"))
        XCTAssertEqual(SwitchHotkey.targetFlags(for: "ctrl-shift"), [.maskControl, .maskShift])
    }
}
