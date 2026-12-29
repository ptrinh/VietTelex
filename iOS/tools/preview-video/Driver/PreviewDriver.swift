// PreviewDriver — XCUITest bấm THẬT lên app VietTelex và bàn phím VietTelex trên simulator trong lúc
// `simctl io recordVideo` quay màn hình (xem ../record.sh). Video App Preview chỉ được dùng hình
// quay app đang chạy (App Review 2.3.4), nên ở đây KHÔNG có gì được vẽ thay cho app: test chỉ gửi
// các lần chạm ngón tay vào toạ độ của phím / nút thật.
//
// Yêu cầu: app bản Release (không cờ DEBUG) đã cài trên simulator; bàn phím VietTelex đã thêm
// trong Cài đặt → Cài đặt chung → Bàn phím.
import XCTest

final class PreviewDriver: XCTestCase {
    let app = XCUIApplication(bundleIdentifier: "com.viettelex.ios")
    var out: String { ProcessInfo.processInfo.environment["PREVIEW_OUT"] ?? NSTemporaryDirectory() }

    override func setUp() {
        continueAfterFailure = false
        try? FileManager.default.createDirectory(atPath: out, withIntermediateDirectories: true)
    }

    // MARK: ghi mốc / chụp để dò

    private var marks = ""
    private func mark(_ name: String) {
        marks += String(format: "%.3f %@\n", Date().timeIntervalSince1970, name)
        try? marks.write(toFile: out + "/marks.txt", atomically: true, encoding: .utf8)
    }

    private func dump(_ name: String) {
        try? app.debugDescription.write(toFile: out + "/" + name + ".txt", atomically: true, encoding: .utf8)
        try? XCUIScreen.main.screenshot().pngRepresentation
            .write(to: URL(fileURLWithPath: out + "/" + name + ".png"))
    }

    private func pause(_ seconds: Double) { Thread.sleep(forTimeInterval: seconds) }

    // MARK: chạm có mốc thời gian

    /// Bộ sinh số giả ngẫu nhiên có hạt giống: mỗi lần quay cho cùng nhịp gõ.
    private var seed: UInt64 = 0x5EED_2026
    private func rnd() -> Double {
        seed = seed &* 6364136223846793005 &+ 1442695040888963407
        return Double((seed >> 33) & 0xFFFFFF) / Double(0x1000000)
    }

    private func play(_ paths: [[[Double]]]) {
        do {
            try VTTouchPlayer.play(paths.map { $0.map { $0.map { NSNumber(value: $0) } } })
        } catch {
            XCTFail("touch playback failed: \(error)")
        }
    }

    /// Một lần chạm tại `p` (giữ ngón ~70 ms).
    private func tap(_ p: CGPoint) {
        play([[[Double(p.x), Double(p.y), 0], [Double(p.x), Double(p.y), 0.07]]])
    }

    private func center(_ e: XCUIElement) -> CGPoint {
        let f = e.frame
        return CGPoint(x: f.midX, y: f.midY)
    }

    // MARK: bàn phím VietTelex

    private var keys: [Character: CGPoint] = [:]
    private var isVietTelexKeyboard: Bool { app.buttons["Dấu cách"].exists }

    /// Bàn phím đang hiện không phải VietTelex ⇒ giữ nút quả địa cầu của hệ thống rồi chọn VietTelex
    /// (như người dùng). Làm TRƯỚC đoạn dùng cho video.
    private func switchToVietTelex() {
        for _ in 0..<5 {
            if app.buttons["Continue"].exists { app.buttons["Continue"].tap(); pause(1) }
            if isVietTelexKeyboard { return }
            let globe = app.buttons["Next keyboard"]
            if globe.exists {
                globe.press(forDuration: 1.2); pause(1)
                let item = app.descendants(matching: .any)
                    .matching(NSPredicate(format: "label CONTAINS[c] 'VietTelex'")).firstMatch
                if item.exists { item.tap() }
            }
            pause(2)
        }
        XCTAssertTrue(isVietTelexKeyboard, "VietTelex keyboard is not active — add it in Settings first")
    }

    private func key(_ label: String) -> XCUIElement? {
        for l in [label, label.uppercased(), label.lowercased()] {
            let b = app.buttons[l]
            if b.exists { return b }
        }
        return nil
    }

    private func loadKeys() {
        keys = [:]
        for ch in "abcdefghijklmnopqrstuvwxyz" {
            if let b = key(String(ch)) { keys[ch] = center(b) }
        }
        let space = app.buttons["Dấu cách"].frame
        // Lệch trái tâm phím cách: tránh logo ở góc phải phím.
        keys[" "] = CGPoint(x: space.midX - 30, y: space.midY)
        if let comma = key(",") { keys[","] = center(comma) }
        XCTAssertEqual(keys.count, 28, "not all keys found: \(keys.keys.sorted())")
    }

    /// Chuỗi chạm gõ `text` với nhịp người thật: ~7–8 phím/giây, mỗi phím lệch nhịp một chút,
    /// chậm hơn sau dấu cách / dấu phẩy, nhanh hơn khi lặp một phím.
    ///
    /// Bộ phát sự kiện của XCUIAutomation BỎ QUA quãng không có ngón nào chạm (đo 29/12/2026: hai
    /// chạm cách nhau 2 giây phát xong trong 0,3 giây), nên nhịp gõ nằm ở thời gian GIỮ ngón: ngón
    /// ở lại trên phím tới sát lúc phím kế được chạm (tối đa 0,17 giây — chưa tới ngưỡng giữ lâu).
    private func typing(_ text: String) -> [[[Double]]] {
        let chars = Array(text.lowercased())
        var gaps: [Double] = []            // gaps[i] = từ lúc chạm phím i tới lúc chạm phím i+1
        for i in chars.indices.dropLast() {
            var gap = 0.105 + rnd() * 0.06
            if chars[i + 1] == chars[i] { gap -= 0.02 }
            if chars[i] == " " || chars[i] == "," { gap += 0.03 + rnd() * 0.03 }
            gaps.append(min(gap, 0.19))
        }
        var t = 0.0
        var paths: [[[Double]]] = []
        for (i, ch) in chars.enumerated() {
            guard let p = keys[ch] else { XCTFail("no key for \(ch)"); continue }
            // Ngón không rơi đúng tâm phím.
            let x = Double(p.x) + (rnd() - 0.5) * 8, y = Double(p.y) + (rnd() - 0.5) * 8
            let gap = i < gaps.count ? gaps[i] : 0.09
            paths.append([[x, y, t], [x, y, t + gap - 0.02]])
            t += gap
        }
        return paths
    }

    private func type(_ text: String) { play(typing(text)) }

    private func openApp() {
        app.launch()
        XCTAssertTrue(app.buttons["Thử gõ"].waitForExistence(timeout: 20), "Thử gõ button not found")
        pause(1)
    }

    /// Toạ độ các nút đã dò ở lượt tập (xem `sequence`).
    private var spots: [String: CGPoint] = [:]
    private var recording = false

    /// Tâm của phần tử. Hỏi cây accessibility khi bàn phím đang hiện mất ~1 giây mỗi lần, nên lượt
    /// tập (không quay) hỏi và nhớ toạ độ; lượt quay chỉ dùng lại toạ độ đã nhớ — không có quãng chờ.
    private func point(_ e: @autoclosure () -> XCUIElement, _ what: String) -> CGPoint {
        if recording, let p = spots[what] { return p }
        let el = e()
        XCTAssertTrue(el.waitForExistence(timeout: 3), "\(what) not found")
        let p = center(el)
        spots[what] = p
        return p
    }

    private var fieldText: String {
        app.textFields.firstMatch.value as? String ?? app.textViews.firstMatch.value as? String ?? ""
    }

    /// Chờ record.sh bắt đầu quay: test ghi `ready`, script bật `simctl io recordVideo` rồi tạo `go`.
    /// Không có script (chạy tay trong Xcode) thì đi tiếp sau 3 giây.
    private func waitForRecorder() {
        let fm = FileManager.default
        try? fm.removeItem(atPath: out + "/go")
        fm.createFile(atPath: out + "/ready", contents: Data())
        let handshake = ProcessInfo.processInfo.environment["PREVIEW_HANDSHAKE"] == "1"
        let deadline = Date().addingTimeInterval(handshake ? 60 : 3)
        while !fm.fileExists(atPath: out + "/go"), Date() < deadline { pause(0.05) }
        try? fm.removeItem(atPath: out + "/ready")
    }

    // MARK: cảnh quay

    static let sentenceKeys = "xin chaof, hoom nay trowif ddepj q"
    static let expected = "Xin chào, hôm nay trời đẹp quá 😄 Cà phê không?"

    /// Một lượt liền mạch, tốc độ thật:
    ///   mở ô Thử gõ → gõ Telex một câu → chạm gợi ý để xong từ → tìm emoji bằng tiếng Việt → chèn mẫu câu.
    /// Chỉ dùng tính năng miễn phí. Lượt quay ghi mốc thời gian từng bước vào `marks.txt`
    /// (compose.sh đặt phụ đề theo đó).
    private func sequence() {
        func m(_ name: String) { if recording { mark(name) } }
        m("start"); pause(1.0)

        // 1. Mở ô gõ thử của app.
        m("open"); tap(point(app.buttons["Thử gõ"], "Thử gõ")); pause(1.3)
        if !recording { switchToVietTelex(); loadKeys() }

        // 2. Gõ Telex: chữ thành dấu ngay khi gõ.
        m("type"); type(Self.sentenceKeys); m("typed"); pause(0.6)

        // 3. Thanh gợi ý: chạm "quá" để xong từ.
        m("suggest"); tap(point(app.buttons["quá"], "suggestion quá")); pause(1.7)

        // 4. Tìm emoji bằng tiếng Việt (ô tìm cũng gõ Telex).
        let emojiKey = point(app.buttons["Emoji"], "emoji key")
        m("emoji"); tap(emojiKey); pause(0.55)
        tap(point(app.descendants(matching: .any)
            .matching(NSPredicate(format: "label == 'Tìm emoji'")).firstMatch, "emoji search field")); pause(0.55)
        m("search"); type("cuowif"); pause(0.7)
        m("pick"); tap(point(app.buttons["😄"], "search result 😄")); pause(1.0)
        // Về lại phím chữ: phím emoji → lưới emoji → ABC.
        m("back"); tap(emojiKey); pause(0.4)
        tap(point(app.buttons["Chữ"], "ABC key")); pause(0.4)
        type(" "); pause(0.4)

        // 5. Mẫu câu: chạm một ô là chèn cả câu.
        m("templates"); tap(point(app.buttons["Mẫu câu"], "templates button")); pause(1.0)
        m("insert"); tap(point(app.staticTexts["☕"], "template ☕")); pause(2.6)
        m("end")
    }

    func testTake() throws {
        openApp()
        // Lượt tập (không quay): chọn bàn phím VietTelex nếu cần, dò toạ độ phím và các nút.
        recording = false
        sequence()
        XCTAssertEqual(fieldText, Self.expected, "rehearsal typed the wrong text")
        app.buttons["Xong"].tap(); pause(1.5)       // đóng ô gõ thử; mở lại là ô trống

        // Lượt quay.
        seed = 0x5EED_2026
        waitForRecorder()
        recording = true
        sequence()
        recording = false

        let text = fieldText
        try? text.write(toFile: out + "/final-text.txt", atomically: true, encoding: .utf8)
        dump("take-end")
        XCTAssertEqual(text, Self.expected)
        app.buttons["Xong"].tap()
    }

    // MARK: dò giao diện (không quay)

    /// Ghi cây accessibility + ảnh chụp khi bàn phím đang hiện — dùng khi nhãn phím / bố cục đổi.
    func testExplore() throws {
        openApp()
        app.buttons["Thử gõ"].tap(); pause(2)
        switchToVietTelex()
        dump("explore-keyboard")
        loadKeys()
        tap(point(app.buttons["Mẫu câu"], "templates button")); pause(1.5)
        dump("explore-templates")
        tap(point(app.buttons["Đóng mẫu câu"], "close templates")); pause(1)
        tap(point(app.buttons["Emoji"], "emoji key")); pause(1.5)
        dump("explore-emoji")
        tap(point(app.buttons["Chữ"], "ABC key")); pause(1)
        app.buttons["Xong"].tap()
    }
}
