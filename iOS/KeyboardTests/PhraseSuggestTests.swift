// PhraseSuggestTests.swift — "Gợi ý cả cụm từ" (#191, PhraseSuggest). Song sinh android
// PhraseSuggestTests.kt: cùng ca kiểm; fixture phrase-parity.txt + next-phrase-parity.txt do Kotlin sinh,
// ở đây khớp từng dòng.
import XCTest

final class PhraseSuggestTests: XCTestCase {

    override func tearDown() { SeedPairs.setForTest(nil); super.tearDown() }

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

    private func fill(_ typed: String, _ limit: Int = 6, prev: String? = nil,
                      allowed: ((String, String?, String?) -> Bool)? = nil) -> [String] {
        let pool = VNSuggest.matches(typed, poolLimit: 24, excluding: typed.lowercased())
        return PhraseSuggest.fill(typed, pool: pool, prev: prev, limit: limit, allowed: allowed ?? sensitive).map(\.text)
    }

    /// Ô LẤP (#191 tiếp): cụm bắt đầu bằng CHÍNH chữ gõ, ngưỡng nới (PMI ≥ 3,5, s ≥ 10, 12 âm tiết kế đầu).
    /// = Android fillTypedHead (cùng số liệu vnlm.bin).
    func testFillTypedHead() {
        XCTAssertEqual(fill("ảnh"), ["ảnh hưởng", "ảnh chụp"])                    // "ảnh và" (PMI 2,9) không
        XCTAssertEqual(fill("vài", 4), ["vài phút", "vài tuần", "vài câu", "vài giây"])
        // thứ tự cụm mạnh giữ nguyên: hôm nay, hôm qua trước; "hôm trước" (PMI 2,9) không
        XCTAssertEqual(fill("hôm"), ["hôm nay", "hôm qua", "hôm nọ"])
        XCTAssertEqual(fill("quan"), ["quan trọng", "quan tâm", "quan hệ", "quan sát"])   // không "quan đến"
        // nhiễu: mảnh từ ghép rẽ hai nhánh ("người đàn" → ông / bà) bị loại
        XCTAssertTrue(fill("người").isEmpty, "\(fill("người"))")
        XCTAssertFalse(fill("máy", 12).contains { $0 == "máy khử" || $0 == "máy rửa" }, "\(fill("máy", 12))")
        for head in ["tôi", "là", "của", "được"] { XCTAssertTrue(fill(head).isEmpty, head) }
        // gõ tiền tố / thiếu dấu ("cong" kém "công"), một chữ, tắt ⇒ không lấp
        XCTAssertTrue(fill("cong").isEmpty)
        XCTAssertTrue(fill("c").isEmpty)
        XCTAssertTrue(fill("ảnh", 0).isEmpty)
        // lọc nhạy cảm áp cho cụm lấp
        XCTAssertEqual(fill("ảnh", allowed: { w, _, _ in w != "chụp" }), ["ảnh hưởng"])
    }

    /// Ô lấp chỉ vào ô còn trống, trước từ đệm (KeyboardViewController: appendFill rồi mới padWords).
    /// = Android appendFillOnlyTakesEmptySlots.
    func testAppendFillOnlyTakesEmptySlots() {
        // "Vài" (#191): [Vài triệu][Vài phút] + ô trống ⇒ "Vài tuần" trước từ đệm; trùng (hoa/thường) bỏ
        XCTAssertEqual(PhraseSuggest.appendFill(["Vài triệu", "Vài phút"], fill: ["Vài phút", "Vài tuần", "Vài câu"], need: 3),
                       ["Vài triệu", "Vài phút", "Vài tuần"])
        XCTAssertEqual(PhraseSuggest.appendFill(["a", "b"], fill: ["a c"], need: 2), ["a", "b"])   // đủ ô
        XCTAssertEqual(PhraseSuggest.appendFill(["a"], fill: [], need: 3), ["a"])
        XCTAssertEqual(PhraseSuggest.appendFill(["x"], fill: ["A B", "a b"], need: 3).map { $0.lowercased() }, ["x", "a b"])
        // "ảnh", 3 ô, không ứng viên đơn: [ảnh hưởng] (cụm mạnh) + lấp ⇒ ảnh chụp trước, từ đệm chỉ còn ô cuối
        let strong = phrases("ảnh", 1, wide: 2)
        XCTAssertEqual(strong, ["ảnh hưởng"])
        XCTAssertEqual(PhraseSuggest.appendFill(strong, fill: fill("ảnh", 3), need: 3), ["ảnh hưởng", "ảnh chụp"])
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

    // MARK: Ô TỪ KẾ TIẾP thành cả cụm (#191 tiếp) — cùng ca với Android PhraseSuggestTests

    private func nextParts(_ head: String, _ prev: String,
                           allowed: ((String, String?, String?) -> Bool)? = nil) -> String? {
        PhraseSuggest.nextParts(head, prev: prev, allowed: allowed ?? sensitive)?.joined(separator: " ")
    }

    /// Số liệu thật của vnlm.bin: dòng trigram (từ trước, ô) có một âm tiết kế vượt hẳn ⇒ cụm; không ⇒ nil.
    /// = Android nextPhraseExamples.
    func testNextPhraseExamples() {
        // "năng lượng" → ô tái / của / mặt: (lượng, tái) → tạo (dòng 1 mục, γ3 −3,8); (lượng, mặt) → trời 14,3
        // vs đất 11,0, γ3 −4,25; (lượng, của) 23 mục ngang nhau, γ3 −1,7 ⇒ giữ một từ
        XCTAssertEqual(nextParts("mặt", "lượng"), "mặt trời")
        XCTAssertEqual(nextParts("tái", "lượng"), "tái tạo")
        XCTAssertNil(nextParts("của", "lượng"))
        // chữ đang hiện ở ô (hoa) giữ làm đầu cụm, dạng thường
        XCTAssertEqual(nextParts("Mặt", "Lượng"), "mặt trời")
        // nối thêm một âm tiết theo cùng luật: "thành phố" → hồ chí minh, "trên" → mực nước biển
        XCTAssertEqual(nextParts("hồ", "phố"), "hồ chí minh")
        XCTAssertEqual(nextParts("mực", "trên"), "mực nước biển")
        // sau ba âm tiết vẫn nối chắc chắn (đại sứ "đặc mệnh toàn" quyền) ⇒ mảnh của cụm dài hơn: giữ một từ
        XCTAssertNil(nextParts("đặc", "sứ"))
        var two = PhraseSuggest.NextRule()
        two.maxParts = 2
        XCTAssertEqual(PhraseSuggest.nextParts("đặc", prev: "sứ", rule: two), ["đặc", "mệnh"])
        // hai nhánh ngang nhau ("bảo vệ an" → ninh 13,5 / toàn 13,2) ⇒ không
        XCTAssertNil(nextParts("an", "vệ"))
        // dòng một mục nhưng phần lùi lớn ("chúc mừng bạn" → đến, γ3 −0,8; "xin chào bác" → sĩ, γ3 −1,7) ⇒ không
        XCTAssertNil(nextParts("bạn", "mừng"))
        XCTAssertNil(nextParts("bác", "chào"))
        // từ trước / ô không phải âm tiết lexicon, hoặc không có dòng trigram
        XCTAssertNil(nextParts("the", "of"))
        XCTAssertNil(nextParts("mặt", "hello"))
        XCTAssertNil(nextParts("nhé", "mừng"))
    }

    /// Âm tiết nối bị lọc nhạy cảm ⇒ bỏ cả cụm (ô giữ một từ), kể cả âm tiết thứ ba. = Android nextPhraseFiltered.
    func testNextPhraseFiltered() {
        XCTAssertNil(nextParts("mặt", "lượng", allowed: { w, _, _ in w != "trời" }))
        XCTAssertNil(nextParts("hồ", "phố", allowed: { w, _, _ in w != "minh" }))
        // bộ lọc nhận đúng ngữ cảnh: (âm tiết nối, đầu cụm, từ trước)
        var seen: [String] = []
        _ = nextParts("Mặt", "Lượng", allowed: { w, a, p2 in seen.append("\(w)|\(a ?? "-")|\(p2 ?? "-")"); return true })
        XCTAssertEqual(seen, ["trời|mặt|lượng"])
    }

    private func source(_ pairs: [String: [(String, Int)]], _ triples: [String: [(String, Int)]] = [:]) -> LearnedPhrases.Source {
        LearnedPhrases.Source(after: { h in (pairs[h] ?? []).map { (word: $0.0, count: $0.1) } },
                              after2: { a, b in (triples[a + " " + b] ?? []).map { (word: $0.0, count: $0.1) } })
    }

    /// Thói quen người dùng khác cụm tĩnh ⇒ không đè: bộ ba đúng ngữ cảnh quyết trước, chưa có thì cặp từ.
    /// = Android nextPersonalPrecedence.
    func testNextPersonalPrecedence() {
        let parts = ["mặt", "trời"]
        XCTAssertTrue(PhraseSuggest.nextPersonalOK(parts, prev: "lượng", src: source([:])))
        // người dùng hay gõ "mặt đất" hơn "mặt trời" ⇒ giữ ô đơn; ngang nhau / trời nhiều hơn ⇒ cụm
        XCTAssertFalse(PhraseSuggest.nextPersonalOK(parts, prev: "lượng", src: source(["mặt": [("đất", 1)]])))
        XCTAssertFalse(PhraseSuggest.nextPersonalOK(parts, prev: "lượng", src: source(["mặt": [("đất", 3), ("trời", 2)]])))
        XCTAssertTrue(PhraseSuggest.nextPersonalOK(parts, prev: "lượng", src: source(["mặt": [("đất", 2), ("trời", 2)]])))
        XCTAssertTrue(PhraseSuggest.nextPersonalOK(parts, prev: "lượng", src: source(["mặt": [("trời", 5), ("đất", 2)]])))
        // bộ ba (lượng, mặt) đã có ⇒ nó quyết, cặp từ ở ngữ cảnh khác không tính
        XCTAssertTrue(PhraseSuggest.nextPersonalOK(parts, prev: "Lượng",
                                                   src: source(["mặt": [("đất", 9)]], ["lượng mặt": [("trời", 1)]])))
        XCTAssertFalse(PhraseSuggest.nextPersonalOK(parts, prev: "lượng",
                                                    src: source(["mặt": [("trời", 9)]], ["lượng mặt": [("đất", 1)]])))
        // cụm ba âm tiết: mắt xích thứ hai cũng phải không trái thói quen
        let three = ["hồ", "chí", "minh"]
        XCTAssertTrue(PhraseSuggest.nextPersonalOK(three, prev: "phố", src: source([:])))
        XCTAssertFalse(PhraseSuggest.nextPersonalOK(three, prev: "phố", src: source([:], ["hồ chí": [("thanh", 2)]])))
    }

    /// Fixture do Kotlin sinh: nextParts(ô, từ trước) trên các cặp liền nhau của heldout — hai nền tảng y hệt.
    func testNextParityFixture() throws {
        let url = try XCTUnwrap(Bundle(for: PhraseSuggestTests.self).url(forResource: "next-phrase-parity", withExtension: "txt"))
        let lines = try String(contentsOf: url, encoding: .utf8).split(separator: "\n").map(String.init)
        var n = 0, phrases = 0
        for line in lines where !line.hasPrefix("#") && !line.isEmpty {
            let cols = line.split(separator: "\t", omittingEmptySubsequences: false).map(String.init)
            let got = nextParts(cols[1], cols[0])
            XCTAssertEqual(got ?? "-", cols[2], "\(cols[0]) \(cols[1])")
            n += 1
            if got != nil { phrases += 1 }
        }
        XCTAssertGreaterThan(n, 1000)
        XCTAssertGreaterThan(phrases, 150)
    }

    // MARK: luồng thật (controller + proxy giả)

    @MainActor private func type(_ vc: KeyboardViewController, _ keys: String) {
        for c in keys { vc.debugHandle(c == " " ? .space : .letter(c)) }
    }

    /// Chạy `steps` trên bàn phím thật (model cá nhân in-memory, bảng seed đã nạp); trả chữ các ô + văn bản.
    @MainActor private func bar(_ on: Bool, count: Int = 3,
                                _ steps: (KeyboardViewController) -> Void) -> (titles: [String], text: String) {
        let saved = UserDefaultsProvider.shared
        let d = KeyboardBenchTests.makeDefaults("nextphrase")
        d.set(on, forKey: "phraseSuggestions")
        d.set(count, forKey: SuggestionCount.key)
        UserDefaultsProvider.shared = d
        KeyboardViewController.debugHermetic = true
        defer { UserDefaultsProvider.shared = saved; KeyboardViewController.debugHermetic = false }
        SeedPairs.warm()
        let rig = KeyboardBenchTests.Rig()
        defer { rig.close() }
        steps(rig.vc)
        KeyboardBenchTests.spin(0.15)
        return (rig.vc.debugKeyboard.debugSlotTitles().compactMap { $0 }, rig.proxy.text)
    }

    /// Sau "năng lượng ␣": tắt ⇒ y như cũ (ô một từ); bật ⇒ CÙNG các ô, cùng thứ tự, riêng ô có âm tiết kế
    /// gần như chắc chắn hiện cả cụm (tái → tái tạo, mặt → mặt trời), "của" giữ nguyên. = Android sessionNextPhrases.
    @MainActor func testControllerNextPhrases() {
        let off = bar(false) { self.type($0, "nawng luowjng ") }.titles
        XCTAssertEqual(Set(off), ["tái", "của", "mặt"], "\(off)")
        let on = bar(true) { self.type($0, "nawng luowjng ") }.titles
        XCTAssertEqual(on, off.map { $0 == "tái" ? "tái tạo" : $0 == "mặt" ? "mặt trời" : $0 })
        // không ô nào trùng: không có cả "mặt trời" lẫn "mặt"
        let heads = on.map { String($0.split(separator: " ")[0]).lowercased() }
        XCTAssertEqual(heads.count, Set(heads).count, "\(on)")
        // tên riêng: hoa đầu mọi âm tiết như cụm lúc đang gõ
        let city = bar(true) { self.type($0, "thanhf phoos ") }.titles
        XCTAssertTrue(city.contains("Hồ Chí Minh"), "\(city)")
        let cityOff = bar(false) { self.type($0, "thanhf phoos ") }.titles
        XCTAssertFalse(cityOff.contains { $0.contains(" ") }, "\(cityOff)")
    }

    /// Người dùng quen gõ "năng lượng mặt đất" ⇒ ô "mặt" không bị đổi thành "mặt trời"; "tái tạo" vẫn là cụm.
    /// = Android sessionNextPhrasePersonalPrecedence.
    @MainActor func testControllerNextPhrasePersonalPrecedence() {
        let next = bar(true) { vc in
            for _ in 0..<2 { self.type(vc, "nawng luowjng mawjt ddaats ") }
            self.type(vc, "nawng luowjng ")
        }.titles
        XCTAssertTrue(next.contains("mặt") && !next.contains("mặt trời"), "\(next)")
        XCTAssertTrue(next.contains("tái tạo"), "\(next)")
    }

    /// Chạm ô cụm: chèn cả cụm + dấu cách; từ kế tiếp tính sau âm tiết CUỐI của cụm (= gõ tay cả cụm).
    /// = Android acceptNextPhrase.
    @MainActor func testControllerAcceptNextPhrase() {
        var shown: [String?] = []
        let got = bar(true) { vc in
            self.type(vc, "nawng luowjng ")
            KeyboardBenchTests.spin(0.15)
            shown = vc.debugKeyboard.debugSlotTitles()
            vc.debugAcceptSuggestion("mặt trời")
        }
        XCTAssertTrue(shown.contains("mặt trời"), "\(shown)")
        XCTAssertEqual(got.text, "năng lượng mặt trời ")
        let ref = bar(true) { self.type($0, "nawng luowjng mawjt trowif ") }
        XCTAssertEqual(ref.text, got.text)
        XCTAssertEqual(got.titles, ref.titles)
        XCTAssertEqual(got.titles.first.map { String($0.split(separator: " ")[0]).lowercased() },
                       SuggestRank.contextNext("trời", prev2: "mặt", limit: 1).first)
    }
}
