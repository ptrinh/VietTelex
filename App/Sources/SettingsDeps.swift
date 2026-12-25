import Foundation

/// Ẩn theo mục cha (SETTINGS-CLEANUP-SPEC §0.4, bảng §6 — 06/11/2026). Mục con nằm NGAY DƯỚI mục cha
/// (cùng nhóm) ⇒ ẨN khi cha tắt / chọn giá trị làm nó vô tác dụng; bật lại cha là hiện ngay tại chỗ.
/// Chỉ hiển thị: không đổi key, không đổi giá trị đã lưu, engine không đổi. Song sinh iOS
/// `SettingsDeps` (iOS/Shared/MixedTypingUI.swift).
enum SettingsDeps {

    // MARK: Kiểu gõ › Nâng cao (ngay dưới bộ chọn Telex/VNI)

    enum StyleRow: CaseIterable, Equatable {
        case simpleTelex, freeMarking, quickTelex, consonantShorthand, modern, teencode, autoCircumflex, bracket, reEdit, layout
    }

    /// VNI ⇒ ẩn Telex đơn giản, Bỏ dấu tự do, Gõ nhanh (chỉ chạy trong parseStep của Telex).
    /// Teencode (bộ kiểm âm tiết không chặn VNI) và Phím ngoặc (kiểm trước nhánh VNI) chạy cả ở
    /// VNI ⇒ luôn hiện (trước đây làm mờ nhầm "Chỉ áp dụng cho Telex"). Tự thêm dấu mũ là bước
    /// hiển thị (render), không phụ thuộc kiểu gõ ⇒ cũng luôn hiện.
    static let telexOnlyStyleRows: Set<StyleRow> = [.simpleTelex, .freeMarking, .quickTelex]

    static func styleRows(vniMode: Bool) -> [StyleRow] {
        vniMode ? StyleRow.allCases.filter { !telexOnlyStyleRows.contains($0) } : StyleRow.allCases
    }

    // MARK: Gợi ý & công cụ › gợi ý từ (theo "Show inline predictive text" của macOS)

    /// Gợi ý từ không có công tắc riêng trong VietTelex: chạy theo cài đặt hệ thống
    /// (SystemInlinePrediction). Dòng này cho thấy trạng thái đang đọc được + nút Mở….
    static let predictionTitle = "Word suggestions"
    static let predictionOnCaption = "On — follows “Show inline predictive text” in macOS keyboard settings."
    static let predictionOffCaption = "Off in macOS. Click Open… and turn on “Show inline predictive text”."
    static let learnOffCaption = "Not running: macOS inline predictive text is off (see Word suggestions above)."
    static let learnOnCaption = "Learns words you type often; stays on this Mac. Needs macOS inline predictive text."

    static func predictionCaption(systemOn: Bool) -> String { systemOn ? predictionOnCaption : predictionOffCaption }

    /// "Học từ bạn gõ" chỉ chạy khi gợi ý từ chạy (learnGate của controller) ⇒ macOS tắt thì làm
    /// mờ dòng này và thay chú thích bằng lý do. Giá trị đã lưu không đổi.
    static func learnEnabled(systemPredictionOn: Bool) -> Bool { systemPredictionOn }
    static func learnCaption(systemOn: Bool) -> String { systemOn ? learnOnCaption : learnOffCaption }

    // MARK: Gõ lẫn tiếng Anh › Nâng cao (VNI ⇒ cả nhóm ẩn: OnboardingLogic.mixedRows)

    enum MixedAdvancedRow: CaseIterable, Equatable {
        case autoRestore, collision, context, retro, frequency
    }

    /// Tắt Tự khôi phục ⇒ ẩn "Khi từ vừa Anh vừa Việt" và "Đoán từ trùng theo tần suất" (cả hai chỉ
    /// quyết định khôi phục hay không). Tắt Quyết định theo ngữ cảnh ⇒ ẩn "Tự sửa từ phía trước" và
    /// "Đoán từ trùng theo tần suất" (engine retroactiveEnglishActive cần ngữ cảnh).
    static func mixedAdvancedRows(autoRestore: Bool, contextualEnglish: Bool) -> [MixedAdvancedRow] {
        MixedAdvancedRow.allCases.filter {
            switch $0 {
            case .autoRestore, .context: return true
            case .collision: return autoRestore
            case .retro: return contextualEnglish
            case .frequency: return autoRestore && contextualEnglish
            }
        }
    }
}
