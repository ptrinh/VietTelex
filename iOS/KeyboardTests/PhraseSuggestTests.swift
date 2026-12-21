// PhraseSuggestTests.swift — "Gợi ý cả cụm từ" (#191, PhraseSuggest). Song sinh android
// PhraseSuggestTests.kt: cùng ca kiểm; fixture phrase-parity.txt do Kotlin sinh, ở đây khớp từng dòng.
import XCTest

final class PhraseSuggestTests: XCTestCase {

    private let sensitive: (String, String?, String?) -> Bool = { w, a, p2 in
        !SensitiveWords.filter([w], after: a, prev2: p2, enabled: true).isEmpty
    }

    private func phrases(_ typed: String, _ limit: Int = 3, prev: String? = nil,
                         allowed: ((String, String?, String?) -> Bool)? = nil, wide: Int? = nil) -> [String] {
        let pool = VNSuggest.matches(typed, poolLimit: 24, excluding: typed.lowercased())
        return PhraseSuggest.build(typed, pool: pool, prev: prev, limit: limit, wide: wide,
                                   allowed: allowed ?? sensitive).map(\.text)
    }

    func testExamples() {
        XCTAssertEqual(phrases("cong").first, "công ty")
        XCTAssertTrue(phrases("cong").contains("công nghệ"))
        // "ho": hồ chí minh trong danh sách (hạng 4), gõ "hồ" thì đứng đầu
        XCTAssertTrue(phrases("ho", 5).contains("hồ chí minh"), "\(phrases("ho", 5))")
        XCTAssertEqual(phrases("hồ").first, "hồ chí minh")
        XCTAssertEqual(phrases("vie").first, "việt nam")
        XCTAssertEqual(phrases("việt").first, "việt nam")
        XCTAssertEqual(phrases("xin", 2), ["xin lỗi", "xin chào"])
        XCTAssertEqual(phrases("cam").first, "cảm ơn")
    }

    /// Liên kết yếu (ghép tự do, không phải cụm cố định) ⇒ không có cụm bắt đầu bằng từ đó.
    func testWeakAssociationGivesNoPhrase() {
        for head in ["tôi", "là", "không", "có", "của", "và", "được", "họ"] {
            XCTAssertTrue(PhraseSuggest.build(head, pool: [], prev: nil, limit: 5).isEmpty, head)
            // gõ trọn âm tiết nhưng không có cụm mạnh ⇒ ô nới rộng không mở
            XCTAssertTrue(PhraseSuggest.build(head, pool: [], prev: nil, limit: 1, wide: 4).isEmpty, head)
        }
        XCTAssertFalse(phrases("cong", 10).contains("công việc"))
        XCTAssertTrue(phrases("c").isEmpty)
    }

    func testSwitchOffOrNoRoomDoesNothing() {
        XCTAssertTrue(phrases("cong", 0).isEmpty)
        XCTAssertEqual(PhraseSuggest.limit(forSlots: 1), 0)
        XCTAssertEqual(PhraseSuggest.limit(forSlots: 3), 1)
        XCTAssertEqual(PhraseSuggest.limit(forSlots: 4), 1)
        XCTAssertEqual(PhraseSuggest.limit(forSlots: 5), 2)
        XCTAssertEqual(PhraseSuggest.wideLimit(forSlots: 1), 0)
        XCTAssertEqual(PhraseSuggest.wideLimit(forSlots: 2), 1)
        XCTAssertEqual(PhraseSuggest.wideLimit(forSlots: 3), 2)
        XCTAssertEqual(PhraseSuggest.wideLimit(forSlots: 5), 4)
    }

    /// Gõ TRỌN âm tiết có nhiều cụm mạnh (#191 tiếp): "hôm" → hôm nay / hôm qua lấy mọi ô sau ứng viên
    /// chính. "hôm trước" KHÔNG lên (PMI 2,9 < widePmi, hạng 6 theo P(kế | hôm)); "hổm nay" (đầu cụm khác
    /// chữ gõ) vẫn theo trần thường. = Android exactSyllableTakesWideSlots.
    func testExactSyllableTakesWideSlots() {
        XCTAssertEqual(phrases("hôm", 1), ["hôm nay"])
        XCTAssertEqual(phrases("hôm", 1, wide: 2), ["hôm nay", "hôm qua"])
        XCTAssertEqual(phrases("hôm", 1, wide: 4), ["hôm nay", "hôm qua"])
        let cam = phrases("cảm", 1, wide: 4)
        XCTAssertEqual(cam.count, 4, "\(cam)")
        XCTAssertTrue(cam.allSatisfy { $0.hasPrefix("cảm ") }, "\(cam)")
        // mắt xích rộng (hạng 4–6, PMI ≥ 3,5): cảm xúc / hứng / nhận — top-3 thường là ơn, thấy, giác
        XCTAssertTrue(cam.contains { ["xúc", "hứng", "nhận"].contains(String($0.split(separator: " ")[1])) }, "\(cam)")
        XCTAssertFalse(phrases("cảm", 3).contains { $0.hasPrefix("cảm xúc") })
        XCTAssertFalse(phrases("cảm", 1, allowed: { w, _, _ in w != "xúc" }, wide: 4)
            .contains { $0.split(separator: " ").contains("xúc") })
    }

    /// Gõ TIỀN TỐ / thiếu dấu ⇒ không nới, như cũ. = Android prefixKeepsNormalLimit.
    func testPrefixKeepsNormalLimit() {
        for t in ["ho", "hô", "vie", "ng", "cam"] { XCTAssertEqual(phrases(t, 1), phrases(t, 1, wide: 4), t) }
        XCTAssertEqual(phrases("cong", 1), phrases("cong", 1, wide: 4))
        XCTAssertEqual(phrases("việt", 1, wide: 4), ["việt nam"])
    }

    func testSensitiveFiltered() {
        let noTy = phrases("cong", 5, allowed: { w, _, _ in w != "ty" })
        XCTAssertFalse(noTy.contains { $0.split(separator: " ").contains("ty") }, "\(noTy)")
        let noMinh = phrases("hồ", 5, allowed: { w, _, _ in w != "minh" })
        XCTAssertFalse(noMinh.contains { $0.hasPrefix("hồ chí") }, "\(noMinh)")
        for t in ["bu", "dit", "dj", "lo", "ch", "ki", "di", "cu", "ca", "th", "da"] {
            for p in phrases(t, 10) {
                let w = p.split(separator: " ").map(String.init)
                for i in w.indices {
                    XCTAssertFalse(SensitiveWords.set.contains(w[i]), p)
                    if i > 0 { XCTAssertFalse(SensitiveWords.isPair(w[i - 1], w[i]), p) }
                }
            }
        }
        XCTAssertTrue(phrases("gai", 10, prev: "chơi").allSatisfy { !$0.hasPrefix("gái") })
    }

    func testDisplayCase() {
        XCTAssertEqual(PhraseSuggest.properCase(["hồ", "chí", "minh"], after: nil), "Hồ Chí Minh")
        XCTAssertEqual(PhraseSuggest.properCase(["việt", "nam"], after: nil), "Việt Nam")
        XCTAssertEqual(PhraseSuggest.properCase(["công", "ty"], after: nil), "công ty")
        XCTAssertEqual(SuggestionCase.display("công ty", shift: .off, typed: "Cong"), "Công ty")
        XCTAssertEqual(SuggestionCase.display("công ty", shift: .off, typed: "CONG"), "CÔNG TY")
    }

    func testMergeNeverDuplicates() {
        XCTAssertEqual(PhraseSuggest.merge(["công", "cộng"], phrases: ["công ty"]), ["công", "công ty", "cộng"])
        XCTAssertEqual(PhraseSuggest.merge(["công", "Công ty"], phrases: ["công ty"]), ["công", "Công ty"])
        XCTAssertEqual(PhraseSuggest.merge(["a", "c"], phrases: ["a b", "A B"]), ["a", "a b", "c"])
        XCTAssertEqual(PhraseSuggest.merge([], phrases: ["việt nam"]), ["việt nam"])
        XCTAssertEqual(PhraseSuggest.merge(["x", "y"], phrases: []), ["x", "y"])
    }

    /// Fixture do Kotlin sinh: top-3 cụm (lọc bật) cho từng tiền tố — hai nền tảng ra y hệt.
    func testParityFixture() throws {
        let url = try XCTUnwrap(Bundle(for: PhraseSuggestTests.self).url(forResource: "phrase-parity", withExtension: "txt"))
        let lines = try String(contentsOf: url, encoding: .utf8).split(separator: "\n").map(String.init)
        var n = 0
        for line in lines where !line.hasPrefix("#") && !line.isEmpty {
            let cols = line.split(separator: "\t", omittingEmptySubsequences: false).map(String.init)
            let want = cols[1].isEmpty ? [] : cols[1].split(separator: "|").map(String.init)
            XCTAssertEqual(phrases(cols[0]), want, cols[0])
            n += 1
        }
        XCTAssertGreaterThan(n, 30)
    }
}
