import XCTest
import InputMethodKit
@testable import VietTelex

/// THỬ NGHIỆM "bỏ lượt hỏi con trỏ ở chữ đầu từ" (WordStartCaret.swift, mặc định BẬT).
/// Phần 1: kiểu quyết định thuần — từng nhánh. Phần 2 (WordStartCaretHarnessTests):
/// đầu-cuối qua handle() với app giả.
final class WordStartCaretTests: XCTestCase {
    typealias W = WordStartCaret

    // MARK: Lớp app

    func testAppAllowedOnlyWhenEveryFactIsClean() {
        XCTAssertNil(W.appBlocker(.init()))
        let cases: [(WritableKeyPath<W.AppFacts, Bool>, Bool, W.AppBlocker)] = [
            (\.hasBundleID, false, .noBundleID),
            (\.learnedInPlace, false, .notLearnedInPlace),
            (\.fieldVerified, false, .fieldNotVerified),
            (\.needsProbe, true, .needsProbe),
            (\.asyncApply, true, .asyncApply),
            (\.offset0Append, true, .offset0Append),
            (\.webKitBrowser, true, .webKitBrowser),
            (\.perFieldBrowser, true, .perFieldBrowser),
            (\.officeWebHost, true, .officeWebHost),
            (\.spotlightOrLauncher, true, .spotlightOrLauncher),
            (\.terminal, true, .terminal),
            (\.sessionDisabled, true, .sessionDisabled),
        ]
        for (path, value, blocker) in cases {
            var f = W.AppFacts()
            f[keyPath: path] = value
            XCTAssertEqual(W.appBlocker(f), blocker, "\(blocker)")
        }
    }

    // MARK: Nhớ ở ranh giới

    func testArmsOnlyAfterATrackedWordAndAPlainNativeSpace() {
        XCTAssertNil(W.armBlocker(.init()))
        XCTAssertEqual(W.memo(after: .init(), wordEnd: 10, nowNs: 7),
                       W.Memo(caret: 11, stampNs: 7, chain: 0))
        let cases: [(WritableKeyPath<W.BoundaryFacts, Bool>, Bool, W.ArmBlocker)] = [
            (\.flagOn, false, .flagOff),
            (\.trackedWord, false, .untrackedWord),
            (\.plainSpace, false, .notPlainSpace),
            (\.keyPassesNatively, false, .keyNotNative),
            (\.rewrote, true, .rewrote),
            (\.marked, true, .marked),
            (\.edgeWord, true, .edgeWord),
            (\.mouseObservable, false, .mouseNotObservable),
            (\.hintMayApply, true, .hintMayApply),
        ]
        for (path, value, blocker) in cases {
            var f = W.BoundaryFacts()
            f[keyPath: path] = value
            XCTAssertEqual(W.armBlocker(f), blocker, "\(blocker)")
            XCTAssertNil(W.memo(after: f, wordEnd: 10, nowNs: 7), "\(blocker)")
        }
        var f = W.BoundaryFacts()
        f.app.asyncApply = true
        XCTAssertEqual(W.armBlocker(f), .app(.asyncApply))
        XCTAssertNil(W.memo(after: f, wordEnd: 10, nowNs: 7))
    }

    /// Mọi tổ hợp cờ: chỉ đúng MỘT tổ hợp (tất cả sạch) được nhớ.
    func testArmExhaustiveOverBoundaryFlags() {
        var armed = 0
        for bits in 0..<(1 << 9) {
            func on(_ i: Int) -> Bool { bits & (1 << i) != 0 }
            let f = W.BoundaryFacts(flagOn: on(0), trackedWord: on(1), plainSpace: on(2),
                                    keyPassesNatively: on(3), rewrote: on(4), marked: on(5),
                                    edgeWord: on(6), mouseObservable: on(7), hintMayApply: on(8))
            let clean = on(0) && on(1) && on(2) && on(3) && !on(4) && !on(5) && !on(6) && on(7) && !on(8)
            XCTAssertEqual(W.memo(after: f, wordEnd: 5, nowNs: 1) != nil, clean, "bits=\(bits)")
            if clean { armed += 1 }
        }
        XCTAssertEqual(armed, 1)
    }

    func testMemoCarriesChainAndRejectsBadCaret() {
        var f = W.BoundaryFacts()
        f.unverifiedChain = 3
        XCTAssertEqual(W.memo(after: f, wordEnd: 4, nowNs: 9)?.chain, 3)
        XCTAssertNil(W.memo(after: .init(), wordEnd: 0, nowNs: 9))     // từ rỗng / sổ hỏng
        XCTAssertNil(W.memo(after: .init(), wordEnd: -3, nowNs: 9))
        XCTAssertNil(W.memo(after: .init(), wordEnd: Int.max - 1, nowNs: 9))
    }

    // MARK: Chữ đầu từ

    private func start(_ edit: (inout W.StartFacts) -> Void = { _ in }) -> W.Decision {
        var f = W.StartFacts(memo: W.Memo(caret: 42, stampNs: 1_000, chain: 0), nowNs: 1_000 + 200_000_000)
        edit(&f)
        return W.decide(f)
    }

    func testUsesRememberedCaretOnlyWhenNothingElseHappened() {
        XCTAssertEqual(start(), .useRemembered(caret: 42, chain: 1))
        XCTAssertEqual(start { $0.memo = nil }, .query(.noMemo))
        XCTAssertEqual(start { $0.flagOn = false }, .query(.flagOff))
        XCTAssertEqual(start { $0.marked = true }, .query(.marked))
        XCTAssertEqual(start { $0.distrustAnchor = true }, .query(.distrustedAnchor))
        XCTAssertEqual(start { $0.tapHandoffPending = true }, .query(.tapHandoff))
        XCTAssertEqual(start { $0.unusualKey = true }, .query(.unusualKey))
        XCTAssertEqual(start { $0.reEditKey = true }, .query(.reEditKey))
    }

    /// Mọi tổ hợp cờ ở chữ đầu từ: dùng số nhớ ⇔ không cờ nào bật.
    func testDecideExhaustiveOverStartFlags() {
        for bits in 0..<(1 << 6) {
            func on(_ i: Int) -> Bool { bits & (1 << i) != 0 }
            let d = start {
                $0.flagOn = !on(0); $0.marked = on(1); $0.distrustAnchor = on(2)
                $0.tapHandoffPending = on(3); $0.reEditKey = on(4); $0.unusualKey = on(5)
            }
            if bits == 0 { XCTAssertEqual(d, .useRemembered(caret: 42, chain: 1)) }
            else if case .useRemembered = d { XCTFail("bits=\(bits) must query") }
        }
    }

    func testMemoExpiresAfterOneSecond() {
        XCTAssertEqual(W.maxAgeNs, 1_000_000_000)
        XCTAssertEqual(start { $0.nowNs = 1_000 + W.maxAgeNs }, .useRemembered(caret: 42, chain: 1))
        XCTAssertEqual(start { $0.nowNs = 1_000 + W.maxAgeNs + 1 }, .query(.expired))
        XCTAssertEqual(start { $0.nowNs = 999 }, .query(.expired))   // đồng hồ lùi: không tràn số
    }

    func testChainLimitForcesARealQuery() {
        for chain in 0..<W.maxChain {
            XCTAssertEqual(start { $0.memo = W.Memo(caret: 42, stampNs: 1_000, chain: chain) },
                           .useRemembered(caret: 42, chain: chain + 1))
        }
        XCTAssertEqual(start { $0.memo = W.Memo(caret: 42, stampNs: 1_000, chain: W.maxChain) },
                       .query(.chainLimit))
    }

    func testOnlyComparableReasonsCheckThePrediction() {
        let comparable: Set<W.QueryReason> = [.chainLimit, .reEditKey]
        for r in [W.QueryReason.noMemo, .flagOff, .expired, .marked, .distrustedAnchor,
                  .tapHandoff, .unusualKey, .reEditKey, .chainLimit] {
            XCTAssertEqual(r.comparesPrediction, comparable.contains(r), r.rawValue)
        }
        let m = W.Memo(caret: 42, stampNs: 0, chain: 0)
        XCTAssertTrue(W.queryMatches(memo: m, caret: 42, selectionLength: 0))
        XCTAssertFalse(W.queryMatches(memo: m, caret: 41, selectionLength: 0))
        XCTAssertFalse(W.queryMatches(memo: m, caret: 42, selectionLength: 3))   // có vùng chọn
        XCTAssertFalse(W.queryMatches(memo: m, caret: nil, selectionLength: 0))
    }

    // MARK: Đối chiếu ở lần thay đầu tiên

    private final class Counter { var n = 0 }

    /// App giả: chuỗi + hàm đọc; đếm số lần đọc chữ.
    private func reader(_ text: String, reads: Counter? = nil) -> (NSRange) -> String? {
        let ns = text as NSString
        return { r in
            reads?.n += 1
            guard r.location >= 0, r.location + r.length <= ns.length else { return nil }
            return ns.substring(with: r)
        }
    }

    func testVerifyConfirmedCostsNoTextRead() {
        let reads = Counter()
        // "ab cd|": từ "cd" neo ở 3, con trỏ 5.
        XCTAssertEqual(W.verify(anchor: 3, onLen: 2, fresh: 5, onScreen: "cd", read: reader("ab cd", reads: reads)),
                       .confirmed)
        XCTAssertEqual(reads.n, 0)
        XCTAssertFalse(W.Check.confirmed.isMismatch)
    }

    func testVerifyFindsWordWhenTextBeforeItGrew() {
        // App chèn thêm "XY" trước từ (tự sửa chữ): thật là "abXY cd|", số đoán neo 3.
        XCTAssertEqual(W.verify(anchor: 3, onLen: 2, fresh: 7, onScreen: "cd", read: reader("abXY cd")),
                       .moveAnchor(5))
    }

    func testVerifyFindsWordWhenTextBeforeItShrank() {
        // App rút ngắn từ trước: thật là "a cd|" (con trỏ 4), số đoán neo 3 ⇒ đọc ở 3 vượt cuối chuỗi.
        XCTAssertEqual(W.verify(anchor: 3, onLen: 2, fresh: 4, onScreen: "cd", read: reader("a cd")),
                       .moveAnchor(2))
        // …và khi phía sau còn chữ (đọc ở số đoán được nhưng không khớp).
        XCTAssertEqual(W.verify(anchor: 3, onLen: 2, fresh: 4, onScreen: "cd", read: reader("a cd tail")),
                       .moveAnchor(2))
    }

    func testVerifyKeepsAnchorWhenOnlyTheCaretReadIsStale() {
        // Chữ nằm đúng chỗ đoán; con trỏ app báo trễ một ký tự.
        XCTAssertEqual(W.verify(anchor: 3, onLen: 2, fresh: 4, onScreen: "cd", read: reader("ab cd")),
                       .keepAnchor)
        XCTAssertTrue(W.Check.keepAnchor.isMismatch)   // vẫn tính là lệch ⇒ app này bị tắt
    }

    func testVerifyUntrackedWhenWordIsNowhere() {
        XCTAssertEqual(W.verify(anchor: 3, onLen: 2, fresh: 6, onScreen: "cd", read: reader("zzzzzzzz")),
                       .untracked)
    }

    func testVerifyFallsBackToLegacyRuleWhenTextUnreadable() {
        let blind: (NSRange) -> String? = { _ in nil }
        XCTAssertEqual(W.verify(anchor: 3, onLen: 2, fresh: 8, onScreen: "cd", read: blind), .moveAnchor(6))
        XCTAssertEqual(W.verify(anchor: 3, onLen: 2, fresh: 4, onScreen: "cd", read: blind), .keepAnchor)
        // Không biết chữ trên màn hình / sổ lệch độ dài / từ rỗng ⇒ cũng luật cũ, không đọc.
        let reads = Counter()
        XCTAssertEqual(W.verify(anchor: 3, onLen: 2, fresh: 8, onScreen: nil, read: reader("ab cd", reads: reads)),
                       .moveAnchor(6))
        XCTAssertEqual(W.verify(anchor: 3, onLen: 2, fresh: 4, onScreen: "cde", read: reader("ab cd", reads: reads)),
                       .keepAnchor)
        XCTAssertEqual(W.verify(anchor: 3, onLen: 0, fresh: 4, onScreen: "", read: reader("ab cd", reads: reads)),
                       .moveAnchor(4))
        XCTAssertEqual(reads.n, 0)
    }

    func testVerifyNoCaretKeepsAnchorButCountsAsMismatch() {
        let c = W.verify(anchor: 3, onLen: 2, fresh: nil, onScreen: "cd", read: reader("ab cd"))
        XCTAssertEqual(c, .keepAnchor)
        XCTAssertTrue(c.isMismatch)
    }

    func testVerifyAmbiguousRepeatFallsBackToLegacy() {
        // "cdcd": cả hai cửa sổ đều khớp ⇒ không phân biệt được ⇒ luật cũ.
        XCTAssertEqual(W.verify(anchor: 0, onLen: 2, fresh: 4, onScreen: "cd", read: reader("cdcd")),
                       .moveAnchor(2))
    }

    func testVerifyComparesUTF16Exactly() {
        // NFD trên màn hình ≠ NFC của mình: không được coi là khớp.
        let nfd = "ab ca\u{301}"            // "cá" tách rời: c a ◌́
        XCTAssertEqual(W.verify(anchor: 3, onLen: 2, fresh: 6, onScreen: "c\u{e1}", read: reader(nfd)),
                       .untracked)
    }

    func testBackspaceNeedsExactCaretOnPredictedWord() {
        XCTAssertTrue(W.backspaceMayRewrite(predicted: false, caret: 3, selectionLength: 0, expected: 9))
        XCTAssertTrue(W.backspaceMayRewrite(predicted: true, caret: 9, selectionLength: 0, expected: 9))
        XCTAssertFalse(W.backspaceMayRewrite(predicted: true, caret: 8, selectionLength: 0, expected: 9))
        XCTAssertFalse(W.backspaceMayRewrite(predicted: true, caret: 9, selectionLength: 1, expected: 9))
        XCTAssertFalse(W.backspaceMayRewrite(predicted: true, caret: nil, selectionLength: 0, expected: 9))
    }

    // MARK: Sổ phiên

    func testMismatchDisablesThatAppOnly() {
        var s = W.Session()
        XCTAssertFalse(s.isDisabled("a"))
        XCTAssertTrue(s.isDisabled(nil))
        XCTAssertTrue(s.noteMismatch("a"))
        XCTAssertFalse(s.noteMismatch("a"))            // lần hai: đã tắt rồi
        XCTAssertTrue(s.isDisabled("a"))
        XCTAssertFalse(s.isDisabled("b"))
        XCTAssertEqual(s.mismatches, 2)
        XCTAssertEqual(s.disabled, ["a"])
        var f = W.BoundaryFacts()
        f.app.sessionDisabled = s.isDisabled("a")
        XCTAssertEqual(W.armBlocker(f), .app(.sessionDisabled))
    }

    func testDisabledListIsBoundedThenEverythingIsOff() {
        var s = W.Session()
        for i in 0..<(W.Session.maxDisabled + 10) { s.noteMismatch("app\(i)") }
        XCTAssertEqual(s.disabled.count, W.Session.maxDisabled)
        XCTAssertTrue(s.isDisabled("never-seen"))
    }

    func testSummaryLineHasCountsAndNoText() {
        var s = W.Session()
        XCTAssertFalse(s.summaryDue)
        for _ in 0..<30 { s.noteSkipped() }
        for _ in 0..<19 { s.noteQueried() }
        XCTAssertFalse(s.summaryDue)
        s.noteQueried()
        XCTAssertTrue(s.summaryDue)                    // 50 chữ đầu từ
        s.noteConfirmed(); s.noteMismatch("com.example.app")
        XCTAssertEqual(s.summary, "word-start caret: skipped=30 queried=20 (60% skipped) "
            + "confirmed=1 mismatches=1 disabled=com.example.app")
        XCTAssertEqual(W.Session().summary, "word-start caret: skipped=0 queried=0 (0% skipped) "
            + "confirmed=0 mismatches=0 disabled=(none)")
    }
}

/// Đầu-cuối qua handle() trên app in-place built-in (TextEdit) với FakeIMKClient.
final class WordStartCaretHarnessTests: XCTestCase {
    typealias W = WordStartCaret
    private var saved: (flag: Bool, debug: Bool, breaker: Bool, reEdit: Bool, restore: Bool, ctx: Bool)
        = (false, false, true, true, true, true)

    override func setUp() {
        super.setUp()
        Accessibility.testTrustOverride = true
        FocusedFieldDetector._testSetCached(false)
        FocusedFieldDetector._testSetMarked(false)
        FocusedFieldDetector._testSetPassthrough(false)
        SystemInlinePrediction.setForTesting(false)
        SystemAutoTextSettings.shared._testSet(.init(period: false, capitalize: false, quotes: false, dashes: false))
        let s = AppState.shared
        saved = (s.skipWordStartCaret, s.debugLogging, s.tapCascadeBreaker, s.reEditWord, s.autoRestore,
                 s.contextualEnglish)
        s.contextualEnglish = false       // không đề xuất/sửa ngược từ trước giữa chừng
        s.debugLogging = true
        s.tapCascadeBreaker = false       // phím của test không có khoảng cách thời gian thật
        s.autoRestore = false             // từ thử không dấu không bị "khôi phục tiếng Anh"
        s.skipWordStartCaret = true
        W.session = .init()
        W._testMouseObservable = true
        DebugLog.clear()
    }

    override func tearDown() {
        let s = AppState.shared
        s.skipWordStartCaret = saved.flag
        s.debugLogging = saved.debug
        s.tapCascadeBreaker = saved.breaker
        s.reEditWord = saved.reEdit
        s.autoRestore = saved.restore
        s.contextualEnglish = saved.ctx
        W.session = .init()
        W._testMouseObservable = nil
        Accessibility.testTrustOverride = nil
        SystemInlinePrediction.setForTesting(nil)
        s.currentBundleID = nil
        FrontmostApp.shared._testSetBundleID(nil)
        super.tearDown()
    }

    private func textEdit(_ text: String = "a ") -> ControllerHarness {
        ControllerHarness(bundleID: "com.apple.TextEdit", text: text)
    }

    private func dump(_ h: ControllerHarness) -> String {
        "text=\(h.client.string.debugDescription) \(W.session.summary)\nclient:\n"
            + h.client.log.joined(separator: "\n") + "\nlog:\n" + DebugLog.snapshot(header: [])
    }

    /// App tự sửa chữ sau lưng IME (tự sửa chính tả ở dấu cách…): thay `old` bằng `new`,
    /// con trỏ đang ở cuối dời theo. Không có sự kiện nào tới controller.
    private func appRewrites(_ h: ControllerHarness, _ old: String, to new: String) {
        let r = h.client.text.range(of: old)
        XCTAssertNotEqual(r.location, NSNotFound)
        h.client.text.replaceCharacters(in: r, with: new)
        h.client.caret += (new as NSString).length - r.length
    }

    // MARK: Tắt = như cũ

    /// Luôn bật từ 2.0.5: công tắc đã bỏ và cờ không còn gắn với UserDefaults — lựa chọn "tắt"
    /// lưu từ bản cũ để nguyên đó, không được đọc; bật / tắt trong bộ nhớ (test) không ghi gì xuống.
    func testFlagIsNoLongerStored() {
        let s = AppState.shared, key = "skipWordStartCaret"
        let before = s.defaults.object(forKey: key)
        defer { if let before { s.defaults.set(before, forKey: key) } else { s.defaults.removeObject(forKey: key) } }
        s.defaults.set(false, forKey: key)
        XCTAssertTrue(s.skipWordStartCaret, "setUp đã bật; giá trị lưu không kéo nó về tắt")
        s.skipWordStartCaret = false
        s.skipWordStartCaret = true
        XCTAssertEqual(s.defaults.object(forKey: key) as? Bool, false, "không ghi đè giá trị lưu")
        s.defaults.removeObject(forKey: key)
        s.skipWordStartCaret = false
        XCTAssertNil(s.defaults.object(forKey: key), "tắt trong bộ nhớ không lưu xuống")
        s.skipWordStartCaret = true
    }

    /// Hai công tắc đã bỏ khỏi Cài đặt: nhãn và chú thích của chúng không còn trong bảng chữ.
    func testRemovedSwitchStringsAreGone() throws {
        let path = try XCTUnwrap(Bundle.main.path(forResource: "vi", ofType: "lproj"))
        let vi = try XCTUnwrap(Bundle(path: path))
        for key in ["Skip the caret query at the start of a word (experimental)",
                    "One fewer round trip to the app per word. Turn off if letters land in the wrong place.",
                    "Accept the “end of word” signal from other apps",
                    "Apps and scripts can post com.viettelex.endWord to end the word being typed."] {
            XCTAssertEqual(vi.localizedString(forKey: key, value: "∅", table: nil), "∅", key)
        }
    }

    /// Công tắc TẮT: không số nhớ nào, không đếm gì; và BẬT thì app nhận ĐÚNG chuỗi lệnh
    /// như khi tắt — chỉ bớt lượt hỏi con trỏ.
    func testOnSendsSameEditsAsOffWithFewerCaretQueries() {
        let typed = "vieejt ban ddi tooi "
        AppState.shared.skipWordStartCaret = false
        let off = textEdit()
        off.type(typed)
        XCTAssertEqual(off.client.string, "a việt ban đi tôi ", dump(off))
        XCTAssertEqual(W.session, W.Session(), "tắt ⇒ không đếm, không nhớ")

        AppState.shared.skipWordStartCaret = true
        let on = textEdit()
        on.type(typed)
        XCTAssertEqual(on.client.string, "a việt ban đi tôi ", dump(on))
        XCTAssertEqual(on.client.log, off.client.log, dump(on))
        // "ban", "đi", "tôi" đứng sau dấu cách của một từ đã theo dõi trong ô đã kiểm.
        XCTAssertEqual(W.session.skipped, 3, dump(on))
        XCTAssertEqual(W.session.queried, 1, dump(on))
        XCTAssertEqual(W.session.mismatches, 0, dump(on))
        XCTAssertGreaterThanOrEqual(W.session.confirmed, 2, dump(on))   // "đi", "tôi" có lần thay
        XCTAssertEqual(on.client.caretReads, off.client.caretReads - 3, dump(on))
    }

    // MARK: Điều kiện nhớ

    func testNoSkipBeforeTheFieldIsVerified() {
        let h = textEdit()
        h.type("ban ban ban ")        // chưa có lần thay nào được kiểm trong ô này
        XCTAssertEqual(h.client.string, "a ban ban ban ", dump(h))
        XCTAssertEqual(W.session.skipped, 0, dump(h))
        XCTAssertEqual(W.session.queried, 3, dump(h))
    }

    func testNoSkipWhenClicksAreNotObservable() {
        W._testMouseObservable = false
        let h = textEdit()
        h.type("vieejt ban ban ")
        XCTAssertEqual(h.client.string, "a việt ban ban ", dump(h))
        XCTAssertEqual(W.session.skipped, 0, dump(h))
    }

    func testNoSkipInAsyncApplyApp() {
        let h = ControllerHarness(bundleID: "net.whatsapp.WhatsApp", text: "a ")
        h.type("vieejt ban ban ")
        XCTAssertEqual(W.session.skipped, 0, dump(h))
    }

    func testNoSkipAfterPunctuationBoundary() {
        let h = textEdit()
        h.type("vieejt,ban ")          // "," không phải dấu cách ⇒ "ban" hỏi như cũ
        XCTAssertEqual(h.client.string, "a việt,ban ", dump(h))
        XCTAssertEqual(W.session.skipped, 0, dump(h))
        h.type("ban ")                 // sau dấu cách của "ban" thì được
        XCTAssertEqual(W.session.skipped, 1, dump(h))
    }

    // MARK: Mỗi loại sự kiện xoá số nhớ

    private func assertInvalidated(by event: (ControllerHarness) -> Void, expect text: String,
                                   file: StaticString = #filePath, line: UInt = #line) {
        let h = textEdit()
        h.type("vieejt ")
        event(h)
        h.type("ban")
        XCTAssertEqual(h.client.string, text, dump(h), file: file, line: line)
        XCTAssertEqual(W.session.skipped, 0, dump(h), file: file, line: line)
        XCTAssertEqual(W.session.mismatches, 0, dump(h), file: file, line: line)
    }

    func testArrowKeyInvalidates() {
        assertInvalidated(by: { h in
            h.keyCode(123)                 // ←: handle() trả false, app dời con trỏ
            h.client.caret -= 1
        }, expect: "a việtban ")
    }

    func testBackspaceInvalidates() {
        AppState.shared.reEditWord = false   // ⌫ không mở lại từ vừa chốt — chỉ xoá dấu cách
        assertInvalidated(by: { $0.key(code: 51, chars: "\u{7f}") }, expect: "a việtban")
    }

    func testSecondSpaceInvalidates() {
        assertInvalidated(by: { $0.key(" ") }, expect: "a việt  ban")
    }

    func testReturnInvalidates() {
        assertInvalidated(by: { $0.enter() }, expect: "a việt \nban")
    }

    func testPunctuationInvalidates() {
        assertInvalidated(by: { $0.key(".") }, expect: "a việt .ban")
    }

    func testCommandComboInvalidates() {
        assertInvalidated(by: { h in
            // ⌘← : app đưa con trỏ về đầu dòng; handle() thấy phím có ⌘ và trả false.
            let ev = NSEvent.keyEvent(with: .keyDown, location: .zero, modifierFlags: [.command],
                                      timestamp: 5000, windowNumber: 0, context: nil, characters: "\u{F702}",
                                      charactersIgnoringModifiers: "\u{F702}", isARepeat: false, keyCode: 123)!
            XCTAssertFalse(h.controller.handle(ev, client: h.client))
            h.client.caret = 0
        }, expect: "bana việt ")
    }

    func testModifierDownAloneInvalidates() {
        assertInvalidated(by: { h in
            // ⌘ xuống rồi nhả, không phím nào theo sau (vd ⌘-click): flagsChanged.
            let ev = NSEvent.keyEvent(with: .flagsChanged, location: .zero, modifierFlags: [.command],
                                      timestamp: 5000, windowNumber: 0, context: nil, characters: "",
                                      charactersIgnoringModifiers: "", isARepeat: false, keyCode: 55)!
            XCTAssertFalse(h.controller.handle(ev, client: h.client))
        }, expect: "a việt ban")
    }

    func testShiftDownDoesNotInvalidate() {
        let h = textEdit()
        h.type("vieejt ")
        let ev = NSEvent.keyEvent(with: .flagsChanged, location: .zero, modifierFlags: [.shift],
                                  timestamp: 5000, windowNumber: 0, context: nil, characters: "",
                                  charactersIgnoringModifiers: "", isARepeat: false, keyCode: 56)!
        XCTAssertFalse(h.controller.handle(ev, client: h.client))
        h.type("Ban")
        XCTAssertEqual(h.client.string, "a việt Ban", dump(h))
        XCTAssertEqual(W.session.skipped, 1, dump(h))
    }

    func testDropCompositionInvalidates() {
        // activateServer / deactivateServer / thông báo click / tín hiệu endWord đều đi qua
        // dropComposition — đó là chỗ xoá số nhớ.
        assertInvalidated(by: { $0.controller._testDropComposition(cause: "click") },
                          expect: "a việt ban")
    }

    func testReEditKeyAtWordStartQueriesAndConfirmsPrediction() {
        AppState.shared.reEditWord = true
        let h = textEdit()
        h.type("vieejt sang ")         // "s" trên engine rỗng là phím sửa dấu từ đã gõ
        XCTAssertEqual(h.client.string, "a việt sang ", dump(h))
        XCTAssertEqual(W.session.skipped, 0, dump(h))
        XCTAssertEqual(W.session.mismatches, 0, dump(h))
        XCTAssertGreaterThanOrEqual(W.session.confirmed, 1, dump(h))   // lượt hỏi thật khớp số đoán
    }

    func testChainLimitForcesQueryThenResumes() {
        let h = textEdit()
        h.type("vieejt " + String(repeating: "ban ", count: W.maxChain + 2))
        XCTAssertEqual(h.client.string, "a việt " + String(repeating: "ban ", count: W.maxChain + 2), dump(h))
        // maxChain từ đoán liền nhau, từ kế hỏi thật (khớp), từ sau đó lại đoán.
        XCTAssertEqual(W.session.skipped, W.maxChain + 1, dump(h))
        XCTAssertEqual(W.session.queried, 2, dump(h))
        XCTAssertEqual(W.session.mismatches, 0, dump(h))
        XCTAssertGreaterThanOrEqual(W.session.confirmed, 1, dump(h))
    }

    // MARK: Số đoán sai ⇒ chữ vẫn đúng chỗ, app bị tắt

    func testAppGrewTextBehindUs_WordStillLandsRight_ThenSelfDisables() {
        let h = textEdit()
        h.type("vieejt ")
        appRewrites(h, "việt", to: "Việt Nam")        // con trỏ thật +4, mình không biết
        h.type("ddi ")
        XCTAssertEqual(h.client.string, "a Việt Nam đi ", dump(h))
        XCTAssertEqual(W.session.skipped, 1, dump(h))
        XCTAssertEqual(W.session.mismatches, 1, dump(h))
        XCTAssertTrue(W.session.isDisabled("com.apple.TextEdit"))
        h.type("ban tooi ")                            // từ đây hỏi như cũ
        XCTAssertEqual(h.client.string, "a Việt Nam đi ban tôi ", dump(h))
        XCTAssertEqual(W.session.skipped, 1, dump(h))
        XCTAssertTrue(DebugLog.snapshot(header: []).contains("word-start caret MISMATCH com.apple.TextEdit"), dump(h))
    }

    func testAppShrankTextBehindUs_WordStillLandsRight() {
        let h = textEdit()
        h.type("vieejt ")
        appRewrites(h, "việt", to: "vi")               // con trỏ thật −2
        h.type("ddi ")
        XCTAssertEqual(h.client.string, "a vi đi ", dump(h))
        XCTAssertEqual(W.session.mismatches, 1, dump(h))
        XCTAssertTrue(W.session.isDisabled("com.apple.TextEdit"))
    }

    func testWrongPredictionWithoutAnyReplaceIsHarmless() {
        let h = textEdit()
        h.type("vieejt ")
        appRewrites(h, "việt", to: "Việt Nam")
        h.type("ban ")                                 // không có lần thay ⇒ chữ chèn tại con trỏ app
        XCTAssertEqual(h.client.string, "a Việt Nam ban ", dump(h))
    }

    func testBackspaceOnPredictedWord() {
        let h = textEdit()
        h.type("vieejt ba")
        h.key(code: 51, chars: "\u{7f}")
        XCTAssertEqual(h.client.string, "a việt b", dump(h))
        XCTAssertEqual(W.session.mismatches, 0, dump(h))
        h.type("an ")
        XCTAssertEqual(h.client.string, "a việt ban ", dump(h))
    }

    func testBackspaceOnWrongPredictionGoesNative() {
        let h = textEdit()
        h.type("vieejt ")
        appRewrites(h, "việt", to: "Việt Nam")
        h.type("ba")
        h.key(code: 51, chars: "\u{7f}")               // lệch ⇒ không viết lại cửa sổ, ⌫ của app
        XCTAssertEqual(h.client.string, "a Việt Nam b", dump(h))
        XCTAssertEqual(W.session.mismatches, 1, dump(h))
        XCTAssertTrue(W.session.isDisabled("com.apple.TextEdit"))
    }

    // MARK: Số đếm trong nhật ký

    func testSummaryLineReachesDebugLog() {
        let h = textEdit()
        h.type("vieejt " + String(repeating: "ban ", count: W.Session.summaryEvery))
        let log = DebugLog.snapshot(header: [])
        XCTAssertTrue(log.contains("word-start caret: skipped="), dump(h))
        XCTAssertTrue(DebugHeader.build().contains { $0.hasPrefix("word-start caret: skipped=") })
        XCTAssertTrue(DebugHeader.build().contains { $0.contains("skipWordStartCaret=true") })
    }
}
