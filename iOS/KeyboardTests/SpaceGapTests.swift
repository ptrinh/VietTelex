// Khe giữa hàng chữ cuối và phím cách (SpaceGap) — song sinh Android SpaceGapTests.kt + SpaceGapFlowTest.kt:
// vector chung, hình học, luồng KeyboardView / controller thật, chi phí.
import XCTest

final class SpaceGapTests: XCTestCase {
    private var isPad: Bool { UIDevice.current.userInterfaceIdiom == .pad }

    private struct Row { let mode: SpaceGap.Mode; let raw: String; let key: Character; let space: Bool }
    private func rows() throws -> [Row] {
        let url = try XCTUnwrap(Bundle(for: SpaceGapTests.self).url(forResource: "space-gap", withExtension: "txt"))
        let modes: [String: SpaceGap.Mode] = ["telex": .telex, "vni": .vni, "english": .english]
        return try String(contentsOf: url, encoding: .utf8).components(separatedBy: "\n")
            .filter { !$0.isEmpty && !$0.hasPrefix("#") }
            .map { line in
                let p = line.components(separatedBy: "\t")
                return Row(mode: try XCTUnwrap(modes[p[0]]), raw: p[1], key: try XCTUnwrap(p[2].first), space: p[3] == "space")
            }
    }

    func testSharedVectors() throws {
        let trie = TelexKeyPrior.warmUp().trie, rows = try rows()
        XCTAssertGreaterThanOrEqual(rows.count, 60)
        for r in rows {
            XCTAssertEqual(SpaceGap.endsWord(r.raw, key: r.key, mode: r.mode, trie: trie), r.space, "\(r)")
        }
    }

    /// Telex: x, z (và mọi phím dấu) không bao giờ thành dấu cách, dù từ đã trọn.
    func testTelexMarkKeysAlwaysLetters() {
        let trie = TelexKeyPrior.warmUp().trie
        for w in ["anh", "em", "khoong", "nhaf", "ddi", "the"] {
            for k in "sfrxjzwXZ" { XCTAssertFalse(SpaceGap.endsWord(w, key: k, mode: .telex, trie: trie), "\(w)+\(k)") }
        }
    }

    func testGapGeometry() {
        let letter = CGRect(x: 80, y: 50, width: 34, height: 50), space = CGRect(x: 50, y: 110, width: 100, height: 43)
        func c(_ x: CGFloat, _ y: CGFloat) -> Bool { SpaceGap.contains(CGPoint(x: x, y: y), letter: letter, space: space) }
        XCTAssertFalse(c(97, 99.9), "trong khung chữ")
        XCTAssertTrue(c(97, 100)); XCTAssertTrue(c(97, 109.9))
        XCTAssertFalse(c(97, 110), "phím cách")
        XCTAssertFalse(c(49, 105)); XCTAssertFalse(c(150, 105))
        let flush = CGRect(x: 50, y: 100, width: 100, height: 43)
        for y in stride(from: CGFloat(90), to: 120, by: 0.5) {
            XCTAssertFalse(SpaceGap.contains(CGPoint(x: 97, y: y), letter: letter, space: flush), "hai hàng sát nhau")
        }
    }

    /// Chi phí một chạm TRONG KHE (lô nhanh nhất; Debug -Onone trên simulator — Release nhanh hơn nhiều).
    func testCostPerGapTouch() throws {
        let trie = TelexKeyPrior.warmUp().trie, rows = try rows()
        var us = Double.infinity, hits = 0
        for _ in 0..<5 {
            let t0 = CFAbsoluteTimeGetCurrent()
            for i in 0..<2000 {
                let r = rows[i % rows.count]
                if SpaceGap.endsWord(r.raw, key: r.key, mode: r.mode, trie: trie) { hits += 1 }
            }
            us = min(us, (CFAbsoluteTimeGetCurrent() - t0) * 1e6 / 2000)
        }
        print(String(format: "SPACE-GAP iOS %.2f µs/chạm trong khe (%d)", us, hits))
        XCTAssertLessThan(us, 200)
    }

    // MARK: KeyboardView

    @MainActor private func makeKeyboard(width: CGFloat = 402, split: Bool = false, oneHand: OneHandSide = .off, large: Bool = false,
                                         onKey: @escaping (KeyboardView.Key) -> Void = { _ in }) -> (KeyboardView, UIView) {
        let kb = KeyboardView(needsGlobe: false, inputController: nil, onKey: onKey)
        kb.largeKeys = large
        let host = UIView(frame: CGRect(x: 0, y: 0, width: width, height: 500))
        host.addSubview(kb)
        kb.frame = CGRect(x: 0, y: 0, width: width, height: 260)
        if split { kb.debugScreenSize = CGSize(width: 951, height: 669) }
        kb.configureInputKind(.normal)
        kb.layoutIfNeeded()
        if split { kb.debugSetSplit(true) }
        kb.configureOneHand(oneHand)
        kb.frame.size.height = kb.debugRequestedHeight
        kb.setNeedsLayout(); kb.layoutIfNeeded()
        return (kb, host)
    }

    @MainActor private func spaces(_ kb: KeyboardView) -> [(KeyboardView.KeyButton, CGRect)] {
        kb.debugAllKeyButtons().filter { !$0.isHidden && $0.accessibilityLabel == "Dấu cách" }.map { ($0, kb.convert($0.bounds, from: $0)) }
    }

    @MainActor func testGapGoesToSpaceInEveryLayout() throws {
        try XCTSkipIf(isPad)
        for (name, w, split, hand, large) in [("dọc", 402, false, OneHandSide.off, false), ("lớn", 440, false, .off, true),
                                             ("một tay trái", 402, false, .left, false), ("một tay phải", 402, false, .right, false),
                                             ("ngang", 874, false, .off, false), ("tách đôi", 801, true, .off, false)]
            as [(String, CGFloat, Bool, OneHandSide, Bool)] {
            let (kb, host) = makeKeyboard(width: w, split: split, oneHand: hand, large: large)
            var asked: [Character] = [], answer = true, checked = 0
            for (space, sf) in spaces(kb) {
                for c in "zxcvbnm" {
                    for f in kb.debugLetterFrames(String(c)) where f.maxY < sf.minY && f.midX > sf.minX && f.midX < sf.maxX {
                        // Khe chữ còn giữ: phím cách đã nở 5.5 lên trên, luật dùng phần còn lại.
                        let gap = CGPoint(x: f.midX, y: f.maxY + 0.2), face = CGPoint(x: f.midX, y: f.maxY - 0.5)
                        kb.spaceGapEndsWord = nil
                        let before = kb.hitTest(gap, with: nil)
                        kb.spaceGapEndsWord = { asked.append($0); return answer }
                        asked = []; answer = true
                        XCTAssertTrue(kb.hitTest(gap, with: nil) === space, "\(name) \(c) khe")
                        XCTAssertEqual(asked, [c], "\(name): hỏi đúng phím sẽ ra")
                        asked = []
                        XCTAssertTrue(kb.hitTest(face, with: nil) === kb, "\(name) \(c) trong khung ⇒ router chữ")
                        XCTAssertEqual(asked, [], "\(name): trong khung không hỏi")
                        answer = false
                        XCTAssertTrue(kb.hitTest(gap, with: nil) === before, "\(name) \(c) từ còn đi tiếp ⇒ như cũ")
                        checked += 1
                    }
                }
            }
            XCTAssertGreaterThanOrEqual(checked, 2, name)
            withExtendedLifetime(host) {}
        }
    }

    @MainActor func testSwipeOrKeyCommandsKeepLetter() throws {
        try XCTSkipIf(isPad)
        let (kb, host) = makeKeyboard()
        let f = try XCTUnwrap(kb.debugLetterFrame("v")), gap = CGPoint(x: f.midX, y: f.maxY + 0.2)
        let space = try XCTUnwrap(spaces(kb).first).0
        kb.spaceGapEndsWord = { _ in true }
        XCTAssertTrue(kb.hitTest(gap, with: nil) === space)
        kb.swipeEnabled = true
        XCTAssertFalse(kb.hitTest(gap, with: nil) === space, "gõ vuốt bật")
        kb.swipeEnabled = false
        kb.keyCommandsEnabled = true
        XCTAssertFalse(kb.hitTest(gap, with: nil) === space, "vuốt phím ra lệnh bật")
        kb.keyCommandsEnabled = false
        withExtendedLifetime(host) {}
    }

    /// Gõ cuộn: phím chờ nhấc (",") phải chốt TRƯỚC khi hỏi từ, và chỉ một lần.
    @MainActor func testPendingKeyCommitsBeforeAskingWord() throws {
        try XCTSkipIf(isPad)
        var log: [String] = []
        let (kb, host) = makeKeyboard(onKey: { log.append("\($0)") })
        let f = try XCTUnwrap(kb.debugLetterFrame("v"))
        kb.spaceGapEndsWord = { _ in log.append("hỏi"); return true }
        try XCTUnwrap(kb.debugKeyButton(",")).sendActions(for: .touchDown)
        XCTAssertEqual(log, [])
        _ = kb.hitTest(CGPoint(x: f.midX, y: f.maxY + 0.2), with: nil)
        XCTAssertEqual(log.count, 2, "\(log)")
        XCTAssertEqual(log.last, "hỏi")
        withExtendedLifetime(host) {}
    }

    // MARK: controller thật

    @MainActor func testControllerUsesTypedWordAndSwitch() throws {
        try XCTSkipIf(isPad)
        let saved = UserDefaultsProvider.shared
        KeyboardViewController.debugHermetic = true
        defer { UserDefaultsProvider.shared = saved; KeyboardViewController.debugHermetic = false }
        TelexKeyPrior.warmUp()
        for on in [true, false] {
            let d = KeyboardBenchTests.makeDefaults("C")
            d.set(on, forKey: "smartTouch")
            UserDefaultsProvider.shared = d
            let rig = KeyboardBenchTests.Rig()
            defer { rig.close() }
            let kb = rig.vc.debugKeyboard
            XCTAssertEqual(kb.spaceGapEndsWord != nil, on, "tắt ⇒ không closure")
            guard on else { continue }
            let ends = try XCTUnwrap(kb.spaceGapEndsWord)
            XCTAssertFalse(ends("v"), "từ rỗng")
            for c in "anh" { rig.vc.debugHandle(.letter(c)) }
            XCTAssertTrue(ends("v")); XCTAssertFalse(ends("x"), "x là dấu ngã")
            let f = try XCTUnwrap(kb.debugLetterFrame("v"))
            let hit = try XCTUnwrap(kb.hitTest(CGPoint(x: f.midX, y: f.maxY + 0.2), with: nil) as? UIControl)
            XCTAssertEqual(hit.accessibilityLabel, "Dấu cách")
            hit.sendActions(for: .touchDown); hit.sendActions(for: .touchUpInside)
            KeyboardBenchTests.spin(0.05)
            XCTAssertEqual(rig.proxy.text.lowercased(), "anh ")
            for c in "duo" { rig.vc.debugHandle(.letter(c)) }
            XCTAssertFalse(ends("c"), "duo + c → được")
        }
    }
}
