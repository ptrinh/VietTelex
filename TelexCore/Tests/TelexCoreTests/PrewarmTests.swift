import XCTest
@testable import TelexCore

// `TelexEngine.prewarm()` chỉ được phép dựng sẵn bảng tra; nó không được đụng tới trạng thái
// engine hay kết quả gõ. Các test dưới chạy mọi cấu hình cờ: engine có gọi prewarm (trước khi
// gõ, GIỮA từ, giữa các từ) phải cho đúng chuỗi hành động của engine không gọi.
final class PrewarmTests: XCTestCase {

    private static let words = [
        "tieengs", "vieejt", "dduowcj", "nguwowif", "his", "the", "google", "pass", "office",
        "hoongggg", "PhuwowngTH", "NAS", "was", "been", "wow", "toans", "quaan", "aaa", "w",
    ]

    private func configurations() -> [TelexEngine] {
        var list: [TelexEngine] = []
        for bits in 0..<64 {
            var e = TelexEngine()
            e.teencode = bits & 1 != 0
            e.contextualEnglish = bits & 2 != 0
            e.retroactiveEnglish = bits & 4 != 0
            e.englishWordRestore = bits & 8 != 0
            e.liveSpellCheck = bits & 16 != 0
            e.freeMarking = bits & 32 != 0
            list.append(e)
        }
        return list
    }

    func testPrewarmNeverChangesTypingOutput() {
        for cfg in configurations() {
            var plain = cfg
            var warmed = cfg
            warmed.prewarm()                                   // trước phím đầu
            for w in Self.words {
                for (i, ch) in w.enumerated() {
                    XCTAssertEqual(warmed.feed(ch), plain.feed(ch), "\(w) phím \(i)")
                    if i == w.count / 2 { warmed.prewarm() }   // giữa từ
                    XCTAssertEqual(warmed.composed, plain.composed, w)
                    XCTAssertEqual(warmed.rawKeystrokes, plain.rawKeystrokes, w)
                }
                XCTAssertEqual(warmed.peekCommitText(autoRestore: true),
                               plain.peekCommitText(autoRestore: true), w)
                XCTAssertEqual(warmed.commitBoundary(autoRestore: true, boundary: " "),
                               plain.commitBoundary(autoRestore: true, boundary: " "), w)
                warmed.noteBoundaryCharacter(" "); plain.noteBoundaryCharacter(" ")
                warmed.prewarm()                               // giữa hai từ
                XCTAssertEqual(warmed.takeRetroCorrection(), plain.takeRetroCorrection(), w)
                XCTAssertEqual(warmed.previousWordEnglish, plain.previousWordEnglish, w)
            }
        }
    }

    func testPrewarmLeavesWordInProgressUntouched() {
        var e = TelexEngine()
        e.contextualEnglish = true
        for ch in "nguwow" { _ = e.feed(ch) }
        let composed = e.composed, raw = e.rawKeystrokes
        e.prewarm(); e.prewarm()
        XCTAssertEqual(e.composed, composed)
        XCTAssertEqual(e.rawKeystrokes, raw)
        for ch in "if" { _ = e.feed(ch) }
        XCTAssertEqual(e.commitText(autoRestore: true), "người")
    }
}
