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

// MARK: - Bộ quyết định của một lượt tải (#222) — thuần, không mạng

final class DynamicFetchDecisionTests: XCTestCase {
    private let urlOnce = DynamicFetch.Step.done(.url(remember: false), cancel: true)

    /// Link tới tệp / trang web: quyết định "chèn link" NGAY ở header, huỷ, không xin byte nào của body.
    func testNonTextContentTypeDecidesAtHeadersWithNoBodyRequested() {
        for ct in ["application/octet-stream", "application/zip", "application/vnd.android.package-archive",
                   "text/html; charset=utf-8", "image/png", "text/plainx", "Application/PDF"] {
            var f = DynamicFetch()
            XCTAssertEqual(f.room, 0, "chưa có header: chưa nhận body")
            XCTAssertEqual(f.handle(.headers(status: 200, contentType: ct)), .done(.url(remember: true), cancel: true), ct)
            XCTAssertEqual(f.room, 0, "không xin byte nào của body — \(ct)")
            XCTAssertEqual(f.received, 0, ct)
            XCTAssertEqual(f.handle(.bytes(65536)), .ignored, "dữ liệu còn trên đường tới sau khi huỷ")
            XCTAssertEqual(f.received, 0, ct)
        }
    }

    /// Mã ≠ 200, không phải HTTP, thiếu Content-Type: cũng dừng ở header nhưng KHÔNG nhớ (chưa chắc do link).
    func testOtherRefusalsAtHeadersAreNotRemembered() {
        let cases: [(Int?, String?)] = [(404, "text/plain"), (500, "application/json"), (403, "application/octet-stream"),
                                        (206, "text/plain"), (204, "text/plain"), (304, nil), (nil, nil), (nil, "text/plain"),
                                        (200, nil), (200, ""), (200, "  "), (200, "; charset=utf-8")]
        for (status, ct) in cases {
            var f = DynamicFetch()
            XCTAssertEqual(f.handle(.headers(status: status, contentType: ct)), urlOnce,
                           "\(status.map(String.init) ?? "nil") \(ct ?? "nil")")
            XCTAssertEqual(f.room, 0)
        }
    }

    /// Chữ: đọc tới maxBytes + 1 (byte dư để biết đã cắt) rồi huỷ phần còn lại.
    func testTextAnswerStopsAfterMaxBytesPlusOne() {
        let limit = DynamicSnippets.maxBytes + 1
        for ct in ["text/plain", "Text/Plain; charset=UTF-8", "application/json", "text/json"] {
            var f = DynamicFetch()
            XCTAssertEqual(f.limit, limit)
            XCTAssertEqual(f.handle(.headers(status: 200, contentType: ct)), .proceed, ct)
            XCTAssertEqual(f.room, limit)
            XCTAssertEqual(f.handle(.bytes(600)), .proceed)
            XCTAssertEqual(f.room, limit - 600)
            XCTAssertEqual(f.handle(.bytes(65536)), .done(.body, cancel: true), "đủ rồi: huỷ phần còn lại")
            XCTAssertEqual(f.received, limit, "không đếm (và không giữ) quá giới hạn")
            XCTAssertEqual(f.room, 0)
            XCTAssertEqual(f.handle(.bytes(65536)), .ignored)
            XCTAssertEqual(f.handle(.finished), .ignored)
            XCTAssertEqual(f.received, limit)
        }
        // Vừa đúng maxBytes rồi hết: chưa tới giới hạn ⇒ chờ "xong", không cần huỷ.
        var exact = DynamicFetch()
        XCTAssertEqual(exact.handle(.headers(status: 200, contentType: "text/plain")), .proceed)
        XCTAssertEqual(exact.handle(.bytes(DynamicSnippets.maxBytes)), .proceed)
        XCTAssertEqual(exact.room, 1)
        XCTAssertEqual(exact.handle(.finished), .done(.body, cancel: false))
        // Câu trả lời ngắn, cả câu rỗng.
        var short = DynamicFetch()
        XCTAssertEqual(short.handle(.headers(status: 200, contentType: "application/json")), .proceed)
        XCTAssertEqual(short.handle(.bytes(6)), .proceed)
        XCTAssertEqual(short.handle(.finished), .done(.body, cancel: false))
        var empty = DynamicFetch()
        XCTAssertEqual(empty.handle(.headers(status: 200, contentType: "text/plain")), .proceed)
        XCTAssertEqual(empty.handle(.finished), .done(.body, cancel: false))
    }

    /// Hết hạn ở bất kỳ lúc nào: chèn link MỘT lần, huỷ lượt tải; sự kiện tới sau bị bỏ qua.
    func testDeadlineInsertsLinkOnce() {
        let text = DynamicFetch.Event.headers(status: 200, contentType: "text/plain")
        let before: [[DynamicFetch.Event]] = [
            [],                                   // chưa có header (máy chủ im lặng)
            [text],                               // có header, chưa có body
            [text, .bytes(10), .bytes(500)],      // body nhỏ giọt
        ]
        let late: [DynamicFetch.Event] = [text, .bytes(2000), .finished, .failed, .deadline]
        for events in before {
            var f = DynamicFetch()
            for e in events { XCTAssertEqual(f.handle(e), .proceed) }
            XCTAssertEqual(f.handle(.deadline), urlOnce)
            for e in late { XCTAssertEqual(f.handle(e), .ignored, "\(e) sau khi đã hết hạn") }
        }
        // Đã quyết định xong thì hết hạn tới sau không chèn thêm.
        var done = DynamicFetch()
        _ = done.handle(text)
        _ = done.handle(.bytes(5))
        XCTAssertEqual(done.handle(.finished), .done(.body, cancel: false))
        XCTAssertEqual(done.handle(.deadline), .ignored)
    }

    /// Lỗi mạng / bị chặn mạng (không Full Access) / kết thúc mà không có header: chèn link, không nhớ, không cần huỷ.
    func testFailureInsertsLinkWithoutCancel() {
        let text = DynamicFetch.Event.headers(status: 200, contentType: "text/plain")
        var f = DynamicFetch()
        XCTAssertEqual(f.handle(.failed), .done(.url(remember: false), cancel: false))
        var midway = DynamicFetch()
        _ = midway.handle(text)
        _ = midway.handle(.bytes(100))
        XCTAssertEqual(midway.handle(.failed), .done(.url(remember: false), cancel: false), "đứt giữa chừng: không chèn nửa câu")
        var noHeaders = DynamicFetch()
        XCTAssertEqual(noHeaders.handle(.finished), .done(.url(remember: false), cancel: false))
        var bytesFirst = DynamicFetch()
        XCTAssertEqual(bytesFirst.handle(.bytes(10)), urlOnce, "body trước header: không tin")
        var twice = DynamicFetch()
        _ = twice.handle(text)
        XCTAssertEqual(twice.handle(.headers(status: 200, contentType: "application/zip")), urlOnce, "header lần hai: không nhớ")
    }

    /// Đúng-một-lần: với MỌI thứ tự sự kiện (dài tới 5), có nhiều nhất một quyết định, trước nó toàn "tiếp tục",
    /// sau nó toàn "bỏ qua"; và hễ có sự kiện kết thúc (xong / lỗi / hết hạn) thì chắc chắn đã có quyết định —
    /// không chèn hai lần, không lượt chạm nào mất.
    func testExactlyOneDecisionWhateverTheOrderOfEvents() {
        let alphabet: [DynamicFetch.Event] = [
            .headers(status: 200, contentType: "text/plain"), .headers(status: 200, contentType: "application/zip"),
            .headers(status: 404, contentType: "text/plain"), .bytes(400), .bytes(5000), .finished, .failed, .deadline,
        ]
        var checked = 0
        var bad: [String] = []
        func walk(_ prefix: [DynamicFetch.Event]) {
            if !prefix.isEmpty {
                var f = DynamicFetch()
                let steps = prefix.map { f.handle($0) }
                let at = steps.firstIndex { if case .done = $0 { return true } else { return false } }
                var ok = f.received <= f.limit
                if let at {
                    ok = ok && steps[..<at].allSatisfy { $0 == .proceed } && steps[(at + 1)...].allSatisfy { $0 == .ignored }
                } else {
                    ok = ok && steps.allSatisfy { $0 == .proceed }
                        && !prefix.contains { $0 == .finished || $0 == .failed || $0 == .deadline }
                }
                if !ok, bad.count < 5 { bad.append("\(prefix) ⇒ \(steps)") }
                checked += 1
            }
            if prefix.count < 5 { for e in alphabet { walk(prefix + [e]) } }
        }
        walk([])
        XCTAssertEqual(bad, [])
        XCTAssertEqual(checked, 8 + 64 + 512 + 4096 + 32768)
    }

    /// Quyết định ⇒ chữ chèn: body đã giữ đi qua DynamicSnippets.body (cắt ở ranh giới UTF-8, rỗng / nhị phân ⇒ link).
    func testInsertFromOutcome() {
        XCTAssertEqual(DynamicSnippets.insert(.body, data: Data("25.400 ₫\n".utf8)), .text("25.400 ₫"))
        XCTAssertEqual(DynamicSnippets.insert(.body, data: Data()), .url(remember: false))
        XCTAssertEqual(DynamicSnippets.insert(.body, data: Data(" \n".utf8)), .url(remember: false))
        XCTAssertEqual(DynamicSnippets.insert(.body, data: Data([0x50, 0x4B, 0x03, 0x04, 0xFF, 0xFE])), .url(remember: false),
                       "tệp nhị phân khai nhầm là chữ: chèn link, và không nhớ (kiểu nội dung nói là chữ)")
        // 1001 byte giữ lại, byte 1000–1002 của câu trả lời là "₫": cắt về 999 chữ "a", không ra ký tự thay thế.
        let cut = Data((String(repeating: "a", count: 999) + "₫").utf8.prefix(DynamicSnippets.maxBytes + 1))
        XCTAssertEqual(cut.count, DynamicSnippets.maxBytes + 1)
        XCTAssertEqual(DynamicSnippets.insert(.body, data: cut), .text(String(repeating: "a", count: 999)))
        XCTAssertEqual(DynamicSnippets.insert(.url(remember: true), data: Data("x".utf8)), .url(remember: true))
        XCTAssertEqual(DynamicSnippets.insert(.url(remember: false), data: Data("x".utf8)), .url(remember: false))
    }

    /// Chạy một lượt tải giả qua bộ quyết định tới khi có kết quả.
    private func outcome(_ events: [DynamicFetch.Event], body: String = "") -> DynamicInsert? {
        var f = DynamicFetch()
        for e in events {
            if case let .done(o, _) = f.handle(e) { return DynamicSnippets.insert(o, data: Data(body.utf8)) }
        }
        return nil
    }

    /// Bộ nhớ link: CHỈ giữ trường hợp "200 + kiểu nội dung không phải chữ"; có trần, đầy thì bỏ link cũ nhất.
    func testLinkMemoryHoldsOnlyOKNonTextLinksAndIsBounded() {
        var m = DynamicLinkMemory()
        let file = "https://example.com/releases/download/v1/app.ipa"
        XCTAssertFalse(m.contains(file))

        let text = DynamicFetch.Event.headers(status: 200, contentType: "text/plain")
        let notRemembered: [(String, [DynamicFetch.Event], String)] = [
            ("404", [.headers(status: 404, contentType: "application/octet-stream")], ""),
            ("500", [.headers(status: 500, contentType: "text/html")], ""),
            ("loi-mang", [.failed], ""),
            ("het-han-truoc-header", [.deadline], ""),
            ("het-han-giua-body", [text, .bytes(3), .deadline], "abc"),
            ("thieu-content-type", [.headers(status: 200, contentType: nil)], ""),
            ("chu", [text, .bytes(6), .finished], "25.400"),
            ("chu-dai-bi-cat", [.headers(status: 200, contentType: "application/json"), .bytes(5000)],
             String(repeating: "a", count: 1001)),
            ("chu-rong", [text, .finished], ""),
            ("dut-giua-chung", [text, .bytes(3), .failed], "abc"),
        ]
        for (name, events, body) in notRemembered {
            let url = "https://example.com/\(name)"
            let result = outcome(events, body: body)
            XCTAssertNotNil(result, name)
            if let result { m.note(url, result) }
            XCTAssertFalse(m.contains(url), "không được nhớ: \(name)")
        }
        XCTAssertTrue(m.links.isEmpty)

        let result = outcome([.headers(status: 200, contentType: "application/octet-stream")])
        XCTAssertEqual(result, .url(remember: true))
        if let result { m.note(file, result); m.note(file, result) }
        XCTAssertEqual(m.links, [file], "nhớ một lần, không lặp")
        XCTAssertTrue(m.contains(file))
        XCTAssertFalse(m.contains(file + "?v=2"), "khoá là nguyên văn mẫu câu")
        m.note(file, .text("25.400"))
        m.note(file, .url(remember: false))
        XCTAssertTrue(m.contains(file), "kết quả khác không xoá link đã nhớ")

        let cap = DynamicLinkMemory.capacity
        for i in 0..<100 { m.note("https://example.com/f\(i).zip", .url(remember: true)) }
        XCTAssertEqual(m.links.count, cap, "có trần")
        XCTAssertLessThanOrEqual(cap, 64, "bộ nhớ nhỏ")
        XCTAssertFalse(m.contains(file), "đầy ⇒ bỏ link cũ nhất")
        XCTAssertFalse(m.contains("https://example.com/f\(99 - cap).zip"))
        XCTAssertTrue(m.contains("https://example.com/f\(100 - cap).zip"))
        XCTAssertTrue(m.contains("https://example.com/f99.zip"))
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

// MARK: - Lượt tải thật qua URLSession (DynamicPhraseFetch) với máy chủ giả

/// URLSession thật (phiên riêng chỉ có `PhraseStub`) — kiểm phần nối mạng: huỷ ở header, hạn cho cả lượt, đúng một lần.
final class DynamicPhraseFetchTests: XCTestCase {
    @MainActor final class Results { var got: [DynamicInsert] = [] }
    private var session: URLSession!

    override func setUp() {
        super.setUp()
        PhraseStub.reset()
        let cfg = URLSessionConfiguration.ephemeral
        cfg.protocolClasses = [PhraseStub.self]
        session = URLSession(configuration: cfg)
    }

    override func tearDown() {
        session.invalidateAndCancel()
        session = nil
        PhraseStub.reset()
        super.tearDown()
    }

    /// Bắt đầu một lượt tải rồi chờ kết quả đầu tiên (tối đa `wait` giây).
    @MainActor private func fetch(_ url: String, timeout: TimeInterval = 30, wait: TimeInterval = 15) -> Results {
        let results = Results()
        DynamicPhraseFetch.start(URL(string: url)!, session: session, timeout: timeout) { results.got.append($0) }
        let end = Date().addingTimeInterval(wait)
        while results.got.isEmpty, Date() < end { KeyboardBenchTests.spin(0.01) }
        return results
    }

    @MainActor private func waitStopped(_ url: String, timeout: TimeInterval = 5) -> Bool {
        let end = Date().addingTimeInterval(timeout)
        while !PhraseStub.seen(url).stopped, Date() < end { KeyboardBenchTests.spin(0.01) }
        return PhraseStub.seen(url).stopped
    }

    /// Tệp 128 MB kiểu nhị phân, phát trong ≥ 4 giây, hạn 30 giây: kết quả phải tới từ HEADER (không phải từ hạn,
    /// không phải vì đã tải xong), lượt tải bị huỷ khi phần lớn tệp chưa hề được phát.
    @MainActor func testHugeNonTextResponseIsCancelledAtHeaders() {
        let url = PhraseStub.url("huge.bin")
        let route = PhraseStub.Route(headers: ["Content-Type": "application/octet-stream"],
                                     chunk: Data(count: 64 * 1024), chunks: 2000, interval: 0.002)
        PhraseStub.set(url, route)
        let started = Date()
        let results = fetch(url)
        XCTAssertEqual(results.got, [.url(remember: true)])
        XCTAssertLessThan(Date().timeIntervalSince(started), 3, "kết quả phải tới ngay khi có header")
        XCTAssertFalse(PhraseStub.seen(url).finished)
        XCTAssertTrue(waitStopped(url), "lượt tải không bị huỷ")
        let seen = PhraseStub.seen(url)
        XCTAssertFalse(seen.finished, "tệp vẫn được tải hết")
        XCTAssertLessThan(seen.sent, route.totalBytes / 2, "huỷ quá muộn: đã phát \(seen.sent) byte")
        KeyboardBenchTests.spin(0.3)
        XCTAssertEqual(results.got.count, 1, "chỉ báo kết quả MỘT lần")
    }

    /// Máy chủ không bao giờ trả lời: hết hạn ⇒ chèn link đúng một lần, lượt tải bị huỷ.
    @MainActor func testDeadlineInsertsLinkOnceWhenServerNeverAnswers() {
        let url = PhraseStub.url("silent")
        PhraseStub.set(url, .init(hang: true))
        let results = fetch(url, timeout: 0.3)
        XCTAssertEqual(results.got, [.url(remember: false)])
        XCTAssertTrue(waitStopped(url), "lượt tải không bị huỷ khi hết hạn")
        KeyboardBenchTests.spin(0.5)
        XCTAssertEqual(results.got, [.url(remember: false)], "huỷ xong không được báo thêm lần nữa")
    }

    /// Chữ nhỏ giọt đều (1 byte / 50 ms, không bao giờ "lặng" đủ lâu): hạn tính cho CẢ lượt nên vẫn cắt,
    /// chèn link chứ không chèn nửa câu, và không chờ 10 giây cho tới khi máy chủ phát xong.
    @MainActor func testDeadlineCoversTheWholeFetchNotJustIdleTime() {
        let url = PhraseStub.url("drip.txt")
        PhraseStub.set(url, .init(headers: ["Content-Type": "text/plain"], chunk: Data("a".utf8), chunks: 200, interval: 0.05))
        let started = Date()
        let results = fetch(url, timeout: 0.4)
        XCTAssertEqual(results.got, [.url(remember: false)])
        XCTAssertLessThan(Date().timeIntervalSince(started), 5)
        XCTAssertTrue(waitStopped(url))
        XCTAssertFalse(PhraseStub.seen(url).finished)
        KeyboardBenchTests.spin(0.5)
        XCTAssertEqual(results.got.count, 1)
    }

    /// Hai lượt cùng lúc tới cùng một link: mỗi lượt báo đúng một kết quả của riêng nó.
    @MainActor func testConcurrentFetchesEachReportOnce() {
        let url = PhraseStub.url("gold")
        PhraseStub.set(url, .init(headers: ["Content-Type": "application/json"], chunk: Data("84,5".utf8), chunks: 1))
        let a = Results(), b = Results()
        DynamicPhraseFetch.start(URL(string: url)!, session: session, timeout: 30) { a.got.append($0) }
        DynamicPhraseFetch.start(URL(string: url)!, session: session, timeout: 30) { b.got.append($0) }
        let end = Date().addingTimeInterval(15)
        while a.got.isEmpty || b.got.isEmpty, Date() < end { KeyboardBenchTests.spin(0.01) }
        KeyboardBenchTests.spin(0.3)
        XCTAssertEqual(a.got, [.text("84,5")])
        XCTAssertEqual(b.got, [.text("84,5")])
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
