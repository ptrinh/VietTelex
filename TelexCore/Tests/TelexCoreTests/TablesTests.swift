import XCTest
@testable import TelexCore

// White-box coverage for Tables' scalar fallback: the default branch handles a
// plain (unmarked) letter and any (base, mark) combo without a precomposed form —
// engine paths route plain letters elsewhere, so only a direct call exercises it.
final class TablesTests: XCTestCase {

    func testScalarFallbackForPlainAndUnknownCombos() {
        // Plain letters: lowercase passes through, uppercase folds via ASCII math.
        XCTAssertEqual(Tables.markedScalar(base: UInt8(ascii: "a"), mark: .none, upper: false),
                       UInt32(UInt8(ascii: "a")))
        XCTAssertEqual(Tables.markedScalar(base: UInt8(ascii: "a"), mark: .none, upper: true),
                       UInt32(UInt8(ascii: "A")))
        // A combo with no precomposed form (e + horn does not exist in Vietnamese)
        // falls back to the bare letter rather than crashing.
        XCTAssertEqual(Tables.markedScalar(base: UInt8(ascii: "e"), mark: .horn, upper: false),
                       UInt32(UInt8(ascii: "e")))
        // Sanity: a real precomposed pair still resolves.
        XCTAssertEqual(Tables.markedScalar(base: UInt8(ascii: "d"), mark: .bar, upper: true),
                       "Đ".unicodeScalars.first!.value)
    }

    func testApplyToneGuards() {
        // tone == .none and unknown scalars return the input unchanged.
        XCTAssertEqual(Tables.applyTone(UInt32(UInt8(ascii: "x")), .none),
                       UInt32(UInt8(ascii: "x")))
        XCTAssertEqual(Tables.applyTone(UInt32(UInt8(ascii: "x")), .acute),
                       UInt32(UInt8(ascii: "x")))
    }

    // applyTone / markedScalar chạy bằng hằng số phẳng (không tra Dictionary, không giải mã
    // Character). Hai test dưới đối chiếu TỪNG ô với nguồn dễ đọc: `tonedTable` (dựng từ
    // chuỗi "aáàảãạ"…) và chữ viết thẳng trong mã — lệch một ô là gõ ra sai chữ.
    func testApplyToneMatchesReadableTableForEveryVowelAndTone() {
        XCTAssertEqual(Tables.tonedTable.count, 24)
        for (base, forms) in Tables.tonedTable {
            XCTAssertEqual(forms.count, 6)
            for raw in UInt8(0)...5 {
                let tone = Tone(rawValue: raw)!
                XCTAssertEqual(Tables.applyTone(base, tone), forms[Int(raw)],
                               "U+\(String(base, radix: 16)) tone \(raw)")
            }
        }
        // Mọi scalar KHÔNG phải nguyên âm không thanh (kể cả nguyên âm đã mang thanh) giữ nguyên.
        for scalar in UInt32(0)...0x2000 where Tables.tonedTable[scalar] == nil {
            for raw in UInt8(1)...5 {
                XCTAssertEqual(Tables.applyTone(scalar, Tone(rawValue: raw)!), scalar)
            }
        }
    }

    func testMarkedScalarMatchesLiteralLetters() {
        let cases: [(Character, Mark, String, String)] = [
            ("a", .circumflex, "â", "Â"), ("a", .breve, "ă", "Ă"), ("e", .circumflex, "ê", "Ê"),
            ("o", .circumflex, "ô", "Ô"), ("o", .horn, "ơ", "Ơ"), ("u", .horn, "ư", "Ư"),
            ("d", .bar, "đ", "Đ"),
        ]
        for (base, mark, lower, upper) in cases {
            XCTAssertEqual(Tables.markedScalar(base: base.asciiValue!, mark: mark, upper: false),
                           lower.unicodeScalars.first!.value, lower)
            XCTAssertEqual(lower.unicodeScalars.count, 1)
            XCTAssertEqual(Tables.markedScalar(base: base.asciiValue!, mark: mark, upper: true),
                           upper.unicodeScalars.first!.value, upper)
            XCTAssertEqual(upper.unicodeScalars.count, 1)
        }
        // Mọi cặp (chữ, dấu) không có dạng dựng sẵn rơi về chữ trần, như trước.
        let marks: [Mark] = [.circumflex, .breve, .horn, .bar]
        let known = Set(cases.map { "\($0.0)\($0.1.rawValue)" })
        for b in UInt8(ascii: "a")...UInt8(ascii: "z") {
            for m in marks where !known.contains("\(Character(Unicode.Scalar(b)))\(m.rawValue)") {
                XCTAssertEqual(Tables.markedScalar(base: b, mark: m, upper: false), UInt32(b))
                XCTAssertEqual(Tables.markedScalar(base: b, mark: m, upper: true), UInt32(b - 32))
            }
        }
    }
}
