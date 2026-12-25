import XCTest
import TelexCore
@testable import MixedTyping

// "Gõ như người thật" (docs/REGRESSION.md): câu thật + gõ nhầm rồi sửa, ⌫ qua dấu cách, con trỏ nhảy,
// bật/tắt giữa câu… với seed cố định. Fail khi chữ người gõ không đụng tới bị đổi, hoặc sửa sạch lỗi
// rồi mà văn bản không về như gõ sạch. Báo lỗi kèm seed + chuỗi phím ngắn nhất, chạy lại chuỗi đó:
//   PersonTypingTests.screen("tooi {bs}s ")
// Chạy dày hơn (mọi câu × N seed; nên thêm `-c release -Xswiftc -enable-testing`):
//   VTX_PERSON_SEEDS=20 swift test --filter PersonTypingTests
final class PersonTypingTests: XCTestCase {

    /// Câu có ký hiệu / số / tên biến — corpus gần như chỉ có chữ.
    private static let symbols = [
        "file my_var.py ở thư mục os/path (bản 2.0) đã sửa xong, xem lại nhé!",
        "it doesn't work, they're là \"tạm được\" thôi - để mai tính.",
        "Anh Hùng/chị Hoà gửi e-mail cho ban@example.com lúc 8h30 nhé",
        "5kg gạo, 100k/tháng; giá 4G 50%: rẻ quá!!!",
        "NAS của ORNAJOY dùng LAN, WiFi thì yếu... thôi kệ",
        "const user = new User(); if (is_ok) return early; // ghi chú tiếng Việt",
        "Đường Nguyễn Huệ, Quận 1, TP.Hồ Chí Minh -- 12/2026",
    ].map { t -> MixedSentence in
        let (w, g) = MixedCorpus.tokenize(t)
        return MixedSentence(split: "val", category: "symbol", text: t, words: w, gaps: g, english: w.map { _ in false })
    }

    /// Cấu hình của bộ mô phỏng câu + những cài đặt đổi hẳn đường ⌫ / ranh giới.
    private static let configs: [SimConfig] = {
        var off = SimConfig(name: "no-restore", summary: "tự khôi phục TẮT, bỏ dấu tự do TẮT")
        off.autoRestore = false; off.freeMarking = false
        var chat = SimConfig(name: "teen-modern", summary: "Teencode, dấu kiểu mới, tự sửa từ phía trước")
        chat.teencode = true; chat.modernTone = true; chat.retroApply = true
        return SimConfig.all + [.vni, off, chat]
    }()

    static func screen(_ keys: String, _ cfg: SimConfig = .appDefault) -> String {
        var f = TypingField(cfg)
        f.apply(TypingEvent.parse(keys)!)
        return f.violation.map { "\($0.rule.rawValue): \($0.detail)" } ?? f.string
    }

    // MARK: Cả corpus

    func testTextThePersonDidNotTouchStaysPut() throws {
        let corpus = try MixedCorpus.load()
        let extraSeeds = ProcessInfo.processInfo.environment["VTX_PERSON_SEEDS"].flatMap(UInt64.init)
        var failures: [String] = [], scripts = 0, events = 0, whats: [String: Int] = [:]
        var differences: [CleanDifference: Int] = [:], stale = 0, clean = 0
        var restores = 0, retros = 0, undos = 0, reopens = 0, reEdits = 0

        func run(_ s: MixedSentence, _ cfg: SimConfig, _ seed: UInt64) {
            let script = PersonTypist.script(s, cfg, seed: seed)
            let o = PersonCheck.run(script, cfg)
            scripts += 1
            events += script.events.count
            for step in script.steps where step.kind != .common { whats[step.what, default: 0] += 1 }
            for case .toggle in script.events { whats["bật/tắt", default: 0] += 1 }
            if !script.isWild { clean += 1 }
            restores += o.field.restores; retros += o.field.retros; undos += o.field.undos
            reopens += o.field.reopens; reEdits += o.field.reEdits
            if let d = o.difference { differences[d, default: 0] += 1 }
            if o.staleContext != nil { stale += 1 }
            // Hai lỗi đã biết (testKnownBug… bên dưới) chỉ đếm, không fail. Sửa xong thì bỏ hai ngoại lệ này.
            if let f = o.failure, o.difference != .backspaceLosesState { failures.append(f.report) }
        }

        for (n, cfg) in Self.configs.enumerated() {
            if let extraSeeds {
                for seed in 1...max(1, extraSeeds) { for s in corpus + Self.symbols { run(s, cfg, seed) } }
                continue
            }
            // Mỗi cấu hình một phần corpus khác nhau; mặc định của app được phần lớn nhất.
            let stride = n == 0 ? 3 : 7
            for (i, s) in corpus.enumerated() where i % stride == n % stride { run(s, cfg, 1) }
            for s in Self.symbols { for seed in 1...4 { run(s, cfg, UInt64(seed)) } }
        }
        print("PERSON \(scripts) kịch bản, \(events) thao tác, \(clean) so với bản gõ sạch; \(whats.sorted { $0.key < $1.key })")
        print("PERSON khôi phục \(restores) · sửa ngược \(retros) · hoàn tác \(undos) · mở lại từ \(reopens) · sửa từ đã gõ \(reEdits)")
        print("PERSON khác bản sạch có lý do: \(differences.map { "\($0.key.rawValue) \($0.value)" }.sorted()); ngữ cảnh cũ (lỗi đã biết) \(stale)")
        XCTAssertTrue(failures.isEmpty, "\(failures.count) kịch bản lỗi:\n" + failures.prefix(10).joined(separator: "\n"))

        // Bài test chỉ có nghĩa khi người gõ thật sự làm đủ chuyện.
        for what in ["gõ nhầm", "phím thừa", "⌫ qua dấu cách", "xem từ trước", "cách quá sớm",
                     "sửa từ trước", "bỏ dở từ", "bật/tắt"] {
            XCTAssertGreaterThan(whats[what, default: 0], 50, what)
        }
        for (name, n) in [("khôi phục", restores), ("sửa ngược", retros), ("hoàn tác", undos),
                          ("mở lại từ", reopens), ("sửa từ đã gõ", reEdits)] {
            XCTAssertGreaterThan(n, 0, name)
        }
    }

    // MARK: Lỗi đã biết — hết lỗi thì XCTExpectFailure tự fail: bỏ nó đi, giữ XCTAssertEqual.

    /// ⌫ qua dấu cách mở lại từ thì từ quên mình đang dính sau "_" / số ⇒ khoảng trắng kế tiếp chốt
    /// nó như từ Việt. Mọi cài đặt mặc định.
    func testKnownBugReopenedWordForgetsItIsGlued() {
        XCTAssertEqual(Self.screen("my_var "), "my_var ")
        XCTExpectFailure("captureReopen/reopenLastCommit không giữ wordGlue") {
            XCTAssertEqual(Self.screen("my_va {bs}r "), "my_var ")
        }
    }

    /// Như trên, khi ⌫ xoá hết chữ của từ (gõ nhầm ngay chữ đầu sau "_" / số).
    func testKnownBugEmptiedWordForgetsItIsGlued() {
        XCTAssertEqual(Self.screen("my_car "), "my_car ")
        XCTAssertEqual(Self.screen("100W "), "100W ")
        XCTExpectFailure("phím đầu tiêu thụ pendingGlue, ⌫ hết từ không trả lại") {
            XCTAssertEqual(Self.screen("my_v{bs}car "), "my_car ")
            XCTAssertEqual(Self.screen("100e{bs}W "), "100W ")
        }
    }

    /// "Đoán từ trùng theo tần suất" (thử nghiệm, mặc định TẮT): ⌫ mở lại từ ĐẦU cụm thì nó bị coi là
    /// đứng sau một từ Việt ⇒ luật tần suất không chạy.
    func testKnownBugReopenedWordForgetsItStartsThePhrase() {
        XCTAssertEqual(Self.screen("This ", .frequency), "This ")
        XCTExpectFailure("captureReopen/reopenLastCommit không giữ previousWordVietnamese") {
            XCTAssertEqual(Self.screen("Thi {bs}s ", .frequency), "This ")
        }
    }

    /// Con trỏ rời đi khi không có từ dở: engine.reset() giữ previousWordEnglish ⇒ từ đầu tiên ở chỗ
    /// MỚI bị quyết theo từ đứng trước chỗ CŨ.
    func testKnownBugEnglishContextFollowsTheCaretElsewhere() {
        XCTAssertEqual(Self.screen("tooi is "), "tôi í ")
        XCTExpectFailure("reset() với bộ đệm rỗng không xoá ngữ cảnh tiếng Anh") {
            XCTAssertEqual(Self.screen("tooi he {click 3}is "), "tôi í he ")
            XCTAssertEqual(Self.screen("tooi he {left 3}is "), "tôi í he ")
        }
    }

    // MARK: Chính bộ mô phỏng

    func testFieldFollowsTheCaretLikeTheApp() {
        XCTAssertEqual(Self.screen("toan {bs}s "), "toán ")               // ⌫ mở lại từ
        XCTAssertEqual(Self.screen("toan sd{bs}{bs}{bs}s "), "toán ")     // #227: phím thừa sau dấu cách
        XCTAssertEqual(Self.screen("toan ddi {click 4}s{click 0}hoc "), "toán đi hoc ")   // sửa từ đã gõ
        XCTAssertEqual(Self.screen("tooi {toggle}vieetj {toggle}vieetj "), "tôi vieetj việt ")
        XCTAssertEqual(Self.screen("vieet{click 0}j "), "việt ")
        XCTAssertEqual(Self.screen("vieetj{enter}nam "), "việt\nnam ")
        XCTAssertEqual(Self.screen("tie61ng Vie65t ", .vni), "tiếng Việt ")
    }

    func testDifferencesFromCleanTypingAreExplainedNotIgnored() {
        func run(_ steps: [(TypingStep.Kind, String)], _ cfg: SimConfig) -> PersonCheck.Outcome {
            let s = MixedSentence(split: "val", category: "", text: "", words: [], gaps: [], english: [])
            return PersonCheck.run(TypingScript(sentence: s, seed: 0, steps: steps.map {
                TypingStep($0.0, "", TypingEvent.parse($0.1)!)
            }), cfg)
        }
        // ⌫ vào từ đã khôi phục ⇒ câu trước bị quên: "the text" không còn kéo "of" về tiếng Anh.
        let forgot = run([(.common, "the text "), (.detour, "{bs}{bs}t "), (.common, "of ")], .appDefault)
        XCTAssertNil(forgot.failure)
        XCTAssertEqual(forgot.difference, .contextForgotten)
        // ⌫ mở lại "are" ⇒ "How" không còn trong cụm để sửa ngược.
        let phrase = run([(.common, "How are"), (.detour, " {bs}"), (.common, " you?")], .retro)
        XCTAssertNil(phrase.failure)
        XCTAssertEqual(phrase.difference, .phraseForgotten)
        // Lỗi thật thì được báo, kèm phím đã rút gọn.
        let bug = run([(.common, "xin chaof my_va"), (.detour, " {bs}"), (.common, "r nhes ")], .appDefault)
        XCTAssertEqual(bug.difference, .backspaceLosesState)
        XCTAssertEqual(bug.failure.map { TypingEvent.text($0.events) }, "_a {bs}r ")
    }

    func testScriptsAreDeterministicAndReadable() throws {
        for s in try MixedCorpus.load().prefix(40) + Self.symbols {
            let a = PersonTypist.script(s, .appDefault, seed: 7), b = PersonTypist.script(s, .appDefault, seed: 7)
            XCTAssertEqual(a.steps, b.steps)
            XCTAssertEqual(TypingEvent.parse(TypingEvent.text(a.events)), a.events)
        }
        XCTAssertNil(TypingEvent.parse("a{left}"))
        XCTAssertNil(TypingEvent.parse("a{oops 1}"))
    }

    func testShrinkFindsTheShortestSequence() {
        let long = Array("xin chào các bạn, mình là A và B")
        XCTAssertEqual(String(PersonCheck.shrink(long) { $0.contains("A") && $0.contains("B") }), "AB")
    }

    func testVNIKeys() {
        var rng = SplitMix64(seed: 1)
        XCTAssertEqual(PersonTypist.vniKeys("đi", &rng).map { String($0) }, "d9i")
        XCTAssertEqual(PersonTypist.vniKeys("ươn", &rng).map { String($0) }, "u7o7n")
        XCTAssertNil(PersonTypist.vniKeys("a1", &rng))
    }

    // MARK: Kịch bản cho phiên gõ C++ (windows/ime/tests/person_typing_tests.cpp)

    /// Engine đổi cách gõ thì kết quả ghi trong file cũng phải đổi:
    ///   swift run -c release mixed-eval --write-typing-scripts
    func testSharedScriptsMatchTheEngine() throws {
        let stored = try String(contentsOf: TypingScriptFile.url, encoding: .utf8)
        let rows = try XCTUnwrap(TypingScriptFile.read(stored))
        XCTAssertGreaterThan(rows.count, 300)
        let wrong = rows.filter { TypingScriptFile.result($0) != $0.expected }
        XCTAssertTrue(wrong.isEmpty, "\(wrong.count) kịch bản cũ — chạy mixed-eval --write-typing-scripts; vd: "
                      + (wrong.first.map { "\($0.config) \(TypingEvent.text($0.events))" } ?? ""))
    }
}
