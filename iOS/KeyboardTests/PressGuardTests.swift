// Bấm có chủ đích (PressGuard, 26/12/2026): nút 📋 trên thanh gợi ý không mở khi đang gõ / trượt / chạm mép
// dưới / chạm phớt; phím ⇧ bỏ chạm phớt mà vẫn bật kịp cho người gõ nhanh. Phần THUẦN cùng bộ ca với Android
// PressGuardTests.kt — sửa cả hai. Cuối file: đường thật qua KeyboardView + controller.
import XCTest
import UIKit

/// Clipboard trống: mở bảng trong test không đụng UIPasteboard thật.
private final class EmptyPasteboard: PasteboardSource {
    var changeCount: Int { 1 }
    var hasStrings: Bool { false }
    var string: String? { nil }
    var types: [String] { [] }
}

final class PressGuardTests: XCTestCase {
    private typealias G = PressGuard

    // Ô nút 📋 (pt): x 300…340, dải cao 42; icon tâm y = 20, cao 21 ⇒ vùng chạm tới 32,5.
    private let zone = CGRect(x: 300, y: 0, width: 40, height: 42)
    private let bottom = PressGuard.clipboardBottom(zoneBottom: 42, iconCenterY: 20, iconHalfHeight: 10.5)
    private let p = CGPoint(x: 320, y: 18)
    private let key: TimeInterval = 10          // phím gần nhất chạm / nhấc lúc này (giây)
    private let normal = 22.0, light = 10.0

    /// Người dùng đã gõ 12 phím, vùng tiếp xúc 20–24 ⇒ quen ≈ 22, "nhẹ" là dưới ~15,4.
    private func usual() -> G.Contact {
        var c = G.Contact()
        for _ in 0..<6 { c.add(20); c.add(24) }
        return c
    }
    /// Máy báo một hằng số cho mọi chạm ⇒ không dùng được.
    private func constant() -> G.Contact {
        var c = G.Contact()
        for _ in 0..<12 { c.add(1) }
        return c
    }

    private func down(_ at: TimeInterval, at pt: CGPoint? = nil, panelOpen: Bool = false, lastKey: TimeInterval?? = nil,
                      keyDown: Bool = false, source: G.Source = .finger) -> G.Verdict {
        G.clipboardDown(at: pt ?? p, now: at, zone: zone, bottom: bottom, panelOpen: panelOpen,
                        lastKey: lastKey ?? key, keyDown: keyDown, source: source)
    }
    private func up(_ downAt: TimeInterval, _ at: TimeInterval, at pt: CGPoint? = nil, travel: CGFloat = 0,
                    size: Double? = nil, panelOpen: Bool = false, lastKey: TimeInterval?? = nil,
                    baseline: G.Contact? = nil, source: G.Source = .finger) -> G.Verdict {
        G.clipboardUp(downAt: downAt, at: pt ?? p, now: at, travel: travel, size: size ?? normal, zone: zone,
                      bottom: bottom, panelOpen: panelOpen, lastKey: lastKey ?? key, baseline: baseline ?? usual(),
                      source: source)
    }
    /// Cả cú bấm: chạm xuống `downAt`, nhấc `upAt` — kết quả của bước đầu tiên từ chối.
    private func press(_ downAt: TimeInterval, _ upAt: TimeInterval, size: Double? = nil, baseline: G.Contact? = nil,
                       lastKey: TimeInterval?? = nil) -> G.Verdict {
        let d = down(downAt, lastKey: lastKey)
        return d.accepted ? up(downAt, upAt, size: size, lastKey: lastKey, baseline: baseline) : d
    }

    // MARK: hằng số — hai nền tảng phải giống nhau

    func testConstantsMatchAndroid() {
        XCTAssertEqual(G.typingWindow, 0.5)
        XCTAssertEqual(G.maxSlide, 10)
        XCTAssertEqual(G.keySideMargin, 2)
        XCTAssertEqual(G.grazeDuration, 0.04)
        XCTAssertEqual(G.lightRatio, 0.7)
        XCTAssertEqual(G.baselineMinSamples, 8)
    }

    // MARK: nút 📋 — đang gõ

    func testClipboardIgnoredWhileTyping() {
        XCTAssertEqual(press(key + 0.1, key + 0.22), .typing)
        XCTAssertEqual(press(key + 0.3, key + 0.42), .typing)
        XCTAssertEqual(press(key + 0.499, key + 0.62), .typing)
    }

    func testClipboardOpensAfterTypingWindow() {
        XCTAssertEqual(press(key + 0.5, key + 0.62), .accepted)
        XCTAssertEqual(press(key + 0.6, key + 0.75), .accepted)
        XCTAssertEqual(press(0.1, 0.25, lastKey: .some(nil)), .accepted, "chưa gõ phím nào")
    }

    func testClipboardIgnoredWhileAKeyIsDown() {
        XCTAssertEqual(down(key + 5, keyDown: true), .keyDown)
    }

    /// Bắt đầu trong cửa sổ, nhấc sau khi cửa sổ đã hết: vẫn bỏ (quyết ở lúc chạm xuống).
    func testPressBegunInsideWindowStaysIgnored() {
        XCTAssertEqual(press(key + 0.4, key + 0.7), .typing)
        XCTAssertEqual(press(key + 0.4, key + 2), .typing)
    }

    /// Có phím chạm xuống GIỮA lúc bấm (ngón kia vẫn đang gõ) ⇒ bỏ.
    func testKeyPressedDuringClipboardPressCancelsIt() {
        XCTAssertEqual(down(key + 0.6), .accepted)
        XCTAssertEqual(up(key + 0.6, key + 0.8, lastKey: key + 0.7), .typing)
    }

    // MARK: nút 📋 — chạm gọn, vùng chạm

    func testSlideOffAndSlideOnNeverOpen() {
        let d = key + 0.6
        XCTAssertEqual(up(d, d + 0.2, at: CGPoint(x: 320, y: 60), travel: 42), .outside, "nhấc dưới hàng phím")
        XCTAssertEqual(up(d, d + 0.2, at: CGPoint(x: 350, y: 18), travel: 30), .outside, "nhấc ở nút bên cạnh")
        XCTAssertEqual(up(d, d + 0.2, at: CGPoint(x: 334, y: 18), travel: 14), .slid, "trôi trong ô quá 10")
        XCTAssertEqual(up(d, d + 0.2, travel: 25), .slid, "đi ra rồi quay lại")
        XCTAssertEqual(up(d, d + 0.2, at: CGPoint(x: 326, y: 18), travel: 6), .accepted, "trôi nhẹ vẫn là bấm")
        XCTAssertEqual(down(d, at: CGPoint(x: 320, y: 60)), .outside, "bắt đầu trên phím rồi trượt lên nút")
    }

    /// Mép dưới thanh sát hàng phím không thuộc nút: vùng chạm dừng ở đáy icon + 2.
    func testLowerEdgeIsNotTheButton() {
        XCTAssertEqual(bottom, 32.5, accuracy: 0.001)
        let d = key + 0.6
        XCTAssertEqual(down(d, at: CGPoint(x: 320, y: 32)), .accepted)
        XCTAssertEqual(down(d, at: CGPoint(x: 320, y: 33)), .outside)
        XCTAssertEqual(down(d, at: CGPoint(x: 320, y: 41)), .outside)
        XCTAssertEqual(down(d, at: CGPoint(x: 320, y: 0)), .accepted, "đỉnh thanh vẫn là nút")
        XCTAssertEqual(down(d, at: CGPoint(x: 299, y: 18)), .outside)
        XCTAssertEqual(down(d, at: CGPoint(x: 340, y: 18)), .outside)
        // Icon thấp sát mép dưới ô: vùng chạm không vượt quá ô.
        XCTAssertEqual(G.clipboardBottom(zoneBottom: 30, iconCenterY: 20, iconHalfHeight: 10), 30)
    }

    /// Bảng đang mở: nút là nút đóng — cả ô, không cửa sổ đang gõ, không lọc trượt / chạm phớt.
    func testPanelOpenAlwaysCloses() {
        let low = CGPoint(x: 320, y: 40)
        XCTAssertEqual(down(key + 0.1, panelOpen: true), .accepted)
        XCTAssertEqual(down(key + 0.1, at: low, panelOpen: true, keyDown: true), .accepted)
        XCTAssertEqual(up(key + 0.1, key + 0.12, at: low, travel: 14, size: light, panelOpen: true), .accepted)
        XCTAssertEqual(up(key + 0.1, key + 0.3, at: CGPoint(x: 320, y: 60), panelOpen: true), .outside,
                       "nhấc ngoài ô thì không")
    }

    /// Trợ năng kích hoạt: không bao giờ bị lọc.
    func testAccessibilityActivationOpens() {
        XCTAssertEqual(down(key + 0.1, keyDown: true, source: .assistive), .accepted)
        XCTAssertEqual(up(key + 0.1, key + 0.11, size: 0, lastKey: key + 0.105, source: .assistive), .accepted)
    }

    // MARK: chạm phớt

    func testClipboardGraze() {
        let d = key + 0.6
        XCTAssertEqual(press(d, d + 0.02, size: light), .graze, "20 ms + nhẹ")
        XCTAssertEqual(press(d, d + 0.15, size: light), .accepted, "150 ms")
        XCTAssertEqual(press(d, d + 0.02, size: normal), .accepted, "20 ms + tiếp xúc bình thường")
        XCTAssertEqual(press(d, d + 0.02, size: 1, baseline: constant()), .graze, "20 ms, máy không báo vùng tiếp xúc")
        XCTAssertEqual(press(d, d, size: light), .accepted, "0 ms = chạm do máy bơm vào")
    }

    func testShiftGraze() {
        XCTAssertEqual(G.shift(duration: 0.02, size: light, baseline: usual()), .graze, "20 ms + nhẹ")
        XCTAssertEqual(G.shift(duration: 0.02, size: normal, baseline: usual()), .accepted, "20 ms + tiếp xúc bình thường")
        XCTAssertEqual(G.shift(duration: 0.09, size: light, baseline: usual()), .accepted, "90 ms")
        XCTAssertEqual(G.shift(duration: 0.039, size: light, baseline: usual()), .graze)
        XCTAssertEqual(G.shift(duration: 0.04, size: light, baseline: usual()), .accepted)
        XCTAssertEqual(G.shift(duration: 0.02, size: 15.3, baseline: usual()), .graze, "sát ngưỡng nhẹ (0,7 × 22 = 15,4)")
        XCTAssertEqual(G.shift(duration: 0.02, size: 15.5, baseline: usual()), .accepted)
        XCTAssertEqual(G.shift(duration: 0.02, size: light, baseline: usual(), source: .assistive), .accepted, "trợ năng")
        XCTAssertEqual(G.shift(duration: 0, size: light, baseline: usual()), .accepted, "0 ms = chạm do máy bơm vào")
    }

    /// Không có số đo vùng tiếp xúc dùng được ⇒ chỉ xét thời lượng.
    func testNoUsableContactSizeFallsBackToDuration() {
        var few = G.Contact()
        for _ in 0..<3 { few.add(20); few.add(24) }      // 6 mẫu < 8
        for b in [constant(), G.Contact(), few] {
            XCTAssertFalse(b.usable)
            XCTAssertEqual(G.shift(duration: 0.02, size: normal, baseline: b), .graze)
            XCTAssertEqual(G.shift(duration: 0.09, size: normal, baseline: b), .accepted)
        }
        XCTAssertEqual(G.shift(duration: 0.02, size: 0, baseline: usual()), .graze, "cú bấm không có số đo")
    }

    func testContactBaseline() {
        var c = G.Contact()
        XCTAssertNil(c.isLight(5))
        for i in 0..<7 { c.add(20 + Double(i % 2)) }
        XCTAssertFalse(c.usable, "7 mẫu")
        c.add(21)
        XCTAssertTrue(c.usable)
        c.add(0); c.add(-3)
        XCTAssertEqual(c.count, 8, "mẫu ≤ 0 bị bỏ")
        XCTAssertEqual(c.mean, 20.5, accuracy: 0.6)
        XCTAssertEqual(c.isLight(10), true)
        XCTAssertEqual(c.isLight(20), false)
        for _ in 0..<64 { c.add(40) }                    // thói quen đổi ⇒ trung bình trượt theo
        XCTAssertEqual(c.mean, 40, accuracy: 0.5)
        XCTAssertEqual(c.isLight(25), true)
    }

    // MARK: cổng ⇧ + ShiftHold

    /// Đè đủ lâu ⇒ bật đúng một lần; nhấc sau đó không còn gì để quyết.
    func testGateActivatesOnceWhenHeld() {
        var g = G.Gate()
        XCTAssertFalse(g.activate())
        g.begin(at: 1, size: light)
        XCTAssertTrue(g.pending)
        XCTAssertTrue(g.activate())
        XCTAssertFalse(g.pending)
        XCTAssertFalse(g.activate())
        XCTAssertEqual(g.downAt, 1)
    }

    /// Giữ ⇧, phím chữ chạm xuống 20 ms sau (lăn ngón nhanh): ⇧ bật TRƯỚC phím chữ ⇒ chữ hoa.
    func testShiftHeldWithLetterTappedMeanwhileCapitalises() {
        var g = G.Gate(), hold = ShiftHold()
        var s = ShiftHold.Shift.off
        g.begin(at: 1, size: light)
        // phím chữ chạm xuống lúc 1,020: view gọi activate() trước khi xử lý phím chữ
        if g.activate() { s = hold.down(s, now: g.downAt) }
        XCTAssertEqual(s, .once)
        XCTAssertTrue(hold.held)
        XCTAssertNil(hold.symbol("q", map: ["q": "1"], now: 1.02), "lăn ngón < 150 ms: chữ hoa, không phải ký tự phụ")
        XCTAssertEqual(hold.symbol("q", map: ["q": "1"], now: 1.3), "1", "giữ tiếp: ký tự phụ như cũ")
    }

    /// Chạm đôi ⇧ vẫn ra Caps Lock: ShiftHold nhận giờ chạm THẬT, không phải lúc cổng mở.
    func testDoubleTapStillGivesCapsLock() {
        var g = G.Gate(), hold = ShiftHold()
        var s = ShiftHold.Shift.off
        g.begin(at: 1, size: normal)                            // chạm 1: đè 80 ms ⇒ bật lúc hẹn giờ (1,040)
        if g.activate() { s = hold.down(s, now: g.downAt) }
        s = hold.up(s)
        XCTAssertEqual(s, .once)
        g.begin(at: 1.25, size: normal)                         // chạm 2: nhấc lúc 1,280 (30 ms, tiếp xúc bình thường)
        XCTAssertEqual(g.release(at: 1.28, baseline: usual()), .accepted)
        s = hold.down(s, now: g.downAt)
        XCTAssertEqual(s, .capsLock)
    }

    /// Chạm phớt không tính là một lần chạm: phớt rồi bấm thật ⇒ viết hoa một lần, không phải Caps Lock.
    func testGrazeDoesNotCountTowardsDoubleTap() {
        var g = G.Gate(), hold = ShiftHold()
        var s = ShiftHold.Shift.off
        g.begin(at: 1, size: light)
        XCTAssertEqual(g.release(at: 1.02, baseline: usual()), .graze)
        XCTAssertFalse(g.pending)
        XCTAssertEqual(s, .off, "shift nguyên")
        g.begin(at: 1.15, size: normal)
        XCTAssertEqual(g.release(at: 1.23, baseline: usual()), .accepted)
        s = hold.down(s, now: g.downAt)
        XCTAssertEqual(s, .once)
    }

    /// Vùng tiếp xúc lớn dần lúc đè: cổng giữ số lớn nhất ⇒ ngón áp xuống trọn thì không còn là "nhẹ".
    func testGateKeepsLargestContact() {
        var g = G.Gate()
        g.begin(at: 1, size: light)
        g.grow(normal); g.grow(light)
        XCTAssertEqual(g.size, normal)
        XCTAssertEqual(g.release(at: 1.02, baseline: usual()), .accepted)
        g.begin(at: 2, size: light); g.cancel()
        XCTAssertFalse(g.pending)
    }

    // MARK: các nút khác trên thanh gợi ý (☰, 😊 / Dịch, ⌄, nhân vật; Android thêm 🎤, con trỏ) — stripDown / stripUp / stripHold

    private func sDown(_ at: TimeInterval, inside: Bool = true, exit: Bool = false, lastKey: TimeInterval?? = nil,
                       keyDown: Bool = false, source: G.Source = .finger) -> G.Verdict {
        G.stripDown(inside: inside, now: at, exit: exit, lastKey: lastKey ?? key, keyDown: keyDown, source: source)
    }
    private func sUp(_ downAt: TimeInterval, _ at: TimeInterval, inside: Bool = true, travel: CGFloat = 0,
                     size: Double? = nil, exit: Bool = false, lastKey: TimeInterval?? = nil,
                     baseline: G.Contact? = nil, source: G.Source = .finger) -> G.Verdict {
        G.stripUp(downAt: downAt, inside: inside, now: at, travel: travel, size: size ?? normal, exit: exit,
                  lastKey: lastKey ?? key, baseline: baseline ?? usual(), source: source)
    }

    /// Cùng luật "đang gõ" như nút 📋: quyết ở lúc chạm xuống, cửa sổ 500 ms, không khi còn phím đè.
    func testStripButtonTypingGuard() {
        XCTAssertEqual(sDown(key + 0.1), .typing)
        XCTAssertEqual(sDown(key + 0.499), .typing)
        XCTAssertEqual(sDown(key + 0.5), .accepted)
        XCTAssertEqual(sDown(0.1, lastKey: .some(nil)), .accepted, "chưa gõ phím nào")
        XCTAssertEqual(sDown(key + 5, keyDown: true), .keyDown)
        XCTAssertEqual(sDown(key + 5, inside: false), .outside)
    }

    /// Chạm gọn, phím gõ giữa chừng, chạm phớt — như nút 📋.
    func testStripButtonCleanTapAndGraze() {
        let d = key + 0.6
        XCTAssertEqual(sUp(d, d + 0.12), .accepted)
        XCTAssertEqual(sUp(d, d + 0.12, travel: 6), .accepted, "trôi nhẹ vẫn là bấm")
        XCTAssertEqual(sUp(d, d + 0.12, travel: 14), .slid)
        XCTAssertEqual(sUp(d, d + 0.12, inside: false, travel: 30), .outside, "nhấc ngoài nút")
        XCTAssertEqual(sUp(d, d + 0.2, lastKey: key + 0.7), .typing, "có phím chạm xuống giữa lúc bấm")
        XCTAssertEqual(sUp(d, d + 0.02, size: light), .graze)
        XCTAssertEqual(sUp(d, d + 0.02, size: normal), .accepted, "ngắn nhưng tiếp xúc bình thường")
        XCTAssertEqual(sUp(d, d + 0.15, size: light), .accepted, "150 ms")
        XCTAssertEqual(sUp(d, d + 0.02, size: normal, baseline: constant()), .graze, "không có số đo ⇒ chỉ thời lượng")
        XCTAssertEqual(sUp(d, d + 0.09, size: 0, baseline: G.Contact()), .accepted)
    }

    /// Nút đang là LỐI RA của thứ đang mở (đóng bảng): không luật nào — trừ nhấc ngoài nút.
    func testStripButtonExitIsNeverFiltered() {
        XCTAssertEqual(sDown(key + 0.1, exit: true), .accepted)
        XCTAssertEqual(sDown(key + 0.1, exit: true, keyDown: true), .accepted)
        XCTAssertEqual(sUp(key + 0.1, key + 0.12, travel: 14, size: light, exit: true), .accepted)
        XCTAssertEqual(sUp(key + 0.1, key + 0.3, exit: true, lastKey: key + 0.2), .accepted)
        XCTAssertEqual(sUp(key + 0.1, key + 0.3, inside: false, exit: true), .outside)
        XCTAssertEqual(G.stripHold(downAt: key + 0.1, exit: true, lastKey: key + 0.2), .accepted)
    }

    /// Trợ năng / chạm không phải ngón tay: không bao giờ bị lọc.
    func testStripButtonAssistiveIsNeverFiltered() {
        XCTAssertEqual(sDown(key + 0.1, keyDown: true, source: .assistive), .accepted)
        XCTAssertEqual(sUp(key + 0.1, key + 0.11, travel: 14, size: light, lastKey: key + 0.105, source: .assistive),
                       .accepted)
        XCTAssertEqual(G.stripHold(downAt: key + 0.1, exit: false, lastKey: key + 0.2, source: .assistive), .accepted)
    }

    /// Giữ lâu (☰ = một tay, Dịch = chọn ngôn ngữ, 😊 / con trỏ trên Android): cú chạm phải qua luật "đang gõ" lúc
    /// chạm xuống; có phím gõ trong lúc giữ ⇒ bỏ. Chạm phớt không liên quan.
    func testStripButtonHold() {
        XCTAssertEqual(sDown(key + 0.2), .typing, "bắt đầu lúc đang gõ: giữ lâu cũng không có")
        let d = key + 0.6
        XCTAssertEqual(sDown(d), .accepted)
        XCTAssertEqual(G.stripHold(downAt: d, exit: false, lastKey: key), .accepted)
        XCTAssertEqual(G.stripHold(downAt: d, exit: false, lastKey: nil), .accepted)
        XCTAssertEqual(G.stripHold(downAt: d, exit: false, lastKey: d + 0.2), .typing, "phím gõ trong lúc giữ")
        XCTAssertEqual(G.stripHold(downAt: d, exit: false, lastKey: d), .typing)
    }

    /// Nút 📋 = nút thanh gợi ý với vùng chạm thu lại: hai đường cho cùng kết quả.
    func testClipboardIsAStripButton() {
        for at in [key + 0.1, key + 0.6] {
            XCTAssertEqual(down(at), sDown(at))
            XCTAssertEqual(up(at, at + 0.02, size: light), sUp(at, at + 0.02, size: light))
            XCTAssertEqual(up(at, at + 0.2, travel: 14), sUp(at, at + 0.2, travel: 14))
        }
        XCTAssertEqual(down(key + 0.6, at: CGPoint(x: 320, y: 40)), sDown(key + 0.6, inside: false))
        XCTAssertEqual(down(key + 0.1, panelOpen: true), sDown(key + 0.1, exit: true))
    }

    // MARK: log Debug mode

    func testLogLineHasNoTypedText() {
        XCTAssertEqual(G.logLine(target: "shift", duration: 0.02, size: 10, baseline: usual(), sinceKey: 0.18, verdict: .graze),
                       "press shift dur=20ms size=10.0 base=22.0 since=180ms ignored:graze")
        XCTAssertEqual(G.logLine(target: "clip", duration: nil, size: 0, baseline: G.Contact(), sinceKey: nil, verdict: .typing),
                       "press clip dur=- size=- base=- since=- ignored:typing")
        XCTAssertEqual(G.logLine(target: "clip", duration: 0.15, size: 1, baseline: constant(), sinceKey: 0.9, verdict: .accepted),
                       "press clip dur=150ms size=1.0 base=- since=900ms accepted")
        XCTAssertEqual(G.logLine(target: "dismiss", duration: 0.12, size: 21.5, baseline: usual(), sinceKey: 0.2, verdict: .typing),
                       "press dismiss dur=120ms size=21.5 base=22.0 since=200ms ignored:typing")
    }

    // MARK: đường thật — KeyboardView + controller

    /// Bàn phím có nút 📋 (Lịch sử clipboard bật + Toàn quyền), đồng hồ phím do test giữ.
    @MainActor private func withRig(_ body: (KeyboardBenchTests.Rig, KeyboardView) -> Void) {
        let savedDefaults = UserDefaultsProvider.shared, savedClock = KeyboardView.pressClock
        defer { UserDefaultsProvider.shared = savedDefaults; KeyboardView.pressClock = savedClock }
        if let u = ClipboardHistory.defaultFileURL { try? FileManager.default.removeItem(at: u) }
        let d = KeyboardBenchTests.makeDefaults("PRESSGUARD")
        d.set(true, forKey: ClipboardFeature.historyKey)
        UserDefaultsProvider.shared = d
        let rig = KeyboardBenchTests.Rig()
        defer {
            rig.close()
            d.set(false, forKey: ClipboardFeature.historyKey)
            if let u = ClipboardHistory.defaultFileURL { try? FileManager.default.removeItem(at: u) }
        }
        rig.vc.debugPasteboard = EmptyPasteboard()
        rig.vc.debugFullAccess = true
        rig.vc.debugViewDidAppear()
        rig.vc.view.layoutIfNeeded()
        let kb = rig.vc.debugKeyboard
        _ = kb.hitTest(.zero, with: nil)             // ảnh lưới phím lúc khởi động ⇒ phím thật
        rig.vc.view.layoutIfNeeded()
        Self.clock = 1_000
        KeyboardView.pressClock = { Self.clock }
        body(rig, kb)
    }
    nonisolated(unsafe) private static var clock: TimeInterval = 0

    /// Gõ một phím chữ lúc `t` (chạm xuống, nhấc sau 60 ms) qua router thật.
    @MainActor private func tap(_ s: String, on kb: KeyboardView, at t: TimeInterval) {
        guard let f = kb.debugLetterFrame(s) else { return XCTFail("không có phím \(s)") }
        Self.clock = t
        kb.benchTap(at: CGPoint(x: f.midX, y: f.midY), time: t)
    }

    /// Gõ xong bấm 📋 ngay ⇒ không mở; chờ quá cửa sổ ⇒ mở; bấm lần nữa (kể cả ngay sau một phím) ⇒ đóng.
    @MainActor func testClipboardButtonEndToEnd() {
        withRig { rig, kb in
            XCTAssertTrue(rig.vc.debugClipboardButtonVisible)
            guard let z = kb.debugClipboardZone else { return XCTFail("nút 📋 không hiện") }
            print("PressGuard clip zone frame=\(z.frame) target bottom=\(z.bottom)")
            XCTAssertLessThanOrEqual(z.bottom, z.frame.maxY)
            XCTAssertGreaterThan(z.bottom, z.frame.midY, "vùng chạm vẫn trùm icon")
            let p = CGPoint(x: z.frame.midX, y: (z.frame.minY + z.bottom) / 2)
            let t0: TimeInterval = 1_000

            tap("o", on: kb, at: t0)
            XCTAssertFalse(kb.debugClipboardPress(down: p, at: t0 + 0.1, at: t0 + 0.22, size: 22), "100 ms sau phím")
            XCTAssertEqual(kb.debugLastClipVerdict, .typing)
            XCTAssertFalse(kb.debugClipboardPress(down: p, at: t0 + 0.3, at: t0 + 0.42, size: 22), "300 ms sau phím")
            XCTAssertFalse(kb.debugClipboardPress(down: p, at: t0 + 0.4, at: t0 + 0.9, size: 22), "bắt đầu trong cửa sổ")
            XCTAssertFalse(rig.vc.debugClipboardPanelOpen)

            // Phím còn đè (ngón kia chưa nhấc) dù đã lâu sau phím trước.
            let token = NSObject(), id = ObjectIdentifier(token)
            if let f = kb.debugLetterFrame("a") {
                Self.clock = t0 + 5
                kb.debugRouteDown(id, at: CGPoint(x: f.midX, y: f.midY), time: t0 + 5)
                XCTAssertFalse(kb.debugClipboardPress(down: p, at: t0 + 9, at: t0 + 9.2, size: 22))
                XCTAssertEqual(kb.debugLastClipVerdict, .keyDown)
                Self.clock = t0 + 10
                kb.debugRouteUp(id, at: CGPoint(x: f.midX, y: f.midY), time: t0 + 10)
            }
            withExtendedLifetime(token) {}
            let t1 = t0 + 10

            // Trượt từ nút xuống hàng phím / trôi xa: không mở.
            XCTAssertFalse(kb.debugClipboardPress(down: p, at: t1 + 0.6, up: CGPoint(x: p.x, y: z.frame.maxY + 30),
                                                  at: t1 + 0.8, size: 22))
            XCTAssertEqual(kb.debugLastClipVerdict, .outside)
            XCTAssertFalse(kb.debugClipboardPress(down: p, at: t1 + 0.6, up: CGPoint(x: p.x + 14, y: p.y),
                                                  at: t1 + 0.8, size: 22))
            XCTAssertEqual(kb.debugLastClipVerdict, .slid)
            // Mép dưới ô (sát hàng phím), nếu icon không chạm tới đó: không phải nút.
            if z.bottom < z.frame.maxY - 0.5 {
                XCTAssertFalse(kb.debugClipboardPress(down: CGPoint(x: p.x, y: (z.bottom + z.frame.maxY) / 2),
                                                      at: t1 + 0.6, at: t1 + 0.8, size: 22))
                XCTAssertEqual(kb.debugLastClipVerdict, .outside)
            }
            XCTAssertFalse(rig.vc.debugClipboardPanelOpen)

            // 600 ms sau phím cuối, chạm gọn 120 ms ⇒ mở.
            XCTAssertTrue(kb.debugClipboardPress(down: p, at: t1 + 0.6, at: t1 + 0.72, size: 22))
            XCTAssertTrue(rig.vc.debugClipboardPanelOpen)
            // Đang mở: chạm thường là đóng — không cửa sổ đang gõ, cả ô (kể cả mép dưới), chạm rất ngắn cũng được.
            Self.clock = t1 + 0.75
            XCTAssertTrue(kb.debugClipboardPress(down: CGPoint(x: p.x, y: z.frame.maxY - 1), at: t1 + 0.8,
                                                 at: t1 + 0.82))
            XCTAssertFalse(rig.vc.debugClipboardPanelOpen)
        }
    }

    /// Chạm phớt nút 📋 (20 ms, nhẹ) ngoài cửa sổ đang gõ ⇒ không mở; VoiceOver kích hoạt ⇒ mở dù vừa gõ.
    @MainActor func testClipboardGrazeAndAccessibilityEndToEnd() {
        withRig { rig, kb in
            guard let z = kb.debugClipboardZone else { return XCTFail("nút 📋 không hiện") }
            let p = CGPoint(x: z.frame.midX, y: (z.frame.minY + z.bottom) / 2)
            let t0: TimeInterval = 1_000
            kb.debugAddContactSamples([20, 24, 20, 24, 20, 24, 20, 24, 20, 24, 20, 24])
            tap("o", on: kb, at: t0)
            XCTAssertFalse(kb.debugClipboardPress(down: p, at: t0 + 2, at: t0 + 2.02, size: 10))
            XCTAssertEqual(kb.debugLastClipVerdict, .graze)
            XCTAssertFalse(rig.vc.debugClipboardPanelOpen)
            XCTAssertTrue(kb.debugClipboardPress(down: p, at: t0 + 3, at: t0 + 3.15, size: 10), "150 ms")
            XCTAssertTrue(rig.vc.debugClipboardPanelOpen)
            XCTAssertTrue(kb.debugClipboardPress(down: p, at: t0 + 4, at: t0 + 4.1, size: 22))
            XCTAssertFalse(rig.vc.debugClipboardPanelOpen)

            tap("p", on: kb, at: t0 + 5)
            XCTAssertFalse(kb.debugClipboardPress(down: p, at: t0 + 5.1, at: t0 + 5.2, size: 22))
            XCTAssertTrue(kb.debugClipboardAccessibilityActivate())
            XCTAssertTrue(rig.vc.debugClipboardPanelOpen, "trợ năng không bị cửa sổ đang gõ chặn")
            XCTAssertTrue(kb.debugClipboardAccessibilityActivate())
            XCTAssertFalse(rig.vc.debugClipboardPanelOpen)
        }
    }

    /// ⇧ qua cổng: chạm phớt không đổi gì; bấm thật đổi; giữ ⇧ + phím chữ ra chữ hoa; chạm đôi ra Caps Lock.
    @MainActor func testShiftGateEndToEnd() {
        withRig { rig, kb in
            let t0: TimeInterval = 1_000
            kb.debugAddContactSamples([20, 24, 20, 24, 20, 24, 20, 24, 20, 24, 20, 24])
            tap("x", on: kb, at: t0)                         // chữ đầu câu ⇒ shift một-lần đã nhả
            XCTAssertEqual(kb.suggestionShift, .off)
            XCTAssertTrue(kb.debugShiftGateInfo.contains("registered=true owner=true"), kb.debugShiftGateInfo)

            // Chạm phớt: 20 ms + nhẹ ⇒ shift nguyên, không tính là một phím đã gõ.
            let keyBefore = kb.lastKeyActivity
            Self.clock = t0 + 1
            kb.debugShiftPressBegan(at: t0 + 1, size: 10)
            XCTAssertEqual(kb.suggestionShift, .off, "chưa bật khi còn chờ")
            kb.debugShiftPressEnded(at: t0 + 1.02, size: 10)
            XCTAssertEqual(kb.suggestionShift, .off)
            XCTAssertEqual(kb.lastKeyActivity, keyBefore)

            // 20 ms nhưng tiếp xúc bình thường ⇒ nhận (bật lúc nhấc).
            kb.debugShiftPressBegan(at: t0 + 2, size: 22)
            let pendingInfo = kb.debugShiftGateInfo
            XCTAssertTrue(pendingInfo.contains("pending=true"), pendingInfo)
            kb.debugShiftPressEnded(at: t0 + 2.02, size: 22)
            XCTAssertEqual(kb.suggestionShift, .once, "\(pendingInfo) → \(kb.debugShiftGateInfo)")
            // 90 ms, nhẹ ⇒ nhận: hết giờ chờ (40 ms) là bật, nhấc không đổi thêm.
            kb.debugShiftPressBegan(at: t0 + 4, size: 10)
            kb.debugShiftPressHeld()
            XCTAssertEqual(kb.suggestionShift, .off, "bật ngay khi đè đủ lâu (lần chạm thứ hai, chậm ⇒ tắt)")
            kb.debugShiftPressEnded(at: t0 + 4.09, size: 10)
            XCTAssertEqual(kb.suggestionShift, .off)

            // Giữ ⇧ rồi chạm phím chữ 20 ms sau (lăn ngón): ⇧ bật TRƯỚC phím chữ ⇒ chữ hoa.
            kb.debugShiftPressBegan(at: t0 + 6, size: 10)
            XCTAssertEqual(kb.suggestionShift, .off)
            tap("q", on: kb, at: t0 + 6.02)
            XCTAssertTrue(rig.proxy.text.hasSuffix("Q"), "\(rig.proxy.text)")
            kb.debugShiftPressEnded(at: t0 + 6.2, size: 22)
            XCTAssertEqual(kb.suggestionShift, .off, "một-lần đã nhả sau chữ hoa")

            // Chạm đôi ⇒ Caps Lock (giờ chạm thật của hai lần cách nhau 200 ms).
            kb.debugShiftPressBegan(at: t0 + 8, size: 22)
            kb.debugShiftPressHeld()
            kb.debugShiftPressEnded(at: t0 + 8.08, size: 22)
            XCTAssertEqual(kb.suggestionShift, .once)
            kb.debugShiftPressBegan(at: t0 + 8.2, size: 22)
            kb.debugShiftPressEnded(at: t0 + 8.23, size: 22)
            XCTAssertEqual(kb.suggestionShift, .capsLock)

            // Chạm phớt rồi bấm thật: không thành chạm đôi.
            kb.debugShiftPressBegan(at: t0 + 10, size: 22)
            kb.debugShiftPressHeld()
            kb.debugShiftPressEnded(at: t0 + 10.1, size: 22)
            XCTAssertEqual(kb.suggestionShift, .off, "tắt Caps Lock")
            kb.debugShiftPressBegan(at: t0 + 12, size: 10)
            kb.debugShiftPressEnded(at: t0 + 12.02, size: 10)          // phớt
            kb.debugShiftPressBegan(at: t0 + 12.15, size: 22)
            kb.debugShiftPressEnded(at: t0 + 12.25, size: 22)
            XCTAssertEqual(kb.suggestionShift, .once, "không phải Caps Lock")
        }
    }

    // MARK: các nút khác trên thanh gợi ý — ☰, 😊, ⌄, nhân vật

    /// Bàn phím (không controller) có đủ các nút thanh gợi ý được lọc ngoài 📋: ☰, 😊 ("Nút emoji" = Thanh trên),
    /// ⌄ ("Nút ẩn bàn phím"), nhân vật (Mèo — miễn phí). Đồng hồ phím do test giữ.
    @MainActor private func withStripKeyboard(_ body: (KeyboardView) throws -> Void) rethrows {
        let suite = "PressGuardStripTests"
        let d = UserDefaults(suiteName: suite)!
        d.removePersistentDomain(forName: suite)
        d.set("cat", forKey: BuddyCharacter.key)
        d.set("top", forKey: EmojiKeyPlacement.key)
        d.set(false, forKey: KeyboardView.keyPreviewKey)
        let savedDefaults = UserDefaultsProvider.shared, savedClock = KeyboardView.pressClock
        UserDefaultsProvider.shared = d
        defer {
            UserDefaultsProvider.shared = savedDefaults
            KeyboardView.pressClock = savedClock
            d.removePersistentDomain(forName: suite)
        }
        let win = UIWindow(frame: CGRect(x: 0, y: 0, width: 390, height: 300))
        win.isHidden = false
        let kb = KeyboardView(needsGlobe: false, inputController: nil) { _ in }
        kb.frame = win.bounds
        win.addSubview(kb)
        kb.applyAppearance(.light, style: .light)
        kb.emojiKeyPlacement = .top
        kb.setSuggestionsEnabled(true)
        kb.dismissButtonEnabled = true
        kb.layoutIfNeeded()
        _ = kb.hitTest(.zero, with: nil)             // ảnh lưới phím lúc khởi động ⇒ phím thật
        kb.layoutIfNeeded()
        Self.clock = 1_000
        KeyboardView.pressClock = { Self.clock }
        kb.debugAddContactSamples([20, 24, 20, 24, 20, 24, 20, 24, 20, 24, 20, 24])
        try body(kb)
        win.isHidden = true
        kb.tearDown()
    }

    /// Các ca bị bỏ chung cho mọi nút: đang gõ, bắt đầu trong cửa sổ, trượt, chạm phớt, phím gõ giữa lúc bấm.
    /// Trả về mốc giờ sau ca cuối (đã cách phím gần nhất hơn 500 ms).
    @MainActor private func assertIgnoredPresses(_ w: KeyboardView.DebugStripButton, _ name: String, on kb: KeyboardView,
                                                 from t: TimeInterval, fired: () -> [String]) throws -> TimeInterval {
        let f = try XCTUnwrap(kb.debugStripControl(w)?.frame, "nút \(name) không hiện")
        let mid = CGPoint(x: f.midX, y: f.midY)
        tap("o", on: kb, at: t)
        XCTAssertFalse(kb.debugStripPress(w, at: t + 0.1, at: t + 0.22, size: 22), "\(name): 100 ms sau phím")
        XCTAssertEqual(kb.debugLastClipVerdict, .typing, name)
        XCTAssertFalse(kb.debugStripPress(w, at: t + 0.4, at: t + 1.0, size: 22), "\(name): bắt đầu trong cửa sổ")
        XCTAssertEqual(kb.debugLastClipVerdict, .typing, name)
        // Trôi 14 pt rồi quay lại chỗ cũ mới nhấc: vẫn trong nút, nhưng không còn là chạm gọn.
        XCTAssertFalse(kb.debugStripPress(w, at: t + 2, via: CGPoint(x: mid.x, y: mid.y - 14), at: t + 2.2, size: 22))
        XCTAssertEqual(kb.debugLastClipVerdict, .slid, name)
        XCTAssertFalse(kb.debugStripPress(w, at: t + 3, at: t + 3.02, size: 10), "\(name): chạm phớt")
        XCTAssertEqual(kb.debugLastClipVerdict, .graze, name)
        XCTAssertTrue(kb.debugStripPressBegan(w, at: t + 4, size: 22), name)
        tap("p", on: kb, at: t + 4.1)                 // phím gõ giữa lúc bấm nút
        XCTAssertFalse(kb.debugStripPressEnded(w, at: t + 4.3, size: 22), name)
        XCTAssertEqual(kb.debugLastClipVerdict, .typing, name)
        XCTAssertEqual(fired(), [], "\(name): các cú bấm trên đều bị bỏ")
        return t + 5
    }

    /// ⌄ và nhân vật: bấm gọn mới ẩn bàn phím / cù; đang gõ, trượt, chạm phớt thì không.
    @MainActor func testDismissAndBuddyButtonsEndToEnd() throws {
        try withStripKeyboard { kb in
            for (w, name) in [(KeyboardView.DebugStripButton.dismiss, "dismiss"), (.buddy, "buddy")] {
                var fired: [String] = []
                let c = try XCTUnwrap(kb.debugStripControl(w), "nút \(name) không hiện")
                c.addAction(UIAction { _ in fired.append(name) }, for: .touchUpInside)
                let t = try assertIgnoredPresses(w, name, on: kb, from: Self.clock + 10) { fired }
                XCTAssertTrue(kb.debugStripPress(w, at: t, at: t + 0.12, size: 22), name)
                XCTAssertTrue(kb.debugStripPress(w, at: t + 1, at: t + 1.02, size: 22), "\(name): 20 ms, tiếp xúc bình thường")
                XCTAssertEqual(fired, [name, name])
                Self.clock = t + 2
            }
        }
    }

    /// ☰: bấm gọn mở bảng mẫu câu; bảng đang mở thì nút là nút đóng (không lọc); giữ lâu (một tay) theo luật đang gõ.
    @MainActor func testMenuButtonEndToEnd() throws {
        try XCTSkipIf(UIDevice.current.userInterfaceIdiom == .pad, "iPad không có chế độ một tay")
        try withStripKeyboard { kb in
            var fired: [String] = []
            try XCTUnwrap(kb.debugStripControl(.menu)).addAction(UIAction { _ in fired.append("menu") }, for: .touchUpInside)
            var t = try assertIgnoredPresses(.menu, "menu", on: kb, from: 1_010) { fired }
            XCTAssertEqual(kb.debugPlaneName, "letters")

            XCTAssertTrue(kb.debugStripPress(.menu, at: t, at: t + 0.12, size: 22))
            kb.layoutIfNeeded()
            XCTAssertEqual(kb.debugPlaneName, "templates")
            // Bảng đang mở: nút là nút đóng — chạm rất ngắn và nhẹ cũng đóng.
            XCTAssertTrue(kb.debugStripPress(.menu, at: t + 1, at: t + 1.02, size: 10))
            kb.layoutIfNeeded()
            XCTAssertEqual(kb.debugPlaneName, "letters")
            XCTAssertEqual(fired, ["menu", "menu"])
            _ = kb.hitTest(CGPoint(x: kb.bounds.midX, y: kb.bounds.maxY - 4), with: nil)   // lưới phím dựng lại ⇒ phím thật
            kb.layoutIfNeeded()

            // Giữ lâu = một tay. Bắt đầu lúc đang gõ: cú chạm không tới nút.
            t += 10
            tap("o", on: kb, at: t)
            XCTAssertFalse(kb.debugStripPressBegan(.menu, at: t + 0.2, size: 22))
            XCTAssertEqual(kb.oneHand, .off)
            // Có phím gõ trong lúc giữ ⇒ bỏ.
            XCTAssertTrue(kb.debugStripPressBegan(.menu, at: t + 2, size: 22))
            tap("p", on: kb, at: t + 2.1)
            kb.debugStripHoldFired(.menu)
            XCTAssertEqual(kb.debugLastClipVerdict, .typing)
            XCTAssertEqual(kb.oneHand, .off)
            // Giữ có chủ đích ⇒ bật một tay.
            XCTAssertTrue(kb.debugStripPressBegan(.menu, at: t + 4, size: 22))
            Self.clock = t + 4.5
            kb.debugStripHoldFired(.menu)
            XCTAssertEqual(kb.debugLastClipVerdict, .accepted)
            XCTAssertNotEqual(kb.oneHand, .off)
            XCTAssertEqual(fired, ["menu", "menu"], "giữ lâu không thành chạm")
        }
    }

    /// 😊 trên thanh: bấm gọn mới sang bàn emoji.
    @MainActor func testEmojiButtonEndToEnd() throws {
        try XCTSkipIf(UIDevice.current.userInterfaceIdiom == .pad, "iPad giữ 😊 ở hàng đáy")
        try withStripKeyboard { kb in
            var fired: [String] = []
            try XCTUnwrap(kb.debugStripControl(.emoji)).addAction(UIAction { _ in fired.append("emoji") }, for: .touchUpInside)
            let t = try assertIgnoredPresses(.emoji, "emoji", on: kb, from: 1_010) { fired }
            XCTAssertEqual(kb.debugPlaneName, "letters")
            XCTAssertTrue(kb.debugStripPress(.emoji, at: t, at: t + 0.12, size: 22))
            XCTAssertEqual(kb.debugPlaneName, "emoji")
            XCTAssertEqual(fired, ["emoji"])
        }
    }

    /// Ô gợi ý KHÔNG lọc: bấm gợi ý ngay sau khi gõ (trong cửa sổ 500 ms) vẫn tới ô và vẫn chèn.
    @MainActor func testSuggestionTapRightAfterTypingIsStillAccepted() throws {
        try withStripKeyboard { kb in
            var tapped: [String] = []
            kb.onSuggestion = { tapped.append($0) }
            tap("o", on: kb, at: 1_010)
            kb.showSuggestions(.init(nextWords: ["một", "hai", "ba"]))
            kb.layoutIfNeeded()
            let i = try XCTUnwrap(kb.debugSlotPayloads().firstIndex { $0 != nil })
            let slot = kb.debugSlotControl(i)
            Self.clock = 1_010.1                       // 100 ms sau phím
            let hit = kb.hitTest(kb.convert(CGPoint(x: slot.bounds.midX, y: slot.bounds.midY), from: slot), with: nil)
            XCTAssertTrue(hit === slot || hit?.isDescendant(of: slot) == true, "\(String(describing: hit))")
            slot.sendActions(for: .touchDown)
            slot.sendActions(for: .touchUpInside)
            XCTAssertEqual(tapped.count, 1, "\(tapped)")
        }
    }
}
