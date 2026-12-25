// StrategyDiagnostics.swift
// Thông tin chẩn đoán "vì sao app này dùng cách gõ này" (dòng menu "Cách gõ: …").
//
// Trước 25/12/2026 bấm dòng menu đó vừa mở bảng cách gõ vừa LẶNG LẼ ghi đè clipboard của
// người dùng bằng thông tin chẩn đoán. Clipboard là của người dùng: chỉ được ghi khi họ
// bấm một nút nói rõ là sao chép. Nay:
//   • mở bảng  = `openModeTable` — chỉ chuyển chuỗi đã chụp sang cửa sổ Cài đặt;
//   • sao chép = `copy` — nút "Sao chép thông tin chẩn đoán" trong bảng (và dòng trạng
//     thái của menu, có hộp xác nhận).
// Mọi lần ghi đi qua `pasteboard` để test thay bằng pasteboard riêng (XCTest không được
// đụng clipboard thật của máy).

import AppKit

enum StrategyDiagnostics {
    /// Nơi thông tin chẩn đoán được sao chép tới. Test đặt một pasteboard tên riêng.
    nonisolated(unsafe) static var pasteboard: NSPasteboard = .general

    /// Bấm "Cách gõ: …" trong menu: mở bảng cách gõ, lọc sẵn app đang gõ, mang theo thông tin
    /// chẩn đoán đã chụp lúc bấm. KHÔNG ghi clipboard — pinned by StrategyDiagnosticsTests.
    static func openModeTable(snapshot: String, bundleID: String?,
                              present: (_ modeFilter: String?, _ diagnostics: String) -> Void) {
        present(bundleID, snapshot)
    }

    /// Hành động TƯỜNG MINH của người dùng (nút / dòng trạng thái có hộp xác nhận).
    static func copy(_ text: String) {
        pasteboard.clearContents()
        pasteboard.setString(text, forType: .string)
    }
}
