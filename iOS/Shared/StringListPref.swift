// Danh sách chuỗi ngắn do người dùng tự nhập, lưu trong App Group dưới dạng MỘT chuỗi JSON
// mảng ("[\"★\",\"→\"]") để sao lưu / đồng bộ chép nguyên như các setting chuỗi khác.
// Dùng cho: ký tự của tôi trong bảng emoji (CustomSymbols) và các ngôn ngữ dịch chọn nhanh
// (TranslatePrefs.extraTargets). Song sinh Android StringListPref.
import Foundation

enum StringListPref {
    /// Bỏ khoảng trắng hai đầu, bỏ mục rỗng / trùng / quá dài, cắt còn `maxItems` mục đầu.
    static func clean(_ items: [String], maxItems: Int, maxLength: Int) -> [String] {
        var seen = Set<String>()
        var out: [String] = []
        for raw in items {
            let s = raw.trimmingCharacters(in: .whitespacesAndNewlines)
            guard !s.isEmpty, s.count <= maxLength, seen.insert(s).inserted else { continue }
            out.append(s)
            if out.count == maxItems { break }
        }
        return out
    }

    /// Chuỗi lưu → danh sách đã làm sạch; nil / hỏng ⇒ rỗng.
    static func decode(_ json: String?, maxItems: Int, maxLength: Int) -> [String] {
        guard let data = json?.data(using: .utf8),
              let arr = try? JSONSerialization.jsonObject(with: data) as? [Any] else { return [] }
        return clean(arr.compactMap { $0 as? String }, maxItems: maxItems, maxLength: maxLength)
    }

    /// Danh sách → chuỗi lưu chuẩn (đã làm sạch).
    static func encode(_ items: [String], maxItems: Int, maxLength: Int) -> String {
        let c = clean(items, maxItems: maxItems, maxLength: maxLength)
        guard let data = try? JSONSerialization.data(withJSONObject: c, options: [.withoutEscapingSlashes]),
              let s = String(data: data, encoding: .utf8) else { return "[]" }
        return s
    }

    /// Chuẩn hoá chuỗi nhận từ sao lưu / iCloud; nil = không phải mảng JSON.
    static func normalize(_ json: String, maxItems: Int, maxLength: Int) -> String? {
        guard let data = json.data(using: .utf8),
              (try? JSONSerialization.jsonObject(with: data)) is [Any] else { return nil }
        return encode(decode(json, maxItems: maxItems, maxLength: maxLength), maxItems: maxItems, maxLength: maxLength)
    }
}

/// "Ký tự của tôi": emoji / ký tự đặc biệt / kaomoji người dùng tự thêm, hiện thành nhóm đầu
/// của tab ký tự đặc biệt trong bảng emoji. Có trong sao lưu.
enum CustomSymbols {
    static let key = "customSymbols"
    static let maxItems = 60
    static let maxLength = 40

    static func load(_ d: UserDefaults?) -> [String] {
        StringListPref.decode(d?.string(forKey: key), maxItems: maxItems, maxLength: maxLength)
    }
    static func save(_ items: [String], _ d: UserDefaults?) {
        d?.set(StringListPref.encode(items, maxItems: maxItems, maxLength: maxLength), forKey: key)
    }
    /// Thêm `text` vào CUỐI danh sách; false nếu rỗng / quá dài / đã có / đầy.
    static func adding(_ text: String, to items: [String]) -> [String]? {
        let out = StringListPref.clean(items + [text], maxItems: maxItems, maxLength: maxLength)
        return out.count > items.count ? out : nil
    }
}
