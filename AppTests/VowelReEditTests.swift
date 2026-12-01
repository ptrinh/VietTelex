import XCTest
@testable import VietTelex
@testable import TelexCore

/// #169 trên máy tính (01/12/2026): a / e / o thêm mũ cho từ liền trước con trỏ khi kết quả vẫn
/// là tiếng Việt; không thì phím là chữ thường như cũ.
final class VowelReEditTests: XCTestCase {
    private func result(_ word: String, _ key: Character) -> String? {
        guard var e = TelexInputController.vowelReEditSeed(base: TelexEngine(), word: word, key: key) else { return nil }
        _ = e.feed(key)
        return e.composed
    }

    func testVowelKeyAddsTheCircumflexToAVietnameseWord() {
        XCTAssertEqual(result("to", "o"), "tô")
        XCTAssertEqual(result("man", "a"), "mân")
        XCTAssertEqual(result("te", "e"), "tê")
        XCTAssertEqual(result("mới", "o"), "mối")
        XCTAssertEqual(result("To", "o"), "Tô")
    }

    func testOrdinaryLetterWhenNoMarkIsAddedOrTheWordIsNotVietnamese() {
        XCTAssertNil(result("ban", "o"))     // "bano": thêm chữ, không thêm mũ
        XCTAssertNil(result("xin", "a"))
        XCTAssertNil(result("to", "a"))      // "toa": chữ mới
        XCTAssertNil(result("tô", "o"))      // đã có mũ: gõ lại là bỏ mũ / thêm chữ — không sửa
    }

    func testKeysAndTheBaseEngineAreUntouched() {
        XCTAssertTrue(TelexInputController.isVowelReEditKey(UInt8(ascii: "a"), vni: false))
        XCTAssertTrue(TelexInputController.isVowelReEditKey(UInt8(ascii: "O"), vni: false))
        XCTAssertFalse(TelexInputController.isVowelReEditKey(UInt8(ascii: "u"), vni: false))
        XCTAssertFalse(TelexInputController.isVowelReEditKey(UInt8(ascii: "d"), vni: false))
        XCTAssertFalse(TelexInputController.isVowelReEditKey(UInt8(ascii: "a"), vni: true))   // VNI: không
        let base = TelexEngine()
        _ = TelexInputController.vowelReEditSeed(base: base, word: "ban", key: "o")
        XCTAssertTrue(base.isEmpty)
    }
}
