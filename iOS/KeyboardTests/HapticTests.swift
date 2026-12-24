import XCTest

/// Rung phím (28/09/2026): UIImpactFeedbackGenerator im lặng trong extension iOS 27 ⇒
/// Core Haptics với độ mạnh theo thanh trượt 10…100 %. 29/10: mặc định 30 (trước 45), lỗi
/// Core Haptics không còn khoá vĩnh viễn về 1519 cố định, dự phòng theo độ mạnh.
final class HapticTests: XCTestCase {
    func testPercentMapsAndClamps() {
        XCTAssertEqual(KeyHaptics.intensity(forPercent: 45), 0.45, accuracy: 1e-6)
        XCTAssertEqual(KeyHaptics.intensity(forPercent: 0), 0.10, accuracy: 1e-6)
        XCTAssertEqual(KeyHaptics.intensity(forPercent: 250), 1.0, accuracy: 1e-6)
    }

    /// Tester 29/10 "mặc định quá mạnh": key vắng ⇒ 30; ai đã lưu (kể cả 45 cũ) giữ nguyên.
    func testSettingDefaultAndLoadClamp() {
        XCTAssertEqual(KeyHaptics.defaultPercent, 30)
        XCTAssertEqual(KeyboardSettings().hapticStrength, 30)
        let d = UserDefaults(suiteName: "vt-haptic-test")!
        d.removePersistentDomain(forName: "vt-haptic-test")
        let saved = UserDefaultsProvider.shared
        UserDefaultsProvider.shared = d
        defer { UserDefaultsProvider.shared = saved; d.removePersistentDomain(forName: "vt-haptic-test") }
        XCTAssertEqual(KeyboardSettings.load().hapticStrength, 30)
        d.set(45, forKey: "hapticStrength")
        XCTAssertEqual(KeyboardSettings.load().hapticStrength, 45)
        d.set(500, forKey: "hapticStrength")
        XCTAssertEqual(KeyboardSettings.load().hapticStrength, 100)
    }

    /// Hồi quy: MỘT lỗi Core Haptics từng khoá `broken` vĩnh viễn ⇒ thanh trượt vô tác dụng.
    func testBackoffRetriesAfterFailureInsteadOfLatching() {
        var b = HapticBackoff()
        XCTAssertTrue(b.canTry(now: 0))
        b.failed(now: 10)
        XCTAssertFalse(b.canTry(now: 10.2))
        XCTAssertTrue(b.canTry(now: 10.5))            // thử lại sau 0.5 s
        b.failed(now: 10.5)
        XCTAssertFalse(b.canTry(now: 11.4))
        XCTAssertTrue(b.canTry(now: 11.5))            // 1 s
        for i in 0..<20 { b.failed(now: Double(100 + i)) }
        XCTAssertTrue(b.canTry(now: 119 + HapticBackoff.maxDelay))   // trần 30 s, không bao giờ "mãi mãi"
        b.succeeded()
        XCTAssertEqual(b.failures, 0)
        XCTAssertTrue(b.canTry(now: 0))
    }

    func testResetFailuresAllowsImmediateRetry() {
        let h = KeyHaptics()
        h.resetFailures()
        XCTAssertTrue(h.backoff.canTry(now: 0))
    }

    /// Dự phòng không còn cố định 1519: theo thanh trượt, đơn điệu.
    func testFallbackFollowsStrength() {
        XCTAssertEqual(KeyHaptics.fallbackSoundID(forPercent: 10), 1519)
        XCTAssertEqual(KeyHaptics.fallbackSoundID(forPercent: KeyHaptics.defaultPercent), 1519)
        XCTAssertEqual(KeyHaptics.fallbackSoundID(forPercent: 65), 1519)
        XCTAssertEqual(KeyHaptics.fallbackSoundID(forPercent: 70), 1520)
        XCTAssertEqual(KeyHaptics.fallbackSoundID(forPercent: 100), 1520)
    }

    func testStrengthChangesIntensityAndSharpness() {
        let h = KeyHaptics()
        XCTAssertEqual(h.percent, KeyHaptics.defaultPercent)
        h.setStrength(10); let lo = (h.intensity, h.sharpness)
        h.setStrength(100); let hi = (h.intensity, h.sharpness)
        XCTAssertLessThan(lo.0, hi.0); XCTAssertLessThan(lo.1, hi.1)
        h.setStrength(500); XCTAssertEqual(h.percent, 100)
        let s = (10...100).map { KeyHaptics.sharpness(forPercent: $0) }
        XCTAssertTrue(zip(s, s.dropFirst()).allSatisfy { $0 < $1 })
    }

    // MARK: dựng sẵn engine (prepare) — engine giả, simulator không có phần cứng rung

    final class FakeEngine: HapticEngineLike {
        let log: Log
        init(log: Log) { self.log = log }
        var handler: (() -> Void)?
        var failNextPlayerStart = false
        func start() throws {
            if log.failStarts > 0 { log.failStarts -= 1; throw NSError(domain: "fake", code: 1) }
            log.starts += 1
            log.startThreadsMain.append(Thread.isMainThread)
        }
        func makeTransientPlayer(intensity: Float, sharpness: Float) throws -> HapticPlayerLike {
            log.players.append(intensity)
            return FakePlayer(engine: self)
        }
        func setInvalidationHandler(_ handler: @escaping () -> Void) { self.handler = handler }
    }
    struct FakePlayer: HapticPlayerLike {
        let engine: FakeEngine
        func start() throws {
            if engine.failNextPlayerStart { engine.failNextPlayerStart = false; throw NSError(domain: "fake", code: 2) }
            engine.log.pulses += 1
        }
    }
    /// Sổ ghi dùng chung (luồng dựng sẵn + main; test chờ luồng dựng xong rồi mới đọc).
    final class Log: @unchecked Sendable {
        var engines: [FakeEngine] = []
        var starts = 0, pulses = 0, failStarts = 0
        var players: [Float] = []
        var startThreadsMain: [Bool] = []
    }

    private func make(supported: Bool = true) -> (KeyHaptics, Log, DispatchQueue) {
        let log = Log()
        let q = DispatchQueue(label: "vt-haptic-test-warm")
        let h = KeyHaptics(backend: HapticBackend(supportsHaptics: { supported }, makeEngine: {
            let e = FakeEngine(log: log)
            log.engines.append(e)
            return e
        }), warmQueue: q)
        h.clock = { 0 }
        return (h, log, q)
    }

    /// Chờ luồng dựng sẵn xong rồi cho main chạy khối giao kết quả.
    private func settle(_ q: DispatchQueue) {
        q.sync {}
        RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.05))
    }

    /// Đo: phím đầu sau khi làm ấm KHÔNG dựng / start engine nữa, và việc dựng không chạy trên main.
    func testPrepareBuildsOffMainSoFirstKeyDoesNot() {
        let (h, log, q) = make()
        h.prepare()
        XCTAssertTrue(h.warming)
        settle(q)
        XCTAssertFalse(h.warming)
        XCTAssertEqual(log.engines.count, 1)
        XCTAssertEqual(log.startThreadsMain, [false], "engine start ở luồng nền, không phải main")
        XCTAssertEqual(h.engineStarts, 1)
        XCTAssertTrue(h.play())
        XCTAssertTrue(h.play())
        XCTAssertEqual(h.enginesBuiltOnKeyPath, 0, "phím đầu dùng engine đã dựng sẵn")
        XCTAssertEqual(log.engines.count, 1)
        XCTAssertEqual(h.engineStarts, 1, "không start lại mỗi phím")
        XCTAssertEqual(log.players.count, 1, "pattern player dựng sẵn dùng lại")
        XCTAssertEqual(log.pulses, 2)
        h.prepare()                       // đã có engine ⇒ không làm gì
        settle(q)
        XCTAssertEqual(log.engines.count, 1)
    }

    /// Không làm ấm (đường cũ): phím đầu tự dựng — vẫn rung, như trước.
    func testWithoutPrepareFirstKeyBuildsAsBefore() {
        let (h, log, _) = make()
        XCTAssertTrue(h.play())
        XCTAssertEqual(h.enginesBuiltOnKeyPath, 1)
        XCTAssertEqual(log.startThreadsMain, [true])
        XCTAssertEqual(log.pulses, 1)
    }

    /// Phím tới TRƯỚC khi dựng sẵn xong: rung ngay bằng engine tự dựng; bản dựng sẵn về sau bị bỏ.
    func testKeyBeforeWarmFinishesStillPulsesAndLateWarmIsDropped() {
        let (h, log, q) = make()
        q.suspend()
        h.prepare()
        XCTAssertTrue(h.play(), "không chờ luồng nền")
        XCTAssertEqual(h.enginesBuiltOnKeyPath, 1)
        XCTAssertEqual(log.pulses, 1)
        q.resume()
        settle(q)
        XCTAssertEqual(log.engines.count, 2, "bản dựng sẵn vẫn dựng xong ở nền…")
        XCTAssertNil(log.engines[1].handler, "…nhưng không được gắn (engine của phím giữ nguyên)")
        XCTAssertTrue(h.play())
        XCTAssertEqual(log.players.count, 2, "một player của phím + một của bản dựng sẵn bị bỏ; không dựng thêm")
        XCTAssertEqual(log.pulses, 2)
    }

    /// Đổi độ mạnh trong lúc dựng sẵn: giữ engine, player dựng lại theo độ mạnh MỚI.
    func testStrengthChangedDuringWarmRebuildsPlayer() {
        let (h, log, q) = make()
        h.setStrength(20)
        q.suspend()
        h.prepare()
        h.setStrength(80)
        q.resume()
        settle(q)
        XCTAssertTrue(h.play())
        XCTAssertEqual(h.enginesBuiltOnKeyPath, 0)
        XCTAssertEqual(log.players.map { Int(($0 * 100).rounded()) }, [20, 80], "nhịp rung dùng độ mạnh mới")
    }

    /// Dựng sẵn lỗi KHÔNG làm phím đầu rơi về system sound: backoff không bị tính.
    func testPrepareFailureDoesNotArmBackoff() {
        let (h, log, q) = make()
        log.failStarts = 1
        h.prepare()
        settle(q)
        XCTAssertFalse(h.warming)
        XCTAssertEqual(h.backoff.failures, 0)
        XCTAssertTrue(h.play(), "phím đầu vẫn thử Core Haptics ngay")
        XCTAssertEqual(h.enginesBuiltOnKeyPath, 1)
    }

    /// Máy không rung / đang lùi sau lỗi: không dựng gì.
    func testPrepareDoesNothingWhenUnsupportedOrBackingOff() {
        let (h, log, q) = make(supported: false)
        h.prepare()
        settle(q)
        XCTAssertFalse(h.warming)
        XCTAssertTrue(log.engines.isEmpty)
        XCTAssertFalse(h.play())

        let (h2, log2, q2) = make()
        log2.failStarts = 1
        XCTAssertFalse(h2.play())          // lỗi ⇒ lùi 0.5 s (đồng hồ test đứng ở 0)
        h2.prepare()
        settle(q2)
        XCTAssertEqual(log2.engines.count, 1, "đang lùi: không thử dựng sẵn")
    }

    /// Hồi quy (data race): handler dừng / reset của Core Haptics chạy trên luồng riêng — trước đây ghi thẳng
    /// `player` từ luồng đó. Giờ chỉ main đụng `player`: handler gọi từ luồng nền ⇒ player bị bỏ SAU khi main
    /// chạy, nhịp kế dựng player mới và vẫn rung. Handler của engine đã bị thay thì bỏ qua.
    func testEngineInvalidationFromBackgroundThreadResetsPlayerOnMain() throws {
        let (h, log, q) = make()
        h.prepare()
        settle(q)
        XCTAssertTrue(h.play())
        let e = try XCTUnwrap(log.engines.first)
        let fire = try XCTUnwrap(e.handler)
        let done = expectation(description: "handler")
        DispatchQueue.global().async { fire(); done.fulfill() }
        wait(for: [done], timeout: 2)
        XCTAssertEqual(log.players.count, 1, "luồng nền không tự đổi player")
        RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.05))
        e.failNextPlayerStart = false
        XCTAssertTrue(h.play())
        XCTAssertEqual(log.players.count, 2, "player dựng lại sau khi engine bị dừng")
        XCTAssertEqual(log.engines.count, 1)

        // engine hỏng ⇒ bỏ; handler cũ bắn muộn không đụng engine mới
        e.failNextPlayerStart = true
        log.failStarts = 1
        XCTAssertFalse(h.play())
        h.resetFailures()
        XCTAssertTrue(h.play())
        XCTAssertEqual(log.engines.count, 2)
        let playersBefore = log.players.count
        fire()
        RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.05))
        XCTAssertTrue(h.play())
        XCTAssertEqual(log.players.count, playersBefore, "handler của engine cũ không bỏ player của engine mới")
    }

    /// Engine bị dừng giữa chừng (player.start lỗi): start lại MỘT lần rồi rung — như trước khi tách lớp.
    func testStoppedEngineRestartsOnceAndPulses() throws {
        let (h, log, _) = make()
        XCTAssertTrue(h.play())
        let e = try XCTUnwrap(log.engines.first)
        e.failNextPlayerStart = true
        XCTAssertTrue(h.play())
        XCTAssertEqual(h.engineStarts, 2)
        XCTAssertEqual(log.pulses, 2)
        XCTAssertEqual(log.engines.count, 1)
    }
}
