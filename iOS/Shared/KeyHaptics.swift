// KeyHaptics — rung phím bằng Core Haptics, chỉnh được độ mạnh. Dùng CHUNG bàn phím +
// app (nghe/rung thử khi kéo "Độ mạnh rung" — cùng cảm giác thật).
//
// PIN (Phil 28/09 "chọn kiểu rung subtle nào mà đỡ tốn pin nhất"):
// - Mỗi phím đúng MỘT .hapticTransient (≈10–15 ms kéo actuator), không sự kiện continuous,
//   không audio. Năng lượng Taptic ~ tỉ lệ intensity² × thời gian kéo ⇒ 45 % ≈ 20 % năng
//   lượng nhịp 100 %; transient là loại rẻ nhất Core Haptics có.
// - playsHapticsOnly = true: engine KHÔNG dựng đường audio (bớt một IO unit).
// - isAutoShutdownEnabled = true: engine tự tắt phần cứng khi rảnh, tự bật lại lúc player
//   start ⇒ KHÔNG gọi engine.start() mỗi phím (bản cũ gọi mỗi lần — tốn IPC). Chỉ start khi
//   dựng engine, hoặc khi player.start báo lỗi (engine bị hệ thống dừng) thì start rồi thử lại 1 lần.
// - Pattern player dựng sẵn cho độ mạnh hiện tại, đổi độ mạnh mới dựng lại.
// - prepare(): engine + player dựng SẴN ở nền sau khung đầu (bàn phím) ⇒ phím đầu không trả chi phí dựng engine.
// - Lỗi KHÔNG còn khoá vĩnh viễn về 1519 (HapticBackoff); dự phòng theo độ mạnh (1519/1520).
import CoreHaptics
import Foundation

/// Lùi lại sau lỗi Core Haptics (29/10/2026). Bản cũ gặp MỘT lỗi (engine bị hệ thống dừng lúc
/// bàn phím ẩn/hiện, cuộc gọi, ngắt server haptics…) là `broken = true` VĨNH VIỄN cho tới khi
/// iOS giết process extension (sống rất lâu) ⇒ mọi phím rơi về AudioServices 1519 độ mạnh CỐ ĐỊNH:
/// kéo "Độ mạnh rung" không đổi gì, và 1519 mạnh hơn mặc định 45 % (tester 29/10). Nay: lỗi ⇒
/// thử lại sau 0.5 s, 1 s, 2 s… (trần 30 s); thành công ⇒ về 0; mỗi lần hiện bàn phím ⇒ về 0.
struct HapticBackoff: Equatable {
    static let baseDelay: Double = 0.5
    static let maxDelay: Double = 30
    private(set) var failures = 0
    private(set) var retryAt: Double = 0
    func canTry(now: Double) -> Bool { failures == 0 || now >= retryAt }
    mutating func failed(now: Double) {
        failures += 1
        retryAt = now + min(Self.maxDelay, Self.baseDelay * pow(2, Double(failures - 1)))
    }
    mutating func succeeded() { failures = 0; retryAt = 0 }
}

final class KeyHaptics {
    static let shared = KeyHaptics()
    /// Ghi log lỗi (bàn phím gán TouchLog.write; app để im).
    nonisolated(unsafe) static var log: (String) -> Void = { _ in }
    /// Mặc định khi người dùng CHƯA kéo thanh trượt (key vắng). 45 → 30 (29/10/2026, tester:
    /// "mặc định rung quá mạnh"); ai đã lưu giá trị thì giữ nguyên. Android: HapticStrength.DEFAULT.
    static let defaultPercent = 30
    /// Độ mạnh 10…100 % từ thanh trượt.
    private(set) var percent = KeyHaptics.defaultPercent
    private(set) var intensity: Float = KeyHaptics.intensity(forPercent: KeyHaptics.defaultPercent)
    private(set) var sharpness: Float = KeyHaptics.sharpness(forPercent: KeyHaptics.defaultPercent)
    static func intensity(forPercent p: Int) -> Float { Float(max(10, min(100, p))) / 100 }
    /// Độ "sắc" đi theo độ mạnh (0.4…0.7): nhẹ thì êm/tròn hơn, mạnh thì gắt hơn — cảm nhận
    /// khác biệt rõ hơn chỉ đổi intensity với sharpness cố định 0.6.
    static func sharpness(forPercent p: Int) -> Float {
        0.4 + 0.3 * Float(max(10, min(100, p)) - 10) / 90
    }
    /// Dự phòng khi Core Haptics không chạy (không phần cứng / đang lùi sau lỗi): system sound
    /// Taptic — 1519 "Peek" (nhẹ) ≤ 65 %, 1520 "Pop" (mạnh) trên đó. Chỉ 2 nấc nhưng vẫn theo
    /// thanh trượt (UIImpactFeedbackGenerator im lặng trong extension iOS 27).
    static func fallbackSoundID(forPercent p: Int) -> UInt32 { max(10, min(100, p)) <= 65 ? 1519 : 1520 }

    func setStrength(_ p: Int) {
        let c = max(10, min(100, p))
        guard c != percent else { return }
        percent = c
        intensity = Self.intensity(forPercent: c)
        sharpness = Self.sharpness(forPercent: c)
        player = nil   // pattern dựng lại lần rung sau
    }
    private var engine: HapticEngineLike?
    private var player: HapticPlayerLike?
    private(set) var backoff = HapticBackoff()
    /// Đồng hồ (giây) — test thay.
    var clock: () -> Double = { ProcessInfo.processInfo.systemUptime }
    /// Core Haptics thật; test thay bằng engine giả (simulator không có phần cứng rung).
    private let backend: HapticBackend
    /// Hàng đợi dựng sẵn engine (prepare) — KHÔNG phải main.
    private let warmQueue: DispatchQueue
    init(backend: HapticBackend = .coreHaptics,
         warmQueue: DispatchQueue = DispatchQueue(label: "com.viettelex.haptics.warm", qos: .userInitiated)) {
        self.backend = backend
        self.warmQueue = warmQueue
    }
    /// capabilitiesForHardware() hỏi hệ thống — đọc MỘT lần, không mỗi phím.
    private lazy var hardwareSupported: Bool = {
        let ok = backend.supportsHaptics()
        if !ok { Self.log("haptics: máy không hỗ trợ Core Haptics → system sound") }
        return ok
    }()
    /// Số lần gọi engine.start() (test: không start mỗi phím).
    private(set) var engineStarts = 0
    /// Số engine đã dựng NGAY TRÊN đường phím (play) — làm ấm trước xong thì phím đầu không dựng (test).
    private(set) var enginesBuiltOnKeyPath = 0
    /// Đang dựng sẵn ở nền (prepare) — chưa giao về main.
    private(set) var warming = false
    /// Mỗi lần gắn / bỏ engine tăng một — kết quả dựng sẵn cũ không ghi đè engine mới hơn.
    private var engineEpoch = 0

    #if DEBUG
    /// Test: số lần bàn phím xin dựng sẵn (kể cả lần không làm gì vì máy không rung).
    nonisolated(unsafe) static var debugPrepareRequests = 0
    #endif

    /// Lần hiện bàn phím mới: thử Core Haptics lại ngay dù vừa lỗi.
    func resetFailures() { backoff.succeeded() }

    /// Dựng SẴN engine + pattern player ở nền, KHÔNG rung (bàn phím gọi sau khung đầu khi Rung phím bật).
    /// Trước đây phím ĐẦU sau khi tiến trình bàn phím khởi động tự dựng CHHapticEngine + start() ngay trên
    /// main trong lúc xử lý chạm (kết nối tới dịch vụ rung của hệ thống) ⇒ phím đầu chậm hơn các phím sau.
    /// - Chỉ gọi từ main. Đã có engine / đang dựng / đang lùi sau lỗi / máy không rung ⇒ không làm gì.
    /// - Phím tới TRƯỚC khi dựng xong: play() tự dựng như cũ (không chờ, không mất nhịp rung); bản dựng
    ///   sẵn về sau bị bỏ.
    /// - Dựng sẵn lỗi: KHÔNG tính vào HapticBackoff (phím đầu vẫn thử Core Haptics như chưa hề làm ấm).
    /// - Đổi độ mạnh trong lúc dựng: giữ engine, bỏ player (dựng lại theo độ mạnh mới ở lần rung đầu).
    func prepare() {
        #if DEBUG
        Self.debugPrepareRequests += 1
        #endif
        guard engine == nil, !warming, hardwareSupported, backoff.canTry(now: clock()) else { return }
        warming = true
        let epoch = engineEpoch, i = intensity, s = sharpness, backend = backend
        warmQueue.async { [weak self] in
            var built: (engine: HapticEngineLike, player: HapticPlayerLike)?
            var failure: Error?
            do {
                let e = try backend.makeEngine()
                try e.start()
                built = (e, try e.makeTransientPlayer(intensity: i, sharpness: s))
            } catch { failure = error }
            DispatchQueue.main.async {
                guard let self else { return }
                self.warming = false
                if let failure { Self.log("haptics: dựng sẵn lỗi \(failure) → phím đầu tự dựng"); return }
                guard let built, self.engine == nil, self.engineEpoch == epoch else { return }
                self.engineStarts += 1
                self.adopt(built.engine)
                if self.intensity == i, self.sharpness == s { self.player = built.player }
            }
        }
    }

    /// Gắn engine + handler. Core Haptics gọi handler trên luồng RIÊNG của nó ⇒ chuyển về main rồi mới
    /// đụng `player` (trước đây handler ghi thẳng `player = nil` từ luồng đó trong khi main đang đọc/ghi
    /// cùng biến ở play() — data race). Handler của engine đã bị thay thì bỏ qua.
    private func adopt(_ e: HapticEngineLike) {
        engineEpoch += 1
        engine = e
        e.setInvalidationHandler { [weak self, weak e] in
            DispatchQueue.main.async {
                guard let self, let e, self.engine === e else { return }
                self.player = nil
            }
        }
    }

    private func dropEngine() {
        engineEpoch += 1
        engine = nil; player = nil
    }

    func play() -> Bool {
        guard hardwareSupported, backoff.canTry(now: clock()) else { return false }
        do {
            if engine == nil {
                let e = try backend.makeEngine()
                try e.start(); engineStarts += 1
                enginesBuiltOnKeyPath += 1
                adopt(e)
            }
            guard let e = engine else { return false }
            if player == nil { player = try e.makeTransientPlayer(intensity: intensity, sharpness: sharpness) }
            do {
                try player?.start()
            } catch {
                // Engine bị dừng (reset/ngắt) — start lại một lần, dựng lại player, thử lại.
                try e.start(); engineStarts += 1
                player = try e.makeTransientPlayer(intensity: intensity, sharpness: sharpness)
                try player?.start()
            }
            if backoff.failures > 0 { Self.log("haptics: Core Haptics chạy lại sau \(backoff.failures) lỗi") }
            backoff.succeeded()
            return true
        } catch {
            // Bỏ engine/player hỏng ⇒ lần thử sau dựng mới; trong lúc lùi dùng fallbackSoundID.
            dropEngine()
            backoff.failed(now: clock())
            if backoff.failures <= 3 || backoff.failures % 20 == 0 {
                Self.log("haptics: Core Haptics lỗi #\(backoff.failures) \(error) → system sound, thử lại sau")
            }
            return false
        }
    }
}

// MARK: lớp ngăn Core Haptics (test thay bằng engine giả)

protocol HapticPlayerLike {
    /// Rung ngay (CHHapticTimeImmediate).
    func start() throws
}

protocol HapticEngineLike: AnyObject {
    func start() throws
    /// Player của MỘT nhịp .hapticTransient với độ mạnh / độ sắc cho trước.
    func makeTransientPlayer(intensity: Float, sharpness: Float) throws -> HapticPlayerLike
    /// `handler` chạy khi engine bị hệ thống dừng hoặc reset (trên luồng của Core Haptics).
    func setInvalidationHandler(_ handler: @escaping () -> Void)
}

struct HapticBackend {
    var supportsHaptics: () -> Bool
    var makeEngine: () throws -> HapticEngineLike

    static let coreHaptics = HapticBackend(
        supportsHaptics: { CHHapticEngine.capabilitiesForHardware().supportsHaptics },
        makeEngine: { try CoreHapticEngine() })
}

private struct CoreHapticPlayer: HapticPlayerLike {
    let player: CHHapticPatternPlayer
    func start() throws { try player.start(atTime: CHHapticTimeImmediate) }
}

private final class CoreHapticEngine: HapticEngineLike {
    private let engine: CHHapticEngine
    init() throws {
        engine = try CHHapticEngine()
        engine.playsHapticsOnly = true
        engine.isAutoShutdownEnabled = true
    }
    func start() throws { try engine.start() }
    func makeTransientPlayer(intensity: Float, sharpness: Float) throws -> HapticPlayerLike {
        let ev = CHHapticEvent(eventType: .hapticTransient, parameters: [
            CHHapticEventParameter(parameterID: .hapticIntensity, value: intensity),
            CHHapticEventParameter(parameterID: .hapticSharpness, value: sharpness),
        ], relativeTime: 0)
        return CoreHapticPlayer(player: try engine.makePlayer(with: CHHapticPattern(events: [ev], parameters: [])))
    }
    func setInvalidationHandler(_ handler: @escaping () -> Void) {
        engine.stoppedHandler = { _ in handler() }
        engine.resetHandler = handler
    }
}
