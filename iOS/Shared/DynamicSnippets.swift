// Mẫu câu động có sẵn (tỷ giá, giá vàng) + phần thuần của đường fetch (đọc body, bộ quyết định
// theo sự kiện `DynamicFetch`, bộ nhớ link không phải mẫu động) — dùng chung app, bàn phím và test.
// Bản Android: android/keyboard/.../Templates.kt (cùng hành vi).
import Foundation

/// "Gửi kèm biểu tượng" (#231, App Group "templatesSendLabel", mặc định TẮT): chữ chèn khi chạm một mẫu câu.
/// Song sinh Android Templates.insertText / isEmojiLabel — sửa cả hai.
enum TemplateSend {
    static let key = "templatesSendLabel"

    /// Bật + nhãn chỉ gồm emoji (`isEmojiLabel`) ⇒ "nhãn + một dấu cách + câu" ("👋 Chào buổi sáng"). Nhãn chữ /
    /// nhãn lẫn chữ ("Ig😊") / không nhãn / mẫu động (https:// — chèn nội dung tải về hoặc chính URL) ⇒ y như tắt:
    /// đúng `text`. Tắt ⇒ trả ngay text (một phép so, không duyệt nhãn, không tạo chuỗi).
    static func text(label: String, text: String, sendLabel: Bool) -> String {
        guard sendLabel, !text.hasPrefix("https://") else { return text }
        let l = label.trimmingCharacters(in: .whitespacesAndNewlines)
        return isEmojiLabel(l) ? l + " " + text : text
    }

    /// Nhãn "chỉ gồm emoji": có ít nhất một ký tự hình (`isPictograph`) hoặc phím số emoji (1️⃣ = chữ số / # / *
    /// + U+FE0F? + U+20E3), còn lại chỉ là phần ghép của emoji — ZWJ U+200D (👨‍👩‍👧), U+FE0F (❤️), thẻ cờ vùng
    /// U+E0020…E007F — hoặc dấu cách giữa hai emoji. Tông da và cờ quốc gia nằm sẵn trong dải hình.
    /// Bảng dải cố định (không hỏi bảng Unicode của máy) ⇒ iOS và Android trả lời giống hệt nhau.
    static func isEmojiLabel(_ label: String) -> Bool {
        let u = Array(label.unicodeScalars)
        var bases = 0
        for (i, s) in u.enumerated() {
            let cp = s.value
            if isPictograph(cp) { bases += 1; continue }
            switch cp {
            case 0x200D, 0xFE0F, 0x20, 0xE0020...0xE007F: continue
            case 0x20E3: continue                      // đã tính ở chữ số đứng trước; đứng lẻ ⇒ bases vẫn 0
            case 0x30...0x39, 0x23, 0x2A:              // phím số: chỉ tính khi theo sau là (FE0F) 20E3
                let next: UInt32 = i + 1 < u.count ? u[i + 1].value : 0
                let next2: UInt32 = i + 2 < u.count ? u[i + 2].value : 0
                guard next == 0x20E3 || (next == 0xFE0F && next2 == 0x20E3) else { return false }
                bases += 1
            default: return false
            }
        }
        return bases > 0
    }

    /// Dải ký tự hình: emoji mặt phẳng 1 (kể cả cờ, tông da), ký hiệu & dingbat, hình khối, mũi tên emoji.
    static func isPictograph(_ cp: UInt32) -> Bool {
        switch cp {
        case 0x1F000...0x1FAFF, 0x2600...0x27BF, 0x2B00...0x2BFF, 0x2300...0x23FF, 0x25A0...0x25FF,
             0x2194...0x2199, 0x21A9, 0x21AA, 0x2934, 0x2935: return true
        default: return false
        }
    }
}

enum DynamicSnippets {
    /// Bốn mẫu động có sẵn — cùng thứ tự/nội dung với cuối ios-mau-cau.yml.
    static let builtins: [(label: String, text: String)] = [
        ("💵❓", "https://viettelex.com/api/usd"),
        ("💸❓", "https://viettelex.com/api/usd-tudo"),
        ("🟡❓", "https://viettelex.com/api/vang"),
        ("🪙❓", "https://viettelex.com/api/btc"),
    ]

    /// Cờ App Group: đã chạy migration "thêm mẫu động có sẵn vào danh sách đã tự chỉnh".
    static let migrationKey = "dynamicSnippetsMigrated1"
    static let storeKey = "userTemplates"

    /// Phần thuần của migration MỘT LẦN. `raw` = App Group "userTemplates" (nil = chưa tự
    /// chỉnh ⇒ đang dùng mặc định từ YAML, đã có sẵn các mẫu này). Trả danh sách mới cần ghi,
    /// hoặc nil = không đổi danh sách. Caller luôn ghi cờ sau khi gọi (kể cả nil) để lần sau
    /// không chạy lại — người dùng xoá mẫu sau đó thì không bao giờ bị thêm lại.
    static func migrated(_ raw: [[String: String]]?, alreadyRan: Bool) -> [[String: String]]? {
        guard !alreadyRan, var list = raw else { return nil }
        let have = Set(list.compactMap { $0["text"]?.trimmingCharacters(in: .whitespacesAndNewlines) })
        var changed = false
        for b in builtins where !have.contains(b.text) {
            list.append(["label": b.label, "text": b.text])
            changed = true
        }
        return changed ? list : nil
    }

    /// Chạy migration trên UserDefaults (App Group). Rẻ khi đã chạy: một lần đọc bool.
    static func migrateIfNeeded(_ d: UserDefaults?) {
        guard let d, !d.bool(forKey: migrationKey) else { return }
        let raw = d.array(forKey: storeKey) as? [[String: String]]
        if d.object(forKey: storeKey) != nil, raw == nil {
            // Dữ liệu lạ (không phải [[String: String]]) — không đụng, cũng không đánh dấu.
            return
        }
        if let next = migrated(raw, alreadyRan: false) { d.set(next, forKey: storeKey) }
        d.set(true, forKey: migrationKey)
    }

    // MARK: fetch

    /// Hạn cho CẢ lượt tải (từ lúc chạm tới lúc chèn), không chỉ khoảng lặng giữa hai gói: quá hạn ⇒ chèn URL.
    static let fetchTimeout: TimeInterval = 4
    static let maxBytes = 1000

    /// Nội dung chèn cho mẫu động: chỉ khi HTTP 200; giải mã UTF-8 tường minh trên ≤ 1000
    /// byte đầu, lùi về ranh giới ký tự (không cắt đôi "₫"/chữ có dấu thành "�"); trim.
    /// nil ⇒ caller chèn chính URL (lỗi mạng, timeout, mã ≠ 200, body rỗng, không phải UTF-8).
    static func body(data: Data?, statusCode: Int?) -> String? {
        guard let data, statusCode == 200 else { return nil }
        var bytes = [UInt8](data.prefix(maxBytes))
        if data.count > maxBytes { bytes = trimToUTF8Boundary(bytes) }
        // Không phải UTF-8 hợp lệ (tệp nhị phân…) ⇒ nil: chèn chính URL, không chèn rác (#222).
        guard let s = String(bytes: bytes, encoding: .utf8) else { return nil }
        let t = s.trimmingCharacters(in: .whitespacesAndNewlines)
        return t.isEmpty ? nil : t
    }

    /// Như trên, thêm điều kiện kiểu nội dung (#222): mẫu là link tới tệp/trang web (ipa, apk,
    /// html…) phải chèn chính link, không chèn nội dung tải về.
    static func body(data: Data?, statusCode: Int?, contentType: String?) -> String? {
        guard isInsertable(contentType: contentType) else { return nil }
        return body(data: data, statusCode: statusCode)
    }

    /// Chỉ văn bản thuần và JSON mới là "mẫu động": text/plain, text/json, application/json
    /// (bỏ tham số như "; charset=utf-8", không phân biệt hoa thường). Thiếu header ⇒ false.
    static func isInsertable(contentType: String?) -> Bool {
        guard let type = mediaType(contentType) else { return false }
        return type == "text/plain" || type == "text/json" || type == "application/json"
    }

    /// Kiểu nội dung đã chuẩn hoá ("text/plain; charset=utf-8" ⇒ "text/plain"); thiếu header / header trống ⇒ nil.
    static func mediaType(_ contentType: String?) -> String? {
        guard let raw = contentType?.split(separator: ";", omittingEmptySubsequences: false).first else { return nil }
        let type = raw.trimmingCharacters(in: .whitespaces).lowercased()
        return type.isEmpty ? nil : type
    }

    /// Bỏ chuỗi UTF-8 dở dang ở cuối (byte đầu ký tự nhiều byte mà thiếu byte tiếp theo).
    static func trimToUTF8Boundary(_ b: [UInt8]) -> [UInt8] {
        var i = b.count
        var cont = 0
        while i > 0, cont < 3, b[i - 1] & 0xC0 == 0x80 { i -= 1; cont += 1 }
        guard i > 0 else { return b }
        let lead = b[i - 1]
        let need: Int
        if lead & 0x80 == 0 { return b }               // ASCII cuối: đủ
        else if lead & 0xE0 == 0xC0 { need = 1 }
        else if lead & 0xF0 == 0xE0 { need = 2 }
        else if lead & 0xF8 == 0xF0 { need = 3 }
        else { return b }
        return cont >= need ? b : Array(b[..<(i - 1)])
    }
}

// MARK: - Bộ quyết định của một lượt tải mẫu động (#222)

/// Chữ sẽ chèn sau một lượt tải: nội dung tải về, hoặc chính URL.
enum DynamicInsert: Equatable {
    case text(String)
    /// `remember` = lý do thuộc về chính link (trả 200 nhưng kiểu nội dung không phải chữ: tệp, trang web)
    /// ⇒ lần chạm sau khỏi hỏi mạng (`DynamicLinkMemory`).
    case url(remember: Bool)
}

/// Phần THUẦN của một lượt tải: nhận từng sự kiện mạng theo đúng thứ tự xảy ra, trả việc phải làm.
/// Quyết định ngay ở header — mã ≠ 200 hay kiểu nội dung không chèn được ⇒ huỷ, không đọc byte nào của body
/// (link tới tệp vài chục MB từng bị tải TRỌN rồi mới xem kiểu nội dung: chèn chậm vài giây, #222). Chữ thì
/// chỉ đọc tới `limit` byte (`maxBytes` + 1: byte dư cho `DynamicSnippets.body` biết đã cắt mà lùi về ranh
/// giới UTF-8) rồi huỷ phần còn lại. Sau khi đã quyết định, mọi sự kiện tới muộn (dữ liệu còn trên đường,
/// "đã huỷ", hết hạn) trả `.ignored` ⇒ mỗi lượt tải chèn ĐÚNG MỘT lần, bất kể thứ tự sự kiện.
/// Bên gọi phải đưa sự kiện vào tuần tự (bàn phím: tất cả trên main). Song sinh Android: VietTelexIME.onTemplate.
struct DynamicFetch {
    enum Event: Equatable {
        /// Header của câu trả lời cuối (sau chuyển hướng). `status` nil = không phải HTTP.
        case headers(status: Int?, contentType: String?)
        /// Thêm `n` byte body vừa tới.
        case bytes(Int)
        /// Truyền xong, không lỗi.
        case finished
        /// Lỗi mạng, hết giờ chờ gói, không có Full Access (iOS chặn mạng), bị huỷ.
        case failed
        /// Hết hạn của cả lượt tải (`DynamicSnippets.fetchTimeout`).
        case deadline
    }

    enum Outcome: Equatable {
        /// Chèn phần body đã giữ (≤ `limit` byte — `DynamicSnippets.insert` giải mã; rỗng / không phải UTF-8 ⇒ URL).
        case body
        case url(remember: Bool)
    }

    enum Step: Equatable {
        /// Chưa quyết định: chờ sự kiện kế.
        case proceed
        /// Đã quyết định. `cancel` = lượt tải còn chạy, phải huỷ.
        case done(Outcome, cancel: Bool)
        /// Đã quyết định từ trước: bỏ qua, không chèn gì nữa.
        case ignored
    }

    let limit: Int
    private(set) var received = 0
    private(set) var accepted = false
    private(set) var decided = false

    init(limit: Int = DynamicSnippets.maxBytes + 1) { self.limit = limit }

    /// Số byte body còn cần đọc — bên gọi không đọc / không giữ quá chừng đó. 0 khi chưa nhận header / đã quyết định.
    var room: Int { accepted && !decided ? limit - received : 0 }

    mutating func handle(_ event: Event) -> Step {
        guard !decided else { return .ignored }
        switch event {
        case let .headers(status, contentType):
            // Header lần hai (multipart…) hoặc mã ≠ 200: không phải mẫu động lúc này — không nhớ.
            guard !accepted, status == 200 else { return finish(.url(remember: false), cancel: true) }
            guard DynamicSnippets.isInsertable(contentType: contentType) else {
                // Thiếu Content-Type (hoặc để trống): không biết link là gì ⇒ không nhớ, lần sau hỏi lại.
                return finish(.url(remember: DynamicSnippets.mediaType(contentType) != nil), cancel: true)
            }
            accepted = true
            return .proceed
        case let .bytes(n):
            guard accepted else { return finish(.url(remember: false), cancel: true) }
            received += min(max(n, 0), limit - received)
            return received >= limit ? finish(.body, cancel: true) : .proceed
        case .finished:
            return finish(accepted ? .body : .url(remember: false), cancel: false)
        case .failed:
            return finish(.url(remember: false), cancel: false)
        case .deadline:
            return finish(.url(remember: false), cancel: true)
        }
    }

    private mutating func finish(_ outcome: Outcome, cancel: Bool) -> Step {
        decided = true
        return .done(outcome, cancel: cancel)
    }
}

extension DynamicSnippets {
    /// Kết quả của `DynamicFetch` ⇒ chữ chèn. `data` = phần body đã giữ (đã qua 200 + kiểu chèn được).
    static func insert(_ outcome: DynamicFetch.Outcome, data: Data) -> DynamicInsert {
        switch outcome {
        case let .url(remember): return .url(remember: remember)
        case .body: return body(data: data, statusCode: 200).map(DynamicInsert.text) ?? .url(remember: false)
        }
    }
}

/// Link "không phải mẫu động" đã gặp: trả 200 với kiểu nội dung không phải chữ (tệp phát hành, trang web…).
/// Lần chạm sau vào cùng mẫu chèn link NGAY, không hỏi mạng. Chỉ nằm trong RAM của tiến trình bàn phím, tối đa
/// `capacity` link (đầy ⇒ bỏ link cũ nhất), không ghi ra đĩa. KHÔNG nhớ lỗi mạng / hết hạn / mã ≠ 200 (trục
/// trặc nhất thời) và KHÔNG nhớ câu trả lời chữ (mẫu động phải tải mới mỗi lần chạm). Khoá = nguyên văn mẫu câu.
struct DynamicLinkMemory {
    static let capacity = 32
    private(set) var links: [String] = []

    func contains(_ url: String) -> Bool { links.contains(url) }

    /// Ghi nhận kết quả một lượt tải; chỉ `.url(remember: true)` mới được nhớ.
    mutating func note(_ url: String, _ result: DynamicInsert) {
        guard result == .url(remember: true), !links.contains(url) else { return }
        if links.count >= Self.capacity { links.removeFirst(links.count - Self.capacity + 1) }
        links.append(url)
    }
}
