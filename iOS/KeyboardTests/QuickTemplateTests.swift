// Thêm mẫu câu ngay trên bàn phím: ô "+" bảng ☰ và giữ dòng bảng clipboard ("Lưu thành mẫu câu").
// Song sinh Android TemplatesQuickAddTests / ClipboardPaneTest / TemplatesMenuTest.addCellInSnippetGrid.
import XCTest
import UIKit

private final class FakeClipboard: PasteboardSource {
    var changeCount: Int
    var text: String?
    var reads = 0
    init(change: Int, text: String?) { changeCount = change; self.text = text }
    var hasStrings: Bool { text != nil }
    var string: String? { reads += 1; return text }
    var types: [String] { text == nil ? [] : ["public.utf8-plain-text"] }
}

final class QuickTemplateTests: XCTestCase {
    override func tearDown() { L10n.apply("vi"); super.tearDown() }

    private let a: [String: String] = ["label": "👋", "text": "Chào buổi sáng"]

    // MARK: phần thuần

    func testSelectionWinsAndClipIsReadLazily() {
        var reads = 0
        let clip: () -> String? = { reads += 1; return "từ clipboard" }
        XCTAssertEqual(QuickTemplate.source(selection: "  đang chọn \n", clip: clip), "đang chọn")
        XCTAssertEqual(reads, 0, "có vùng chọn ⇒ không đọc clipboard")
        XCTAssertEqual(QuickTemplate.source(selection: nil, clip: clip), "từ clipboard")
        XCTAssertEqual(QuickTemplate.source(selection: "   ", clip: clip), "từ clipboard")
        XCTAssertEqual(reads, 2)
    }

    func testNothingUsable() {
        XCTAssertNil(QuickTemplate.source(selection: nil) { nil })
        XCTAssertNil(QuickTemplate.source(selection: "") { " \n " })
        let long = String(repeating: "x", count: QuickTemplate.maxChars + 1)
        XCTAssertNil(QuickTemplate.source(selection: long) { long })
        XCTAssertEqual(QuickTemplate.source(selection: long) { "ngắn" }, "ngắn")
    }

    /// Mục clipboard mới nhất theo thời điểm copy (bảng xếp ghim trên), bỏ mục bí mật.
    func testNewestClipSkipsSensitiveAndPinnedOrder() {
        let items: [(text: String, at: TimeInterval, sensitive: Bool)] = [
            ("ghim cũ", 10, false), ("mật khẩu", 300, true), ("mới", 200, false), ("cũ", 100, false),
        ]
        XCTAssertEqual(QuickTemplate.newestClip(items), "mới")
        XCTAssertNil(QuickTemplate.newestClip([("bí mật", 1, true)]))
        XCTAssertNil(QuickTemplate.newestClip([]))
    }

    func testClipSourceRejectsSensitive() {
        XCTAssertEqual(QuickTemplate.clipSource(text: " Em gọi lại sau \n", sensitive: false), "Em gọi lại sau")
        XCTAssertNil(QuickTemplate.clipSource(text: "hunter2", sensitive: true))
        XCTAssertNil(QuickTemplate.clipSource(text: "  ", sensitive: false))
    }

    func testAddsAtEndWithoutLabel() {
        let r = QuickTemplate.add([a], source: "Em gọi lại sau")
        XCTAssertEqual(r.list, [a, ["label": "", "text": "Em gọi lại sau"]])
        XCTAssertEqual(r.message, "Đã thêm mẫu câu")
    }

    func testDuplicateAndEmptyDoNotWrite() {
        let dup = QuickTemplate.add([a], source: "Chào buổi sáng")
        XCTAssertNil(dup.list)
        XCTAssertEqual(dup.message, "Mẫu câu đã có (dòng 1)")
        // NFD ≡ NFC (gõ từ bàn phím khác nhau) vẫn là trùng.
        XCTAssertNil(QuickTemplate.add([a], source: "Chào buổi sáng".decomposedStringWithCanonicalMapping).list)
        let none = QuickTemplate.add([a], source: nil)
        XCTAssertNil(none.list)
        XCTAssertEqual(none.message, "Chọn chữ hoặc copy trước để thêm mẫu câu")
        XCTAssertLessThanOrEqual(none.message.count, 60, "câu báo ngắn — vừa thanh gợi ý")
    }

    /// Chưa tự chỉnh (App Group trống) ⇒ thêm vào bộ mặc định đang hiện, không thay cả danh sách.
    func testCurrentFallsBackToDefaults() {
        let defs: [(label: String, text: String)] = [("👋", "Chào"), ("", "Miss you")]
        XCTAssertEqual(QuickTemplate.current(stored: nil, defaults: defs),
                       [["label": "👋", "text": "Chào"], ["label": "", "text": "Miss you"]])
        XCTAssertEqual(QuickTemplate.current(stored: [a], defaults: defs), [a])
    }

    func testEnglish() {
        L10n.apply("en")
        XCTAssertEqual(QuickTemplate.add([], source: "x").message, "Snippet added")
        XCTAssertEqual(QuickTemplate.add([a], source: a["text"]).message, "Snippet already exists (row 1)")
        XCTAssertEqual(QuickTemplate.add([], source: nil).message, "Select or copy text first to add a snippet")
    }

    // MARK: lưới ☰

    func testAddCellCount() {
        XCTAssertEqual(KeyboardView.snippetCellCount(items: 3, add: true, gearCell: false), 4)
        XCTAssertEqual(KeyboardView.snippetCellCount(items: 3, add: true, gearCell: true), 5)
        XCTAssertEqual(KeyboardView.snippetCellCount(items: 0, add: true, gearCell: false), 1, "chưa có mẫu: vẫn có \"+\"")
        XCTAssertEqual(KeyboardView.snippetCellCount(items: 3, add: false, gearCell: false), 3)
    }

    /// Ô "+" chỉ khi controller bật (Toàn quyền); chạm "+" gọi onAddTemplate, không chèn mẫu.
    @MainActor func testPlusCellOnlyWithFullAccess() {
        let suite = "vt-quick-template-tests"
        let d = UserDefaults(suiteName: suite)!
        d.removePersistentDomain(forName: suite)
        d.set(true, forKey: DynamicSnippets.migrationKey)   // không thì lần nạp đầu chèn thêm 4 mẫu động
        d.set([["label": "👋", "text": "Chào"]], forKey: "userTemplates")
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
        var adds = 0, inserted: [String] = []
        kb.onAddTemplate = { adds += 1 }
        kb.onTemplate = { _, text in inserted.append(text) }
        kb.debugTapBurger()
        XCTAssertTrue(kb.debugInTemplates)
        XCTAssertFalse(kb.debugTemplateHasAdd, "không Toàn quyền ⇒ không có \"+\"")
        kb.templateAddEnabled = true
        XCTAssertTrue(kb.debugTemplateHasAdd)
        XCTAssertEqual(kb.debugTemplateItemCount, 1)
        XCTAssertTrue(kb.debugSelectTemplateChip(1))          // ô ngay sau mẫu cuối
        XCTAssertEqual(adds, 1)
        XCTAssertTrue(inserted.isEmpty)
        XCTAssertTrue(kb.debugInTemplates, "giữ nguyên bảng ☰ để thấy mẫu mới")
        // Mẫu vừa ghi vào App Group ⇒ templatesChanged dựng lại lưới với mẫu mới.
        d.set([["label": "👋", "text": "Chào"], ["label": "", "text": "Mới"]], forKey: "userTemplates")
        kb.templatesChanged()
        XCTAssertEqual(kb.debugTemplateItemCount, 2)
        withExtendedLifetime(host) {}
    }

    // MARK: giữ dòng bảng clipboard

    func testClipRowLongPressSavesTextNotSensitive() {
        let p = ClipboardPanel(frame: CGRect(x: 0, y: 0, width: 390, height: 220))
        let win = UIWindow(frame: CGRect(x: 0, y: 0, width: 390, height: 300))
        win.addSubview(p); win.isHidden = false
        defer { win.isHidden = true }
        var saved: [String] = [], pasted: [String] = []
        p.onPaste = { pasted.append($0) }
        p.onSaveTemplate = { saved.append($0) }
        p.reload(items: [ClipItem(text: "Em gọi lại sau", at: 2, pinned: false, sensitive: false),
                         ClipItem(text: "hunter2", at: 1, pinned: false, sensitive: true)],
                 dark: false, incognito: false)
        p.layoutIfNeeded()
        XCTAssertEqual(p.debugClipCell(at: 0)?.debugLongPress(), true)
        XCTAssertEqual(p.debugClipCell(at: 1)?.debugLongPress(), false, "mục bí mật: không lưu")
        XCTAssertEqual(saved, ["Em gọi lại sau"])
        XCTAssertTrue(pasted.isEmpty, "giữ không dán")
        // Chạm vẫn dán; ô tái dùng (mục bí mật sang dòng 0) không mang hành động lưu cũ.
        p.debugClipCell(at: 0)?.debugTapPaste()
        XCTAssertEqual(pasted, ["Em gọi lại sau"])
        p.reload(items: [ClipItem(text: "hunter2", at: 1, pinned: false, sensitive: true)], dark: false, incognito: false)
        XCTAssertEqual(p.debugClipCell(at: 0)?.debugLongPress(), false)
        // Mẫu câu tắt (controller không gắn onSaveTemplate) ⇒ không dòng nào nhận giữ.
        p.onSaveTemplate = nil
        p.reload(items: [ClipItem(text: "chữ", at: 1, pinned: false, sensitive: false)], dark: false, incognito: false)
        XCTAssertEqual(p.debugClipCell(at: 0)?.debugLongPress(), false)
        XCTAssertEqual(saved.count, 1)
    }

    // MARK: qua controller thật

    @MainActor func testControllerAddsNewestClipAndLongPressSaves() {
        let saved = UserDefaultsProvider.shared
        defer { UserDefaultsProvider.shared = saved }
        if let u = ClipboardHistory.defaultFileURL { try? FileManager.default.removeItem(at: u) }
        let d = KeyboardBenchTests.makeDefaults("QTPL")
        d.set(true, forKey: ClipboardFeature.historyKey)
        UserDefaultsProvider.shared = d
        let rig = KeyboardBenchTests.Rig()
        rig.vc.debugFullAccess = true
        defer {
            rig.close()
            d.removePersistentDomain(forName: "vt-bench-QTPL")
            if let u = ClipboardHistory.defaultFileURL { try? FileManager.default.removeItem(at: u) }
        }
        let pb = FakeClipboard(change: 5, text: "Hẹn gặp lúc 3 giờ")
        rig.vc.debugPasteboard = pb
        // Chưa có gì trong lịch sử, không vùng chọn ⇒ báo, không ghi, KHÔNG đọc clipboard hệ thống.
        rig.vc.debugAddTemplate()
        XCTAssertEqual(rig.vc.debugBarNotice, "Chọn chữ hoặc copy trước để thêm mẫu câu")
        XCTAssertNil(d.array(forKey: "userTemplates"))
        XCTAssertEqual(pb.reads, 0, "ô \"+\" không tự đọc UIPasteboard (banner \"đã dán từ…\")")
        // Mở bảng clipboard (người dùng chủ động) ⇒ mục vào lịch sử; "+" lấy mục đó.
        rig.vc.debugToggleClipboardPanel()
        XCTAssertEqual(rig.vc.debugClipTexts, ["Hẹn gặp lúc 3 giờ"])
        rig.vc.debugToggleClipboardPanel()
        rig.vc.debugAddTemplate()
        let list = d.array(forKey: "userTemplates") as? [[String: String]]
        XCTAssertEqual(list?.count, KeyboardView.defaultTemplates.count + 1, "thêm vào bộ mặc định")
        XCTAssertEqual(list?.last, ["label": "", "text": "Hẹn gặp lúc 3 giờ"])
        XCTAssertEqual(rig.vc.debugBarNotice, "Đã thêm mẫu câu")
        // Giữ dòng trong bảng clipboard: cùng đường ghi ⇒ trùng thì báo số dòng.
        rig.vc.debugToggleClipboardPanel()
        XCTAssertEqual(rig.vc.debugClipPanel?.debugClipCell(at: 0)?.debugLongPress(), true)
        XCTAssertEqual(rig.vc.debugBarNotice, "Mẫu câu đã có (dòng \(KeyboardView.defaultTemplates.count + 1))")
        XCTAssertEqual((d.array(forKey: "userTemplates") as? [[String: String]])?.count, list?.count)
        rig.vc.debugToggleClipboardPanel()
        // Không Toàn quyền ⇒ không ghi (iOS chặn App Group) — ô "+" cũng ẩn.
        rig.vc.debugFullAccess = false
        d.removeObject(forKey: "userTemplates")
        rig.vc.debugAddTemplate()
        XCTAssertNil(d.array(forKey: "userTemplates"))
    }
}
