// Ngữ cảnh câu cho chọn phím (TouchContext, SentenceContext) — song sinh Android TouchContextTests.kt +
// TouchContextFlowTest.kt: vector chung, luật không cướp phím, vòng đời, controller thật, chi phí.
import XCTest

final class TouchContextTests: XCTestCase {
    private static let prior = TelexKeyPrior.fromAsset()!
    private var prior: TelexKeyPrior { Self.prior }
    private var lm: SyllableLM { SyllableLM.shared! }

    /// QWERTY iPhone dọc như TouchSim.Geo: bước 40, mặt 34; hàng 54, mặt 42.
    private struct Geo {
        var rects: [CGRect] = [], keys: [Character] = [], index: [Character: Int] = [:]
        init() {
            for (r, row) in [("qwertyuiop", 0.0), ("asdfghjkl", 0.5), ("zxcvbnm", 1.5)].enumerated() {
                for (i, c) in row.0.enumerated() {
                    index[c] = rects.count; keys.append(c)
                    rects.append(CGRect(x: (row.1 + Double(i) + 0.5) * 40 - 17, y: (Double(r) + 0.5) * 54 - 21, width: 34, height: 42))
                }
            }
        }
    }
    private let g = Geo()

    private func context(_ prev2: String?, _ prev: String) -> TouchContext? {
        let c = TouchContext()
        return c.prepare(prev: prev, prev2: prev2, lm: lm, trie: prior.trie) ? c : nil
    }

    func testSharedVectors() throws {
        let url = try XCTUnwrap(Bundle(for: TouchContextTests.self).url(forResource: "touch-context", withExtension: "txt"))
        let rows = try String(contentsOf: url, encoding: .utf8).components(separatedBy: "\n")
            .filter { !$0.isEmpty && !$0.hasPrefix("#") }.map { $0.components(separatedBy: "\t") }
        XCTAssertGreaterThan(rows.count, 200)
        func opt(_ s: String) -> String? { s == "-" ? nil : s }
        var cache: [String: TouchContext?] = [:], flips = 0
        for r in rows {
            let key = r[1] + "\t" + r[2]
            if cache[key] == nil { cache[key] = .some(context(opt(r[1]), r[2])) }
            let c = cache[key]!
            switch r[0] {
            case "n": XCTAssertEqual(c?.count ?? 0, Int(r[3]), "\(r)")
            case "p":
                let got = prior.forRaw(opt(r[3]) ?? "", context: c)?(try XCTUnwrap(r[4].first))
                if let want = opt(r[5]).flatMap(Float.init) {
                    XCTAssertEqual(try XCTUnwrap(got), want, accuracy: want * 2e-3 + 1e-7, "\(r)")
                } else { XCTAssertNil(got, "\(r)") }
            case "pick":
                let near = try XCTUnwrap(r[4].first), a = try XCTUnwrap(g.index[near]), b = try XCTUnwrap(g.index[XCTUnwrap(r[5].first)])
                let t = try XCTUnwrap(Double(r[6])), ra = g.rects[a], rb = g.rects[b]
                let p = CGPoint(x: ra.midX + (rb.midX - ra.midX) * t, y: ra.midY + (rb.midY - ra.midY) * t)
                func pick(_ x: TouchContext?) -> String {
                    guard let f = prior.forRaw(opt(r[3]) ?? "", context: x) else { return r[4] }
                    return String(g.keys[TouchTarget.choose(p, rects: g.rects, keys: g.keys, nearest: a, prior: f)])
                }
                XCTAssertEqual(pick(nil), r[7], "\(r)"); XCTAssertEqual(pick(c), r[8], "\(r)")
                if r[7] != r[8] { flips += 1 }
            default: XCTFail("\(r)")
            }
        }
        XCTAssertGreaterThanOrEqual(flips, 10, "vector phải có chỗ ngữ cảnh đổi phím")
    }

    /// Cách gõ đọc thẳng từ lexicon = TelexSpell.variants trên MỌI âm tiết.
    func testSpellingsMatchVariants() {
        for id in 0..<VNLexicon2Data.count {
            var want: [String: Float] = [:], got: [String: Float] = [:]
            for v in TelexSpell.variants(VNSuggest.display(id)) ?? [] { want[v.keys, default: 0] += v.share }
            TouchContext.spell(id) { p, s in
                let k = String((0..<Int(p >> 60)).map { Character(UnicodeScalar(UInt8(p >> UInt64(5 * $0) & 31) + 0x61)) })
                got[k, default: 0] += s
            }
            guard want.count == got.count, want.allSatisfy({ abs($0.value - (got[$0.key] ?? -1)) < 1e-5 }) else {
                return XCTFail("\(VNSuggest.display(id)): \(want) ≠ \(got)")
            }
        }
    }

    /// Lõi phím luôn thắng dù ngữ cảnh kéo mạnh cỡ nào.
    func testCoreAlwaysWins() throws {
        for (p2, p1) in [(nil, "mùa"), (nil, "cảm"), ("chúc", "mừng"), ("thành", "phố"), (nil, "của")] as [(String?, String)] {
            let c = try XCTUnwrap(context(p2, p1))
            for raw in ["", "x", "h", "ng", "tr", "ti"] {
                let f = try XCTUnwrap(prior.forRaw(raw, context: c))
                for (i, r) in g.rects.enumerated() {
                    for fx in [0.26, 0.5, 0.74] { for fy in [0.26, 0.5, 0.74] {
                        let p = CGPoint(x: r.minX + r.width * fx, y: r.minY + r.height * fy)
                        XCTAssertEqual(TouchTarget.choose(p, rects: g.rects, keys: g.keys, nearest: i, prior: f), i, "\(p1) \(raw)")
                    } }
                }
            }
        }
    }

    /// Không từ dự đoán nào khớp chuỗi đang gõ ⇒ prior ĐÚNG BẰNG lúc không ngữ cảnh.
    func testContradictedContextIsExactlyTodaysPrior() throws {
        let c = try XCTUnwrap(context(nil, "mùa"))
        let letters = (UInt8(0x61)...0x7A).map { Character(UnicodeScalar($0)) }
        var compared = 0
        for raw in ["khum", "hel", "wor", "app", "ngh"] {
            var packed: UInt64 = 0
            for (i, b) in raw.utf8.enumerated() { packed |= UInt64(b - 0x61) << UInt64(5 * i) }
            guard c.weight(packed, raw.utf8.count) == 0, let a = prior.forRaw(raw), let b = prior.forRaw(raw, context: c) else { continue }
            for k in letters { XCTAssertEqual(a(k), b(k), "\(raw)\(k)") }
            compared += 1
        }
        XCTAssertGreaterThan(compared, 0)
        XCTAssertNil(prior.forRaw("qqq", context: c))
        XCTAssertNil(prior.forTyping("x", vniMode: true, context: c))
    }

    // MARK: vòng đời

    private final class Bench {
        var bg: [() -> Void] = [], main: [() -> Void] = []
        private(set) var ctx: SentenceContext!
        init(_ model: @escaping () -> (SyllableLM, KeyTrie)?) {
            ctx = SentenceContext(background: { [unowned self] in bg.append($0) }, main: { [unowned self] in main.append($0) }, model: model)
        }
        func step() { if !bg.isEmpty { bg.removeFirst()() }; if !main.isEmpty { main.removeFirst()() } }
    }
    private func bench() -> Bench { let m = (lm, prior.trie); return Bench { m } }

    func testReadyOnlyAfterBackgroundAndOnlyForSameWords() {
        let b = bench()
        b.ctx.update(prev: "mùa", prev2: nil)
        XCTAssertNil(b.ctx.current(prev: "mùa", prev2: nil), "chưa soạn xong ⇒ như cũ")
        b.bg.removeFirst()()
        XCTAssertNil(b.ctx.current(prev: "mùa", prev2: nil), "nền xong nhưng main chưa nhận")
        b.main.removeFirst()()
        XCTAssertNotNil(b.ctx.current(prev: "mùa", prev2: nil))
        XCTAssertNil(b.ctx.current(prev: "học", prev2: nil))
        XCTAssertNil(b.ctx.current(prev: "mùa", prev2: "hai"))
        XCTAssertNil(b.ctx.current(prev: nil, prev2: nil))
        b.ctx.update(prev: "mùa", prev2: nil)
        XCTAssertTrue(b.bg.isEmpty, "cùng từ ⇒ không soạn lại")
    }

    func testNewerWordWhileBusyWinsAndResetDropsInFlight() {
        let b = bench()
        for w in ["mùa", "học", "cảm"] { b.ctx.update(prev: w, prev2: nil) }
        XCTAssertEqual(b.bg.count, 1, "một lượt nền mỗi lúc")
        b.step()
        XCTAssertNil(b.ctx.current(prev: "mùa", prev2: nil)); XCTAssertNil(b.ctx.current(prev: "cảm", prev2: nil))
        b.step()
        XCTAssertNotNil(b.ctx.current(prev: "cảm", prev2: nil))
        b.ctx.reset()
        XCTAssertNil(b.ctx.current(prev: "cảm", prev2: nil), "ô mới")
        b.ctx.update(prev: "mùa", prev2: nil); b.ctx.reset(); b.step()
        XCTAssertNil(b.ctx.current(prev: "mùa", prev2: nil), "lượt đang chạy lúc đổi ô bị bỏ")
        b.ctx.update(prev: "mùa", prev2: nil); b.step()
        XCTAssertNotNil(b.ctx.current(prev: "mùa", prev2: nil))
    }

    func testMissingModelOrUnknownWordDoesNothing() {
        let b = Bench { nil }
        b.ctx.update(prev: "mùa", prev2: nil); b.step()
        XCTAssertNil(b.ctx.current(prev: "mùa", prev2: nil))
        let k = bench()
        k.ctx.update(prev: "check", prev2: "mình"); k.step()
        XCTAssertNil(k.ctx.current(prev: "check", prev2: "mình"))
    }

    // MARK: controller thật

    @MainActor private func withRig(_ set: [String: Any], _ body: (KeyboardBenchTests.Rig) throws -> Void) rethrows {
        let saved = UserDefaultsProvider.shared
        KeyboardViewController.debugHermetic = true
        defer { UserDefaultsProvider.shared = saved; KeyboardViewController.debugHermetic = false }
        TelexKeyPrior.warmUp()
        let d = KeyboardBenchTests.makeDefaults("C")
        for (k, v) in set { d.set(v, forKey: k) }
        UserDefaultsProvider.shared = d
        let rig = KeyboardBenchTests.Rig()
        defer { rig.close() }
        try body(rig)
    }

    @MainActor private func type(_ rig: KeyboardBenchTests.Rig, _ s: String) {
        for c in s { rig.vc.debugHandle(c == " " ? .space : .letter(c)) }
    }

    /// Chờ lượt soạn nền (hàng đợi gợi ý thật).
    @MainActor private func ready(_ rig: KeyboardBenchTests.Rig) -> Bool {
        for _ in 0..<200 where rig.vc.debugTouchContext == nil { KeyboardBenchTests.spin(0.02) }
        return rig.vc.debugTouchContext != nil
    }

    @MainActor func testControllerFollowsWordsAndResets() throws {
        try withRig(["smartTouch": true, "showSuggestions": true]) { rig in
            XCTAssertNil(rig.vc.debugTouchContext, "đầu ô")
            let ends: [(String, () -> Void)] = [
                ("hết câu", { rig.vc.debugHandle(.text(".")) }),
                ("xuống dòng", { rig.vc.debugHandle(.newline) }),
                ("dời con trỏ", { rig.vc.debugHandle(.moveCursor(-1)) }),
                ("xoá ô", { rig.vc.debugHandle(.clearField) }),
            ]
            for (name, end) in ends {
                type(rig, "muaf ")
                XCTAssertTrue(ready(rig), name)
                type(rig, "x")
                XCTAssertNotNil(rig.vc.debugTouchContext, "đang gõ từ kế vẫn còn")
                let with = try XCTUnwrap(rig.vc.debugTouchPrior()?("u")), without = try XCTUnwrap(prior.forRaw("x")?("u"))
                XCTAssertGreaterThan(with, without, "mùa x… ⇒ nghiêng về u (xuân)")
                end()
                XCTAssertNil(rig.vc.debugTouchContext, name)
                rig.vc.debugHandle(.space)   // "x.muaf" dính liền = mã/địa chỉ (engine giữ nguyên văn)
            }
        }
    }

    @MainActor func testOffOrNoWordModelMeansNoObject() {
        withRig(["smartTouch": false, "showSuggestions": true]) { XCTAssertNil($0.vc.debugSentenceContext, "công tắc tắt") }
        withRig(["smartTouch": true]) { XCTAssertNil($0.vc.debugSentenceContext, "gợi ý + vuốt tắt ⇒ không nạp mô hình") }
        withRig(["smartTouch": true, "showSuggestions": true, "vniMode": true]) { XCTAssertNil($0.vc.debugSentenceContext, "VNI") }
    }

    // MARK: chi phí (Debug -Onone trên simulator — Release nhanh hơn nhiều)

    func testCostPerTouchAndPerWord() throws {
        let c = try XCTUnwrap(context(nil, "của")), raws = ["", "x", "h", "th", "ng"]
        var sink: Float = 0
        func best(_ n: Int, _ f: (Int) -> Void) -> Double {
            var t = Double.infinity
            for _ in 0..<5 {
                let t0 = CFAbsoluteTimeGetCurrent()
                for i in 0..<n { f(i) }
                t = min(t, (CFAbsoluteTimeGetCurrent() - t0) * 1e6 / Double(n))
            }
            return t
        }
        func touch(_ x: TouchContext?) -> Double {
            best(2000) { i in if let f = prior.forRaw(raws[i % 5], context: x) { sink += (f("u") ?? 0) + (f("i") ?? 0) + (f("o") ?? 0) } }
        }
        let old = touch(nil), new = touch(c), buffer = TouchContext()
        let word = best(20) { _ in buffer.prepare(prev: "và", prev2: nil, lm: lm, trie: prior.trie) }
        print(String(format: "TOUCH-CTX iOS chạm %.2f → %.2f µs, soạn dòng dài nhất %.0f µs (%.1f)", old, new, word, sink))
        XCTAssertLessThan(new, 500)
        XCTAssertLessThan(word, 50_000)
    }
}
