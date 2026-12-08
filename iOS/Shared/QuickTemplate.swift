// Thêm mẫu câu NGAY TRÊN BÀN PHÍM (không mở app) — phần THUẦN, dùng chung bàn phím + test.
// Hai lối vào: ô "+" cuối lưới mẫu câu (☰) và giữ một dòng trong bảng clipboard
// ("Lưu thành mẫu câu"). Song sinh Android `Templates.quickSource` / `quickAdd` / `clipSource`
// (android/keyboard/.../Templates.kt) — cùng thứ tự nguồn, cùng câu báo.
// Làm việc trên đúng định dạng App Group "userTemplates" ([["label": …, "text": …]]) mà app
// (tab Mẫu Câu) và bàn phím cùng đọc. Chỉ chạy khi chạm — không đụng đường gõ.
import Foundation

enum QuickTemplate {
    /// Nguồn dài hơn ⇒ bỏ qua (cùng trần Android `Templates.IMPORT_MAX_CHARS`).
    static let maxChars = 2000

    /// Nguồn theo thứ tự: chữ đang chọn trong ô, rồi `clip()` (mục clipboard mới nhất). `clip`
    /// gọi LƯỜI — chỉ khi không có vùng chọn dùng được. Rỗng / quá `maxChars` ⇒ bỏ nguồn đó.
    static func source(selection: String?, clip: () -> String?) -> String? {
        func ok(_ s: String?) -> String? {
            guard let t = s?.trimmingCharacters(in: .whitespacesAndNewlines),
                  !t.isEmpty, t.count <= maxChars else { return nil }
            return t
        }
        return ok(selection) ?? ok(clip())
    }

    /// Mục clipboard mới nhất dùng được làm mẫu: bỏ mục "trông như bí mật". `items` theo thứ tự
    /// bảng (ghim trên) ⇒ chọn theo thời điểm copy, không theo vị trí.
    static func newestClip(_ items: [(text: String, at: TimeInterval, sensitive: Bool)]) -> String? {
        items.filter { !$0.sensitive }.max { $0.at < $1.at }?.text
    }

    /// Giữ một dòng bảng clipboard: mục bí mật ⇒ nil (không lưu, không cho giữ).
    static func clipSource(text: String, sensitive: Bool) -> String? {
        sensitive ? nil : source(selection: text) { nil }
    }

    /// Thêm `source` vào cuối, không label. Trả (danh sách mới — nil = không ghi, câu báo ngắn
    /// cho thanh gợi ý). Trùng theo câu (String == ⇒ NFC ≡ NFD, như TemplateEdit.add).
    static func add(_ current: [[String: String]], source: String?) -> (list: [[String: String]]?, message: String) {
        guard let s = source?.trimmingCharacters(in: .whitespacesAndNewlines), !s.isEmpty else {
            return (nil, L("Chọn chữ hoặc copy trước để thêm mẫu câu"))
        }
        if let i = current.firstIndex(where: { $0["text"]?.trimmingCharacters(in: .whitespacesAndNewlines) == s }) {
            return (nil, L("Mẫu câu đã có (dòng %@)", i + 1))
        }
        return (current + [["label": "", "text": s]], L("Đã thêm mẫu câu"))
    }

    /// Danh sách hiện tại trong App Group; chưa tự chỉnh (nil) ⇒ mặc định đang hiện trên bàn phím
    /// (`defaults`) — thêm vào đó chứ không thay cả danh sách bằng một mục.
    static func current(stored: [[String: String]]?, defaults: [(label: String, text: String)]) -> [[String: String]] {
        stored ?? defaults.map { ["label": $0.label, "text": $0.text] }
    }
}
