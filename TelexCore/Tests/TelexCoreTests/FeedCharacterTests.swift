import XCTest
@testable import TelexCore

// feed(_:) lấy mã ASCII của phím từ dạng UTF-8 một byte (không qua `Character.asciiValue`).
// Hai cách phải khớp nhau trên mọi ký tự: phím ASCII được xử lý như cũ, mọi thứ khác —
// kể cả "\r\n" (trường hợp duy nhất asciiValue trả một giá trị cho ký tự nhiều byte) — đi
// thẳng qua mà không đụng tới từ đang gõ.
final class FeedCharacterTests: XCTestCase {

    func testEveryAsciiCharacterMatchesAsciiValueClassification() {
        for vni in [false, true] {
            for brackets in [false, true] {
                for byte in UInt8(0)...127 {
                    let ch = Character(Unicode.Scalar(byte))
                    XCTAssertEqual(ch.asciiValue, byte)
                    var e = TelexEngine()
                    e.vniMode = vni; e.bracketVowels = brackets
                    let isKey = isLetter(byte) || (vni && isDigit(byte))
                        || (brackets && TelexEngine.bracketVowel(byte) != nil)
                    let action = e.feed(ch)
                    XCTAssertEqual(e.isEmpty, !isKey, "byte \(byte) vni=\(vni) brackets=\(brackets)")
                    if !isKey { XCTAssertEqual(action, .passthrough, "byte \(byte)") }
                }
            }
        }
    }

    func testNonAsciiAndMultiScalarCharactersPassThroughUntouched() {
        let odd: [Character] = ["\r\n", "é", "đ", "ư", "a\u{301}", "e\u{302}\u{301}", "😀", "👨‍👩‍👧", "１", "Ａ",
                                "\u{2019}", "\u{00A0}", "ß", "中"]
        for vni in [false, true] {
            for ch in odd {
                var e = TelexEngine()
                e.vniMode = vni; e.bracketVowels = true
                var twin = e                                   // không nhận ký tự lạ
                for k in "tieen" { _ = e.feed(k); _ = twin.feed(k) }
                let composed = e.composed, raw = e.rawKeystrokes
                XCTAssertEqual(e.feed(ch), .passthrough, "\(ch.unicodeScalars.map { $0.value })")
                XCTAssertEqual(e.composed, composed)
                XCTAssertEqual(e.rawKeystrokes, raw)
                // Từ vẫn gõ tiếp được như chưa có gì xảy ra.
                let tone: Character = vni ? "1" : "s"
                XCTAssertEqual(e.feed(tone), twin.feed(tone))
                XCTAssertEqual(e.composed, twin.composed)
                XCTAssertEqual(e.commitText(autoRestore: true), twin.commitText(autoRestore: true))
            }
        }
    }
}
