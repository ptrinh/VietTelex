import XCTest
import AppKit
@testable import VietTelex

// Đợt sửa giao diện macOS 25/12/2026. Mỗi lỗi một nhóm test:
//  1. bấm "Cách gõ: …" trong menu KHÔNG ghi clipboard (chỉ nút sao chép mới ghi);
//  2. gợi ý từ / "Học từ bạn gõ" theo công tắc văn bản tiên đoán của macOS;
//  3. một cách gọi cho mỗi khái niệm trong chuỗi tiếng Việt;
//  4. dòng trạng thái của menu theo một kiểu;
//  5. chú thích biểu tượng thanh menu nói đúng, không doạ.

private func lproj(_ lang: String) throws -> Bundle {
    let path = try XCTUnwrap(Bundle.main.path(forResource: lang, ofType: "lproj"))
    return try XCTUnwrap(Bundle(path: path))
}

private func table(_ lang: String) throws -> [String: String] {
    let file = try XCTUnwrap(lproj(lang).path(forResource: "Localizable", ofType: "strings"))
    return try XCTUnwrap(NSDictionary(contentsOfFile: file) as? [String: String])
}

// MARK: - 1. Clipboard

final class StrategyDiagnosticsTests: XCTestCase {
    /// Pasteboard RIÊNG của test — không bao giờ đụng clipboard thật của máy.
    private var pb: NSPasteboard!

    override func setUp() {
        super.setUp()
        pb = NSPasteboard(name: NSPasteboard.Name("vt.test.diagnostics.\(UUID().uuidString)"))
        pb.clearContents()
        pb.setString("của người dùng", forType: .string)
        StrategyDiagnostics.pasteboard = pb
    }

    override func tearDown() {
        StrategyDiagnostics.pasteboard = .general
        pb.releaseGlobally()
        pb = nil
        super.tearDown()
    }

    /// Lỗi gốc: bấm dòng menu "Cách gõ: …" mở bảng VÀ lặng lẽ ghi đè clipboard.
    func testOpeningModeTableDoesNotWriteThePasteboard() {
        let before = pb.changeCount
        var presented: [(String?, String)] = []
        StrategyDiagnostics.openModeTable(snapshot: "Strategy: tap · backspace", bundleID: "com.example.app") {
            presented.append(($0, $1))
        }
        XCTAssertEqual(presented.count, 1)
        XCTAssertEqual(presented.first?.0, "com.example.app", "bảng lọc sẵn app đang gõ")
        XCTAssertEqual(presented.first?.1, "Strategy: tap · backspace", "thông tin đi theo sang cửa sổ Cài đặt")
        XCTAssertEqual(pb.changeCount, before, "mở bảng không được ghi clipboard")
        XCTAssertEqual(pb.string(forType: .string), "của người dùng")
    }

    /// Cửa sổ Cài đặt nhận thông tin: vẫn chưa ghi gì. Chỉ nút "Sao chép thông tin chẩn đoán" ghi.
    func testOnlyTheCopyButtonWrites() {
        let model = SettingsModel(selected: .apps)
        let before = pb.changeCount
        model.holdDiagnostics("Strategy: IMKit · in-place")
        XCTAssertEqual(pb.changeCount, before)
        XCTAssertFalse(model.diagnosticsCopied)

        model.copyDiagnostics()
        XCTAssertEqual(pb.string(forType: .string), "Strategy: IMKit · in-place")
        XCTAssertTrue(model.diagnosticsCopied)

        // Thông tin mới từ menu ⇒ dòng "đã sao chép" tắt, clipboard giữ nguyên tới lần bấm sau.
        model.holdDiagnostics("Strategy: tap · backspace")
        XCTAssertFalse(model.diagnosticsCopied)
        XCTAssertEqual(pb.string(forType: .string), "Strategy: IMKit · in-place")
    }

    /// Mở tab Ứng dụng không qua menu: nút vẫn chạy, dùng phần đầu nhật ký gỡ lỗi.
    func testCopyWithoutMenuSnapshotFallsBackToDebugHeader() {
        let model = SettingsModel(selected: .apps)
        XCTAssertNil(model.heldDiagnostics)
        model.copyDiagnostics()
        XCTAssertTrue(pb.string(forType: .string)?.hasPrefix("VietTelex debug log") == true)
    }

    /// Tooltip của dòng menu không còn hứa "sao chép"; nút và dòng xác nhận có bản tiếng Việt.
    func testStrings() throws {
        let vi = try table("vi")
        let tip = try XCTUnwrap(vi[TelexInputController.typingModeTooltipKey])
        XCTAssertFalse(tip.lowercased().contains("chép"), tip)
        XCTAssertFalse(TelexInputController.typingModeTooltipKey.lowercased().contains("copy"))
        XCTAssertEqual(vi[ModeTableTab.copyDiagnosticsTitle], "Sao chép thông tin chẩn đoán")
        XCTAssertNotNil(vi[ModeTableTab.diagnosticsCopiedNote])
        XCTAssertNil(vi["Click: open the Typing modes table + copy debug info"], "khoá cũ đã bỏ")
    }
}

// MARK: - 2. Gợi ý từ theo cài đặt của macOS

final class PredictionSettingsRowTests: XCTestCase {
    override func tearDown() {
        SystemInlinePrediction.setForTesting(nil)
        super.tearDown()
    }

    func testLearnRowFollowsTheSystemSwitch() {
        XCTAssertTrue(SettingsDeps.learnEnabled(systemPredictionOn: true))
        XCTAssertFalse(SettingsDeps.learnEnabled(systemPredictionOn: false))
        XCTAssertEqual(SettingsDeps.learnCaption(systemOn: true), ToolsTab.C.learn)
        XCTAssertEqual(SettingsDeps.learnCaption(systemOn: false), SettingsDeps.learnOffCaption)
        XCTAssertEqual(SettingsDeps.predictionCaption(systemOn: true), SettingsDeps.predictionOnCaption)
        XCTAssertEqual(SettingsDeps.predictionCaption(systemOn: false), SettingsDeps.predictionOffCaption)
        XCTAssertNotEqual(SettingsDeps.predictionOnCaption, SettingsDeps.predictionOffCaption)
    }

    /// Trạng thái hiện trong Cài đặt là đúng thứ đường gõ dùng (cùng khoá, cùng cách hiểu giá trị).
    func testModelShowsWhatTheEngineReads() {
        SystemInlinePrediction.setForTesting(false)
        let model = SettingsModel(selected: .tools)
        XCTAssertFalse(model.systemPredictionOn)
        XCTAssertFalse(SystemInlinePrediction.isOn)
        SystemInlinePrediction.setForTesting(true)
        XCTAssertFalse(model.systemPredictionOn, "chỉ đổi khi được làm mới")
        model.refreshSystemPrediction()
        XCTAssertTrue(model.systemPredictionOn)
    }

    /// Mọi chuỗi của dòng trạng thái có bản tiếng Việt, một dòng ngắn, gọi tên công tắc của macOS.
    func testStringsTranslatedAndShort() throws {
        let vi = try table("vi")
        XCTAssertEqual(vi[SettingsDeps.predictionTitle], "Gợi ý từ")
        for key in [SettingsDeps.predictionOnCaption, SettingsDeps.predictionOffCaption, SettingsDeps.learnOffCaption] {
            let v = try XCTUnwrap(vi[key], key)
            XCTAssertLessThanOrEqual(key.count, 95, key)
            XCTAssertLessThanOrEqual(v.count, 95, v)
            XCTAssertTrue(ToolsTab.C.all.contains(key), "đo độ dài cùng bảng chú thích")
        }
        for key in [SettingsDeps.predictionOnCaption, SettingsDeps.predictionOffCaption] {
            XCTAssertTrue(key.contains("Show inline predictive text"), key)
            XCTAssertTrue(vi[key]?.contains("Show inline predictive text") == true, key)
        }
        XCTAssertTrue(vi[SettingsDeps.predictionOffCaption]?.contains("Mở…") == true, "chỉ tới nút Mở… cạnh đó")
    }
}

// MARK: - 3. Thuật ngữ

final class VietnameseTerminologyTests: XCTestCase {
    /// Một cách gọi cho mỗi khái niệm trong giao diện macOS tiếng Việt:
    /// "ứng dụng" (không "app"), "Khoá" (không "Khóa"), "hằng tuần", "sao chép" (không "chép"
    /// trơn), "cách gõ" (không "chế độ gõ" / "cơ chế gõ").
    func testOneTermPerConcept() throws {
        let app = try NSRegularExpression(pattern: "(?<![\\p{L}./])[Aa]pp(?![\\p{L}.])")
        let barecopy = try NSRegularExpression(pattern: "(?<![Ss]ao )(?<!\\p{L})[Cc]hép")
        for (key, v) in try table("vi") {
            let all = NSRange(v.startIndex..., in: v)
            XCTAssertNil(app.firstMatch(in: v, range: all), "“app” → “ứng dụng”: \(v)")
            XCTAssertNil(barecopy.firstMatch(in: v, range: all), "“chép” → “sao chép”: \(v)")
            for banned in ["hàng tuần", "Khóa", "khóa", "chế độ gõ", "Chế độ gõ", "cơ chế gõ", "Cơ chế gõ",
                           "nguồn nhập trước", "bàn phím riêng"] {
                XCTAssertFalse(v.contains(banned), "\(banned): \(key)")
            }
        }
    }

    /// "nguồn nhập liệu" chỉ còn ở chỗ gọi tên mục của macOS mà người dùng phải tìm trong Cài đặt hệ thống.
    func testInputSourceWordingOnlyNamesTheMacOSPane() throws {
        let allowed: Set<String> = [
            "Input sources howto body", "Input source hotkey howto body", "Input Sources…",
            "Open Input Sources settings…", "Set in macOS Keyboard Shortcuts → Input Sources.",
            TypingTab.perDocumentCaption,
        ]
        for (key, v) in try table("vi") where v.lowercased().contains("nguồn nhập") || v.contains("nguồn đầu vào") {
            XCTAssertTrue(allowed.contains(key), "\(key) = \(v)")
        }
    }

    func testPinnedChoices() throws {
        let vi = try table("vi")
        XCTAssertEqual(vi["Typing mode"], "Cách gõ")
        XCTAssertEqual(vi["Copy debug log"], "Sao chép nhật ký gỡ lỗi")
        XCTAssertEqual(vi["Check weekly and notify me"], "Tự kiểm tra hằng tuần và báo khi có bản mới")
        XCTAssertEqual(vi["Lock Screen to try clearing it"], "Khoá màn hình để thử gỡ")
        XCTAssertEqual(vi["Follow the previous input source"], "Theo bộ gõ trước đó")
        XCTAssertEqual(vi[TypingTab.perDocumentTitle], "Nhớ bộ gõ riêng cho từng ứng dụng, tài liệu")
    }
}

// MARK: - 4. Dòng trạng thái

final class MenuStatusLineTests: XCTestCase {
    func testOnePrefix() {
        XCTAssertEqual(TelexInputController.statusLine("Bộ gõ đã tạm dừng"), "⚠️ Bộ gõ đã tạm dừng")
        XCTAssertEqual(TelexInputController.statusLine("⚠️ đã có sẵn"), "⚠️ đã có sẵn", "không nhân đôi")
    }

    /// Cả hai ngôn ngữ: chuỗi không tự mang "⚠️" hay "Tình trạng:" / "Status:" (mã nguồn thêm một
    /// tiền tố duy nhất), và không ngôn ngữ nào rơi về hiện khoá thô.
    func testStatusStringsCarryNoPrefixOfTheirOwn() throws {
        for lang in ["vi", "en"] {
            let b = try lproj(lang)
            for key in TelexInputController.statusKeys {
                let v = b.localizedString(forKey: key, value: "∅", table: nil)
                XCTAssertNotEqual(v, "∅", "\(lang): \(key)")
                XCTAssertNotEqual(v, key, "\(lang): \(key)")
                for prefix in ["⚠️", "Tình trạng", "Status:"] {
                    XCTAssertFalse(v.hasPrefix(prefix), "\(lang): \(v)")
                }
            }
        }
        for (key, v) in try table("vi") {
            XCTAssertFalse(v.hasPrefix("Tình trạng:"), key)
            XCTAssertFalse(v.hasPrefix("⚠️"), key)
        }
        for (key, v) in try table("en") { XCTAssertFalse(v.hasPrefix("⚠️"), key) }
    }
}

// MARK: - 5. Biểu tượng thanh menu

final class MenuIconCaptionTests: XCTestCase {
    /// Nói đúng chuyện xảy ra (ghi lại một tệp ⇒ kiểm tra chữ ký không còn đạt; vẫn chạy; chọn
    /// lại mặc định là trở về) bằng lời bình thường — không "gãy / mất niêm / breaks".
    func testNoteIsAccurateAndCalm() throws {
        let vi = try table("vi")
        let note = try XCTUnwrap(vi[GeneralTab.menuIconNote])
        for fact in ["ghi lại một tệp", "kiểm tra chữ ký", "vẫn chạy", "mặc định"] {
            XCTAssertTrue(note.contains(fact), fact)
        }
        for key in [GeneralTab.menuIconNote, GeneralTab.C.menuIcon] {
            let v = try XCTUnwrap(vi[key], key)
            for alarming in ["niêm", "gãy", "hỏng", "mất"] { XCTAssertFalse(v.contains(alarming), v) }
            for alarming in ["break", "seal", "corrupt"] { XCTAssertFalse(key.lowercased().contains(alarming), key) }
        }
        XCTAssertTrue(GeneralTab.menuIconNote.contains("signature check"), "không giấu sự thật")
    }

    /// Câu "chọn lại mặc định thì tệp gốc được đặt lại" đúng vì lựa chọn mặc định ghi MenuIcon1.
    func testDefaultChoiceWritesTheOriginalFile() {
        XCTAssertEqual(MenuIconSwitcher.sourceName(for: MenuIconSwitcher.defaultChoice), "MenuIcon1")
    }
}
