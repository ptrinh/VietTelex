// LearnedPhrasesTests.swift — cụm tự học theo thói quen gõ (#191, LearnedPhrases). Song sinh android
// LearnedPhrasesTests.kt: cùng ca kiểm.
import XCTest

final class LearnedPhrasesTests: XCTestCase {
    override func tearDown() { SeedPairs.setForTest(nil); super.tearDown() }

    /// Mô hình trong bộ nhớ, mọi từ coi như có trong từ điển.
    private func model(known: @escaping (String) -> Bool = { _ in true }) -> UserLangModel {
        let m = UserLangModel(appGroup: nil)
        m.isKnownWord = known
        return m
    }
    /// Gõ một câu `times` lần.
    private func say(_ m: UserLangModel, _ sentence: String, _ times: Int = 1) {
        for _ in 0..<times {
            var p1: String?, p2: String?
            for w in sentence.split(separator: " ").map(String.init) {
                _ = m.record(word: w, after: p1, prev2: p2)
                p2 = p1; p1 = w
            }
        }
    }
    private func phrases(_ m: UserLangModel, _ heads: String..., limit: Int = 3, seed: [String: Int] = [:],
                         allowed: (String, String?, String?) -> Bool = { _, _, _ in true }) -> [String] {
        LearnedPhrases.build(heads, src: m.learnedSource(seed: seed), limit: limit, allowed: allowed).map(\.text)
    }

    func testPairTypedOftenBecomesPhrase() {
        let m = model()
        say(m, "học sinh", 2)
        XCTAssertEqual(phrases(m, "học"), [])                          // 2 lần: chưa đủ minPair
        say(m, "học sinh")
        XCTAssertEqual(phrases(m, "học"), ["học sinh"])
        XCTAssertEqual(phrases(m, "sinh"), [])                         // không có gì sau "sinh"
        XCTAssertEqual(phrases(m, "học", limit: 0), [])
    }

    /// Đầu cụm đi với đủ thứ ⇒ không cặp nào đủ phần (minShare); cặp trội thì có.
    func testShareFiltersFreeCombinations() {
        let m = model()
        for w in ["một", "hai", "ba", "bốn", "năm", "sáu"] { say(m, "có \(w)", 3) }
        XCTAssertEqual(phrases(m, "có"), [])                           // mỗi cặp 3/18 < 20%
        say(m, "có thể", 9)
        XCTAssertEqual(phrases(m, "có"), ["có thể"])                   // 9/27
    }

    /// Nối dài theo bộ ba tới maxParts; nhánh ít gặp so với mắt xích trước thì dừng.
    func testExtendsAlongTrigrams() {
        let m = model()
        say(m, "cảm ơn bạn nhiều lắm nhé", 4)
        XCTAssertEqual(phrases(m, "cảm"), ["cảm ơn bạn nhiều"])        // 4 âm tiết là trần
        let k = model()
        say(k, "cảm ơn", 20); say(k, "cảm ơn bạn", 3)
        XCTAssertEqual(phrases(k, "cảm"), ["cảm ơn"])                  // 3 < 50% của 23
        let r = model()
        say(r, "ha ha ha ha", 5)
        XCTAssertEqual(phrases(r, "ha"), [])                           // từ lặp không thành cụm
    }

    /// Hai nhánh sau cùng một đầu: nhiều lần hơn đứng trước; tối đa nextPerHead mỗi đầu.
    func testRanksByCountAcrossHeads() {
        let m = model()
        say(m, "công ty", 6); say(m, "công việc", 4); say(m, "công nghệ", 3); say(m, "cộng đồng", 5)
        XCTAssertEqual(phrases(m, "công", "cộng"), ["công ty", "cộng đồng", "công việc"])
        XCTAssertEqual(phrases(m, "công", "cộng", limit: 1), ["công ty"])
    }

    /// Phần seed của cặp từ không tính là thói quen của người dùng.
    func testSeedCountsAreNotHabits() {
        let m = model()
        m.seedIfEmpty(unigrams: ["có": 40, "thể": 30], bigrams: [("có", "thể", 50)])
        let seed = [SeedPairs.key("có", "thể"): 50]
        XCTAssertEqual(phrases(m, "có", seed: seed), [])
        say(m, "có thể", 3)
        XCTAssertEqual(phrases(m, "có", seed: seed), ["có thể"])
    }

    /// Từ ngoài từ điển phải đủ ngưỡng gợi ý; lọc nhạy cảm áp cho từng âm tiết.
    func testUnknownAndFilteredWords() {
        let m = model { $0 != "zyx" }
        say(m, "anh zyx", 2); say(m, "anh zyx")                        // "zyx" đủ 3 lần ⇒ gợi ý được
        XCTAssertEqual(phrases(m, "anh"), ["anh zyx"])
        XCTAssertEqual(phrases(m, "anh") { w, _, _ in w != "zyx" }, [])
        let k = model(); say(k, "cảm ơn bạn", 4)
        XCTAssertEqual(phrases(k, "cảm") { w, _, _ in w != "bạn" }, ["cảm ơn"])   // âm tiết nối bị lọc ⇒ dừng
    }

    func testHeadsAndCombine() {
        XCTAssertEqual(LearnedPhrases.heads("Cong", pool: ["công", "cộng", "Công", "cống", "cồng"]),
                       ["cong", "công", "cộng", "cống"])
        func p(_ t: String, _ s: Double) -> PhraseSuggest.Phrase {
            PhraseSuggest.Phrase(parts: t.split(separator: " ").map(String.init), score: s)
        }
        let fixed = [p("công ty", 20), p("công nghệ", 18)]
        XCTAssertEqual(LearnedPhrases.combine([], fixed: fixed, limit: 1), fixed)
        XCTAssertEqual(LearnedPhrases.combine([p("công việc", 4), p("công ty", 3)], fixed: fixed, limit: 2).map(\.text),
                       ["công việc", "công ty"])
        XCTAssertEqual(LearnedPhrases.combine([p("công việc", 4)], fixed: fixed, limit: 3).map(\.text),
                       ["công việc", "công ty", "công nghệ"])
    }

    func testSeedPairsLoadOnce() {
        var loads = 0
        SeedPairs.setForTest(nil)
        XCTAssertNil(SeedPairs.ifLoaded)
        for _ in 0..<2 { SeedPairs.warm { loads += 1; return [("có", "thể", 50)] } }
        XCTAssertEqual(loads, 1)
        XCTAssertEqual(SeedPairs.ifLoaded?[SeedPairs.key("có", "thể")], 50)
    }
}
