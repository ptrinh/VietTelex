// Mẫu câu động có sẵn (tỷ giá, giá vàng) + phần thuần của đường fetch — dùng chung
// app, bàn phím và test. Bản Android: android/keyboard/.../Templates.kt (cùng hành vi).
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
        guard let raw = contentType?.split(separator: ";").first else { return false }
        let type = raw.trimmingCharacters(in: .whitespaces).lowercased()
        return type == "text/plain" || type == "text/json" || type == "application/json"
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
