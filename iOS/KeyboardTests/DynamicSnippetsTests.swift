// Mẫu động có sẵn (tỷ giá/vàng/BTC): migration một lần + phần thuần của đường fetch.
import XCTest

final class DynamicSnippetsTests: XCTestCase {
    private let urls = DynamicSnippets.builtins.map(\.text)

    private func makeDefaults() -> UserDefaults {
        let name = "DynamicSnippetsTests.\(UUID().uuidString)"
        let d = UserDefaults(suiteName: name)!
        addTeardownBlock { d.removePersistentDomain(forName: name) }
        return d
    }

    // MARK: migration (thuần)

    func testFreshUserUntouched() {
        XCTAssertNil(DynamicSnippets.migrated(nil, alreadyRan: false), "chưa tự chỉnh ⇒ mặc định YAML đã có")
    }

    func testCustomizedUserGetsAllAppended() {
        let mine = [["label": "👋", "text": "Chào"]]
        let out = DynamicSnippets.migrated(mine, alreadyRan: false)
        XCTAssertEqual(out?.first, mine[0])
        XCTAssertEqual(out?.dropFirst().map { $0["text"]! }, urls)
        XCTAssertEqual(out?.dropFirst().map { $0["label"]! }, DynamicSnippets.builtins.map(\.label))
    }

    func testAlreadyHasOneNoDuplicate() {
        let mine = [["label": "vàng", "text": "https://viettelex.com/api/vang"]]
        let out = DynamicSnippets.migrated(mine, alreadyRan: false)!
        XCTAssertEqual(out.filter { $0["text"] == "https://viettelex.com/api/vang" }.count, 1)
        XCTAssertEqual(out[0]["label"], "vàng", "giữ nhãn người dùng đặt")
        XCTAssertEqual(Set(out.map { $0["text"]! }), Set(urls))
    }

    func testAlreadyHasAllNoChange() {
        let mine = DynamicSnippets.builtins.map { ["label": $0.label, "text": $0.text] }
        XCTAssertNil(DynamicSnippets.migrated(mine, alreadyRan: false))
    }

    func testAlreadyRanNoChange() {
        XCTAssertNil(DynamicSnippets.migrated([["label": "", "text": "x"]], alreadyRan: true))
    }

    // MARK: migration (UserDefaults)

    func testRunTwiceIdempotent() {
        let d = makeDefaults()
        d.set([["label": "👋", "text": "Chào"]], forKey: "userTemplates")
        DynamicSnippets.migrateIfNeeded(d)
        DynamicSnippets.migrateIfNeeded(d)
        let list = d.array(forKey: "userTemplates") as! [[String: String]]
        XCTAssertEqual(list.count, 1 + urls.count)
        XCTAssertTrue(d.bool(forKey: DynamicSnippets.migrationKey))
    }

    func testUserDeletedAfterMigrationStaysDeleted() {
        let d = makeDefaults()
        d.set([["label": "👋", "text": "Chào"]], forKey: "userTemplates")
        DynamicSnippets.migrateIfNeeded(d)
        d.set([["label": "👋", "text": "Chào"]], forKey: "userTemplates")   // người dùng xoá cả bốn
        DynamicSnippets.migrateIfNeeded(d)
        XCTAssertEqual((d.array(forKey: "userTemplates") as! [[String: String]]).count, 1)
    }

    func testFreshUserMarkedAndListNotWritten() {
        let d = makeDefaults()
        DynamicSnippets.migrateIfNeeded(d)
        XCTAssertNil(d.object(forKey: "userTemplates"), "không ghi list ⇒ vẫn theo mặc định YAML")
        XCTAssertTrue(d.bool(forKey: DynamicSnippets.migrationKey))
        // Về sau tự chỉnh rồi xoá mẫu động ⇒ không bị thêm lại.
        d.set([["label": "", "text": "x"]], forKey: "userTemplates")
        DynamicSnippets.migrateIfNeeded(d)
        XCTAssertEqual((d.array(forKey: "userTemplates") as! [[String: String]]).count, 1)
    }

    // MARK: fetch body

    func testNon200AndErrorsFallBackToURL() {
        let ok = Data("25.400".utf8)
        XCTAssertEqual(DynamicSnippets.body(data: ok, statusCode: 200), "25.400")
        XCTAssertNil(DynamicSnippets.body(data: ok, statusCode: 404))
        XCTAssertNil(DynamicSnippets.body(data: ok, statusCode: 500))
        XCTAssertNil(DynamicSnippets.body(data: ok, statusCode: nil), "timeout/không có response")
        XCTAssertNil(DynamicSnippets.body(data: nil, statusCode: 200))
        XCTAssertNil(DynamicSnippets.body(data: Data(" \n".utf8), statusCode: 200))
    }

    /// #222: mẫu là link tải tệp (.ipa/.apk…) hay trang web phải chèn chính link.
    func testOnlyPlainTextAndJSONAreInserted() {
        let ok = Data("25.400".utf8)
        for ct in ["text/plain", "text/plain; charset=utf-8", "Text/Plain;charset=UTF-8",
                   "application/json", "application/json; charset=utf-8", "text/json"] {
            XCTAssertEqual(DynamicSnippets.body(data: ok, statusCode: 200, contentType: ct), "25.400", ct)
        }
        for ct in ["application/octet-stream", "application/zip", "text/html; charset=utf-8",
                   "application/vnd.android.package-archive", "image/png", "", "text/plainx"] {
            XCTAssertNil(DynamicSnippets.body(data: ok, statusCode: 200, contentType: ct), ct)
        }
        XCTAssertNil(DynamicSnippets.body(data: ok, statusCode: 200, contentType: nil), "thiếu Content-Type")
        XCTAssertNil(DynamicSnippets.body(data: ok, statusCode: 404, contentType: "text/plain"))
        // Tệp zip (.ipa bắt đầu bằng "PK", theo sau là byte nhị phân) khai nhầm là văn bản: vẫn không chèn.
        let zip = Data([0x50, 0x4B, 0x03, 0x04, 0x14, 0x00, 0xFF, 0xFE, 0x80, 0x81])
        XCTAssertNil(DynamicSnippets.body(data: zip, statusCode: 200, contentType: "text/plain"))
        XCTAssertNil(DynamicSnippets.body(data: zip, statusCode: 200))
    }

    func testUTF8VietnameseAndDongSign() {
        let s = "USD/VND: 25.430 ₫ — giá vàng SJC: 84,5 triệu đồng/lượng"
        XCTAssertEqual(DynamicSnippets.body(data: Data(("\n" + s + "\n").utf8), statusCode: 200), s)
    }

    func testTruncatesAt1000BytesOnCharBoundary() {
        // 999 byte ASCII + "₫" (3 byte) ⇒ cắt 1000 byte rơi giữa "₫": bỏ hẳn, không "�".
        let s = String(repeating: "a", count: 999) + "₫" + "xyz"
        let out = DynamicSnippets.body(data: Data(s.utf8), statusCode: 200)!
        XCTAssertEqual(out, String(repeating: "a", count: 999))
        XCTAssertFalse(out.contains("\u{FFFD}"))
        // Đúng 1000 byte có dấu: giữ nguyên.
        let v = String(repeating: "đ", count: 500)   // "đ" = 2 byte
        XCTAssertEqual(DynamicSnippets.body(data: Data(v.utf8), statusCode: 200), v)
        // Dài hơn: 1000 byte = 500 chữ "đ".
        let v2 = String(repeating: "đ", count: 600)
        XCTAssertEqual(DynamicSnippets.body(data: Data(v2.utf8), statusCode: 200), v)
        // Ký tự 4 byte (emoji) bị cắt giữa.
        let e = String(repeating: "b", count: 998) + "🟡"
        XCTAssertEqual(DynamicSnippets.body(data: Data(e.utf8), statusCode: 200), String(repeating: "b", count: 998))
    }
}

// MARK: - URLProtocol giả cho mẫu động (không có mạng thật)

/// Trả header ngay rồi NHỎ GIỌT body từng mẩu trên luồng nền, và ghi lại đã phát bao nhiêu / đã phát hết chưa /
/// lượt tải có bị dừng không — để test thấy bàn phím có kéo cả tệp về hay bỏ ngay sau header.
/// Chỉ nhận host `phrase.example.invalid`: đăng ký toàn cục (URLSession.shared) cũng không đụng request khác.
final class PhraseStub: URLProtocol {
    struct Route {
        var status = 200
        var headers: [String: String] = [:]
        var chunk = Data()
        var chunks = 0
        /// Nghỉ giữa hai mẩu.
        var interval: TimeInterval = 0
        /// Lỗi mạng thay cho câu trả lời.
        var error: URLError.Code?
        /// Không bao giờ trả lời (kể cả header).
        var hang = false
        var totalBytes: Int { chunk.count * chunks }
    }
    struct Seen {
        var started = 0
        var sent = 0
        var finished = false
        var stopped = false
    }

    static let host = "phrase.example.invalid"
    private static let lock = NSLock()
    nonisolated(unsafe) private static var routes: [String: Route] = [:]
    nonisolated(unsafe) private static var seen: [String: Seen] = [:]

    /// Mỗi test một URL riêng (bộ nhớ "link không phải mẫu động" sống theo tiến trình).
    static func url(_ name: String) -> String { "https://\(host)/\(name)-\(UUID().uuidString)" }
    static func set(_ url: String, _ route: Route) { lock.lock(); routes[url] = route; lock.unlock() }
    static func seen(_ url: String) -> Seen { lock.lock(); defer { lock.unlock() }; return seen[url] ?? Seen() }
    static func reset() { lock.lock(); routes = [:]; seen = [:]; lock.unlock() }
    private static func note(_ url: String, _ change: (inout Seen) -> Void) {
        lock.lock(); change(&seen[url, default: Seen()]); lock.unlock()
    }
    private static func route(_ url: String) -> Route? { lock.lock(); defer { lock.unlock() }; return routes[url] }

    private let stopLock = NSLock()
    private var stopped = false
    private var isStopped: Bool { stopLock.lock(); defer { stopLock.unlock() }; return stopped }

    override class func canInit(with request: URLRequest) -> Bool { request.url?.host == host }
    override class func canonicalRequest(for request: URLRequest) -> URLRequest { request }

    override func startLoading() {
        guard let url = request.url else { return }
        let key = url.absoluteString
        Self.note(key) { $0.started += 1 }
        guard let r = Self.route(key) else {
            client?.urlProtocol(self, didFailWithError: URLError(.badURL)); return
        }
        if r.hang { return }
        if let e = r.error { client?.urlProtocol(self, didFailWithError: URLError(e)); return }
        let resp = HTTPURLResponse(url: url, statusCode: r.status, httpVersion: "HTTP/1.1", headerFields: r.headers)!
        if (300..<400).contains(r.status), let loc = r.headers["Location"], let to = URL(string: loc) {
            client?.urlProtocol(self, wasRedirectedTo: URLRequest(url: to), redirectResponse: resp)
            client?.urlProtocolDidFinishLoading(self)
            return
        }
        client?.urlProtocol(self, didReceive: resp, cacheStoragePolicy: .notAllowed)
        DispatchQueue.global(qos: .userInitiated).async { [self] in
            for _ in 0..<r.chunks {
                if isStopped { return }
                client?.urlProtocol(self, didLoad: r.chunk)
                Self.note(key) { $0.sent += r.chunk.count }
                if r.interval > 0 { Thread.sleep(forTimeInterval: r.interval) }
            }
            if isStopped { return }
            Self.note(key) { $0.finished = true }
            client?.urlProtocolDidFinishLoading(self)
        }
    }

    override func stopLoading() {
        stopLock.lock(); stopped = true; stopLock.unlock()
        if let key = request.url?.absoluteString { Self.note(key) { $0.stopped = true } }
    }
}

// MARK: - Chạm mẫu động trên bàn phím thật (#222: link tới tệp lớn chèn chậm)

/// Controller thật + URLSession thật, câu trả lời do `PhraseStub` đóng vai máy chủ.
/// Lỗi cũ: bàn phím tải TRỌN câu trả lời rồi mới xem kiểu nội dung ⇒ link tới tệp phát hành (vài chục MB) mất
/// vài giây mới chèn. Đúng: quyết định ngay ở header, chỉ đọc ≤ 1000 byte chữ, và nhớ link "không phải mẫu động".
final class DynamicPhraseTapTests: XCTestCase {
    @MainActor final class Rig {
        let win = UIWindow(frame: CGRect(x: 0, y: 0, width: 402, height: 874))
        let vc = KeyboardViewController()
        let proxy = KeyboardBenchTests.BenchProxy()
        private let saved = UserDefaultsProvider.shared

        init() {
            UserDefaultsProvider.shared = KeyboardBenchTests.makeDefaults("C")
            KeyboardViewController.debugHermetic = true
            win.isHidden = false
            vc.debugProxy = proxy
            vc.loadViewIfNeeded()
            vc.view.frame = CGRect(x: 0, y: 874 - 290, width: 402, height: 290)
            win.addSubview(vc.view)
            vc.beginAppearanceTransition(true, animated: false)
            vc.view.layoutIfNeeded()
            vc.endAppearanceTransition()
            vc.view.layoutIfNeeded()
            KeyboardBenchTests.spin(0.02)
        }

        func close() {
            vc.beginAppearanceTransition(false, animated: false)
            vc.endAppearanceTransition()
            vc.view.removeFromSuperview()
            win.isHidden = true
            KeyboardViewController.debugHermetic = false
            UserDefaultsProvider.shared = saved
        }

        /// Chạm một mẫu câu như bảng ☰ gửi lên controller.
        func tap(_ text: String, label: String = "") { vc.debugKeyboard.onTemplate?(label, text) }

        /// Chờ tới khi ô nhập nhận đủ `count` lượt chèn (tối đa `timeout` giây).
        func waitInserts(_ count: Int, timeout: TimeInterval = 15) -> Bool {
            let end = Date().addingTimeInterval(timeout)
            while proxy.insertLog.count < count, Date() < end { KeyboardBenchTests.spin(0.01) }
            return proxy.insertLog.count >= count
        }
    }

    override func setUp() {
        super.setUp()
        PhraseStub.reset()
        URLProtocol.registerClass(PhraseStub.self)
    }

    override func tearDown() {
        URLProtocol.unregisterClass(PhraseStub.self)
        PhraseStub.reset()
        super.tearDown()
    }

    /// Chờ `PhraseStub` thấy lượt tải bị dừng (huỷ đi qua luồng của URLSession — không tức thời).
    @MainActor private func waitStopped(_ url: String, timeout: TimeInterval = 5) -> Bool {
        let end = Date().addingTimeInterval(timeout)
        while !PhraseStub.seen(url).stopped, Date() < end { KeyboardBenchTests.spin(0.01) }
        return PhraseStub.seen(url).stopped
    }

    /// Tệp 6,4 MB phát trong ≥ 2 giây, kiểu nhị phân: link phải được chèn khi tệp CHƯA về hết, và lượt tải bị bỏ.
    @MainActor func testLinkToLargeFileIsInsertedWithoutDownloadingTheFile() {
        let rig = Rig(); defer { rig.close() }
        let url = PhraseStub.url("app.ipa")
        let route = PhraseStub.Route(headers: ["Content-Type": "application/octet-stream"],
                                     chunk: Data(count: 16 * 1024), chunks: 400, interval: 0.005)
        PhraseStub.set(url, route)

        rig.tap(url, label: "📦")
        XCTAssertTrue(rig.waitInserts(1), "không chèn gì sau 15 giây")
        XCTAssertEqual(rig.proxy.insertLog, [url], "link tới tệp ⇒ chèn chính link, không kèm nhãn")
        let atInsert = PhraseStub.seen(url)
        XCTAssertEqual(atInsert.started, 1, "PhraseStub phải là bên trả lời (không có mạng thật)")
        XCTAssertFalse(atInsert.finished, "bàn phím chờ tải hết \(route.totalBytes) byte rồi mới chèn link")
        XCTAssertLessThan(atInsert.sent, route.totalBytes / 2, "đã kéo về quá nhiều trước khi chèn link")
        XCTAssertTrue(waitStopped(url), "lượt tải không bị huỷ sau khi đã quyết định")
        XCTAssertFalse(PhraseStub.seen(url).finished, "tệp vẫn được tải hết ở nền")
        KeyboardBenchTests.spin(0.3)
        XCTAssertEqual(rig.proxy.insertLog.count, 1, "chỉ chèn MỘT lần")
    }

    /// Link đã biết là tệp (200 + kiểu không phải chữ): lần chạm sau chèn ngay, không hỏi mạng nữa.
    @MainActor func testSecondTapOnAFileLinkInsertsAtOnceWithNoRequest() {
        let rig = Rig(); defer { rig.close() }
        let url = PhraseStub.url("app.apk")
        PhraseStub.set(url, .init(headers: ["Content-Type": "application/vnd.android.package-archive"],
                                  chunk: Data(count: 1024), chunks: 4))
        rig.tap(url)
        XCTAssertTrue(rig.waitInserts(1))
        XCTAssertEqual(PhraseStub.seen(url).started, 1)

        rig.tap(url)
        XCTAssertEqual(rig.proxy.insertLog, [url, url], "lần hai phải chèn NGAY trong lượt chạm (không chờ mạng)")
        KeyboardBenchTests.spin(0.3)
        XCTAssertEqual(PhraseStub.seen(url).started, 1, "lần hai không được gửi request")
        XCTAssertEqual(rig.proxy.insertLog.count, 2)
    }

    /// Câu trả lời chữ rất dài (300 KB phát trong ≥ 3 giây): chèn 1000 byte đầu rồi bỏ phần còn lại.
    @MainActor func testTextAnswerStopsAfterTheFirstThousandBytes() {
        let rig = Rig(); defer { rig.close() }
        let url = PhraseStub.url("long.txt")
        let route = PhraseStub.Route(headers: ["Content-Type": "text/plain; charset=utf-8"],
                                     chunk: Data(String(repeating: "a", count: 500).utf8), chunks: 600, interval: 0.005)
        PhraseStub.set(url, route)

        rig.tap(url)
        XCTAssertTrue(rig.waitInserts(1), "không chèn gì sau 15 giây")
        XCTAssertEqual(rig.proxy.insertLog, [String(repeating: "a", count: DynamicSnippets.maxBytes)])
        let atInsert = PhraseStub.seen(url)
        XCTAssertFalse(atInsert.finished, "bàn phím chờ tải hết \(route.totalBytes) byte rồi mới chèn 1000 byte đầu")
        XCTAssertLessThan(atInsert.sent, route.totalBytes / 2)
        XCTAssertTrue(waitStopped(url), "lượt tải không bị huỷ sau khi đã đủ 1000 byte")
        XCTAssertFalse(PhraseStub.seen(url).finished)
        KeyboardBenchTests.spin(0.3)
        XCTAssertEqual(rig.proxy.insertLog.count, 1, "chỉ chèn MỘT lần")
    }

    /// Mẫu động thật (chữ ngắn) vẫn chèn nội dung, và lần chạm nào cũng hỏi lại máy chủ — không nhớ câu trả lời.
    @MainActor func testTextAnswerIsInsertedAndFetchedFreshEveryTap() {
        let rig = Rig(); defer { rig.close() }
        let url = PhraseStub.url("usd")
        PhraseStub.set(url, .init(headers: ["Content-Type": "text/plain; charset=utf-8"],
                                  chunk: Data("25.430 ₫\n".utf8), chunks: 1))
        rig.tap(url, label: "💵")
        XCTAssertTrue(rig.waitInserts(1))
        PhraseStub.set(url, .init(headers: ["Content-Type": "application/json"], chunk: Data("25.431 ₫".utf8), chunks: 1))
        rig.tap(url, label: "💵")
        XCTAssertTrue(rig.waitInserts(2))
        XCTAssertEqual(rig.proxy.insertLog, ["25.430 ₫", "25.431 ₫"])
        XCTAssertEqual(PhraseStub.seen(url).started, 2)
    }

    /// Mã ≠ 200 và lỗi mạng: chèn link, nhưng KHÔNG nhớ — có thể chỉ là trục trặc nhất thời, lần sau hỏi lại.
    @MainActor func testErrorsInsertTheLinkAndAreAskedAgainNextTap() {
        let rig = Rig(); defer { rig.close() }
        let missing = PhraseStub.url("missing")
        PhraseStub.set(missing, .init(status: 404, headers: ["Content-Type": "text/plain"], chunk: Data("not found".utf8), chunks: 1))
        let offline = PhraseStub.url("offline")
        PhraseStub.set(offline, .init(error: .notConnectedToInternet))
        var expected: [String] = []
        for url in [missing, offline, missing, offline] {
            rig.tap(url)
            expected.append(url)
            XCTAssertTrue(rig.waitInserts(expected.count), url)
        }
        XCTAssertEqual(rig.proxy.insertLog, expected)
        XCTAssertEqual(PhraseStub.seen(missing).started, 2, "404 không được nhớ")
        XCTAssertEqual(PhraseStub.seen(offline).started, 2, "lỗi mạng không được nhớ")
        // Máy chủ hồi lại ⇒ chèn nội dung.
        PhraseStub.set(missing, .init(headers: ["Content-Type": "text/plain"], chunk: Data("xin chào".utf8), chunks: 1))
        rig.tap(missing)
        XCTAssertTrue(rig.waitInserts(expected.count + 1))
        XCTAssertEqual(rig.proxy.insertLog.last, "xin chào")
    }

    /// Chuyển hướng vẫn được đi theo (link phát hành thường chuyển hướng sang máy chủ tệp).
    @MainActor func testRedirectIsFollowed() {
        let rig = Rig(); defer { rig.close() }
        let target = PhraseStub.url("target")
        PhraseStub.set(target, .init(headers: ["Content-Type": "text/plain"], chunk: Data("tới nơi".utf8), chunks: 1))
        let from = PhraseStub.url("moved")
        PhraseStub.set(from, .init(status: 302, headers: ["Location": target]))
        rig.tap(from)
        XCTAssertTrue(rig.waitInserts(1))
        XCTAssertEqual(rig.proxy.insertLog, ["tới nơi"])
    }

    /// Mẫu thường (không phải link) đi đường cũ: chèn ngay trong lượt chạm, không đụng tới mạng.
    @MainActor func testPlainPhraseIsInsertedSynchronously() {
        let rig = Rig(); defer { rig.close() }
        rig.tap("Chào buổi sáng", label: "👋")
        XCTAssertEqual(rig.proxy.insertLog, ["Chào buổi sáng"])
    }
}
