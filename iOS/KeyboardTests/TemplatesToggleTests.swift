// TemplatesToggleTests — công tắc "Mẫu câu" (App Group "templatesEnabled", mặc định BẬT;
// Tính Năng → Gõ tắt). Tắt (Phil 30/09/2026): app ẩn tab Mẫu Câu; bàn phím ẩn nút ☰ trên
// thanh gợi ý, không mở được plane mẫu câu và KHÔNG đọc danh sách mẫu (0 chi phí). Nút ⌄
// bên phải thanh gợi ý là thu gọn/mở thanh — tính năng riêng, giữ nguyên.
import XCTest
import UIKit

final class TemplatesToggleTests: XCTestCase {
    private let suite = "vt-templates-toggle-tests"

    @MainActor private func withKeyboard(_ pairs: [String: Any],
                                         _ body: (KeyboardView) throws -> Void) rethrows {
        let d = UserDefaults(suiteName: suite)!
        d.removePersistentDomain(forName: suite)
        for (k, v) in pairs { d.set(v, forKey: k) }
        let saved = UserDefaultsProvider.shared
        UserDefaultsProvider.shared = d
        defer { UserDefaultsProvider.shared = saved; d.removePersistentDomain(forName: suite) }
        let kb = KeyboardView(needsGlobe: false, inputController: nil) { _ in }
        let host = UIView(frame: CGRect(x: 0, y: 0, width: 390, height: 320))
        host.addSubview(kb)
        kb.frame = host.bounds
        kb.applyAppearance(.light, style: .light)
        kb.setSuggestionsEnabled(true)
        kb.setNeedsLayout(); kb.layoutIfNeeded()
        try body(kb)
        withExtendedLifetime(host) {}
    }

    @MainActor func testDefaultOnShowsBurgerAndLoadsLazily() {
        withKeyboard([:]) { kb in
            XCTAssertTrue(kb.debugBurgerVisible, "mặc định BẬT: có nút ☰")
            XCTAssertFalse(kb.debugTemplatesLoaded, "chưa mở ⇒ chưa đọc danh sách mẫu")
            kb.debugTapBurger()
            XCTAssertTrue(kb.debugInTemplates)
            XCTAssertTrue(kb.debugTemplatesLoaded)
        }
    }

    @MainActor func testOffHidesBurgerAndCostsNothing() {
        withKeyboard(["templatesEnabled": false,
                      "userTemplates": [["label": "👋", "text": "Chào"]]]) { kb in
            // iPhone: ô ☰ thành nút MỘT TAY (tester 1.2.8) — không còn là ☰ mẫu câu.
            XCTAssertEqual(kb.debugLeftZone, UIDevice.current.userInterfaceIdiom == .pad ? .none : .oneHand)
            XCTAssertEqual(kb.debugBurgerVisible, UIDevice.current.userInterfaceIdiom != .pad)
            kb.debugTapBurger()
            XCTAssertFalse(kb.debugInTemplates, "tắt: không mở plane mẫu câu")
            XCTAssertFalse(kb.debugTemplatesLoaded, "tắt: không đọc danh sách mẫu")
            // Không còn nút ⌄ ở mép phải (10/2026): thanh gợi ý (hoặc 📋) chạm mép phải.
            let s = kb.debugStripLayout()
            XCTAssertEqual(s.clip?.maxX ?? s.bar.maxX, kb.bounds.width, accuracy: 0.5)
        }
    }

    func testBackupCarriesToggleWithDefaultOn() {
        let spec = BackupSettings.all.first { $0.key == "templatesEnabled" }
        XCTAssertEqual(spec?.kind, .bool(true))
    }

    /// #175: "Hiện mẫu câu theo dòng" — một cột, mỗi dòng có nhãn kèm nội dung; lưới giữ nguyên chỉ nhãn.
    func testListModeShowsLabelWithText() {
        XCTAssertEqual(KeyboardView.snippetCols(width: 393, list: true), 1)
        XCTAssertEqual(KeyboardView.snippetCols(width: 393, list: false), KeyboardView.snippetCols(width: 393))
        XCTAssertEqual(KeyboardView.templateCellText(label: "👋", text: "Xin chào", list: false), "👋")
        XCTAssertEqual(KeyboardView.templateCellText(label: "👋", text: "Xin chào", list: true), "👋  Xin chào")
        XCTAssertEqual(KeyboardView.templateCellText(label: "", text: "Xin chào", list: true), "Xin chào")
        XCTAssertEqual(KeyboardView.templateCellText(label: "Xin chào", text: "Xin chào", list: true), "Xin chào")
        XCTAssertEqual(KeyboardView.templateCellText(label: "📍", text: "Số 1\nPhố A", list: true), "📍  Số 1 Phố A")
        XCTAssertEqual(BackupSettings.all.first { $0.key == "templatesAsList" }?.kind, .bool(false))
    }

    // MARK: "Gửi kèm biểu tượng" (#231) — song sinh Android TemplateSendTests, cùng ca, cùng kết quả

    private func send(_ label: String, _ text: String, on: Bool = true) -> String {
        TemplateSend.text(label: label, text: text, sendLabel: on)
    }

    func testSendLabelEmojiGoesBeforeText() {
        XCTAssertEqual(send("👋", "Chào buổi sáng"), "👋 Chào buổi sáng")
        XCTAssertEqual(send("📍", "Số 1\nPhố A"), "📍 Số 1\nPhố A")           // câu nhiều dòng giữ nguyên
        XCTAssertEqual(send("💵❓", "Tỷ giá"), "💵❓ Tỷ giá")                    // hai emoji liền nhau
        XCTAssertEqual(send("🎉 🎂", "Chúc mừng"), "🎉 🎂 Chúc mừng")           // có dấu cách giữa hai emoji
        XCTAssertEqual(send("  👋 ", "Xin chào"), "👋 Xin chào")                // khoảng trắng hai đầu nhãn bị bỏ
    }

    func testSendLabelTextOrEmptyLabelInsertsAsBefore() {
        for label in ["", " ", "Chào", "Ig😊", "😊ok", "stk", "→", "1", "#", "*", "A1", "①", "ko 👋 nhé"] {
            XCTAssertEqual(send(label, "Xin chào"), "Xin chào", "nhãn \"\(label)\"")
        }
    }

    func testSendLabelSwitchOffChangesNothing() {
        for label in ["👋", "", "Chào", "🇻🇳"] {
            XCTAssertEqual(send(label, "Xin chào", on: false), "Xin chào", "nhãn \"\(label)\"")
        }
        let d = UserDefaults(suiteName: suite)!
        d.removePersistentDomain(forName: suite)
        let saved = UserDefaultsProvider.shared
        UserDefaultsProvider.shared = d
        defer { UserDefaultsProvider.shared = saved; d.removePersistentDomain(forName: suite) }
        XCTAssertFalse(KeyboardSettings().templatesSendLabel)
        XCTAssertFalse(KeyboardSettings.load().templatesSendLabel, "chưa đặt ⇒ tắt")
        d.set(true, forKey: TemplateSend.key)
        XCTAssertTrue(KeyboardSettings.load().templatesSendLabel)
    }

    /// Mẫu động (https://): chèn nội dung tải về hoặc chính URL như cũ — không kèm nhãn dù nhãn là emoji.
    func testSendLabelDynamicSnippetNeverGetsLabel() {
        XCTAssertEqual(send("💵❓", "https://viettelex.com/api/usd"), "https://viettelex.com/api/usd")
        XCTAssertEqual(send("👋", "https://example.com/a"), "https://example.com/a")
        XCTAssertEqual(send("👋", "http://example.com/a"), "👋 http://example.com/a")   // không phải mẫu động ⇒ câu thường
    }

    /// Emoji nhiều điểm mã: cờ, tông da, ZWJ, U+FE0F, phím số, cờ vùng (thẻ).
    func testSendLabelMultiCodepointEmoji() {
        let labels = [
            "🇻🇳",                       // cờ = 2 regional indicator
            "👍🏽",                       // tông da
            "👨‍👩‍👧‍👦",               // gia đình ZWJ
            "❤️",                        // U+2764 + U+FE0F
            "\u{2764}",                  // U+2764 trần
            "🏳️‍🌈",                    // cờ cầu vồng: FE0F + ZWJ
            "1\u{FE0F}\u{20E3}",         // phím số: 1 + FE0F + 20E3
            "#\u{20E3}",                 // phím # không FE0F
            "🏴\u{E0067}\u{E0062}\u{E0065}\u{E006E}\u{E0067}\u{E007F}",   // cờ vùng (thẻ)
            "⭐", "☀️", "✅", "⌚", "▶️", "↩️", "🧑🏻‍💻",
        ]
        for l in labels {
            XCTAssertTrue(TemplateSend.isEmojiLabel(l), "\"\(l)\" là emoji")
            XCTAssertEqual(send(l, "Xin chào"), l + " Xin chào", "nhãn \"\(l)\"")
        }
        // Mảnh ghép đứng lẻ / chữ số chưa thành phím số ⇒ không phải emoji.
        for l in ["", "\u{200D}", "\u{FE0F}", "\u{20E3}", " ", "1\u{FE0F}", "12", "a\u{20E3}"] {
            XCTAssertFalse(TemplateSend.isEmojiLabel(l), "\"\(l)\" không phải emoji")
        }
    }

    /// Khoá, mặc định sao lưu, mục tìm cài đặt, chú thích.
    func testSendLabelWiring() {
        XCTAssertEqual(TemplateSend.key, "templatesSendLabel")
        XCTAssertEqual(BackupSettings.all.first { $0.key == TemplateSend.key }?.kind, .bool(false))
        XCTAssertTrue(SettingCaption.all.contains(SettingCaption.templatesSendLabel))
        XCTAssertNotNil(L10n.en["Gửi kèm biểu tượng"])
    }

    /// Chạm một mẫu trên bàn phím: lưới báo cả nhãn lẫn câu (controller quyết định chèn gì).
    @MainActor func testChipTapReportsLabelAndText() {
        var got: [(String, String)] = []
        withKeyboard([DynamicSnippets.migrationKey: true,
                      "userTemplates": [["label": "👋", "text": "Chào"], ["label": "", "text": "Mới"]]]) { kb in
            kb.onTemplate = { got.append(($0, $1)) }
            kb.debugTapBurger()
            XCTAssertTrue(kb.debugSelectTemplateChip(0))
            kb.debugTapBurger()
            XCTAssertTrue(kb.debugSelectTemplateChip(1))
        }
        XCTAssertEqual(got.map { $0.0 }, ["👋", ""])
        XCTAssertEqual(got.map { $0.1 }, ["Chào", "Mới"])
    }
}
