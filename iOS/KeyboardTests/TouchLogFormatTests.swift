// Log Debug mode (TouchLog): header đủ bối cảnh, gộp dòng lặp "×N", cắt file giữ header,
// và không bao giờ mang nội dung gõ tắt (chỉ đếm). Dòng `HIT` (cú chạm trúng control nào) chỉ ghi
// TÊN CỐ ĐỊNH của control — không nhãn trợ năng, không tiêu đề: nhãn của mục clipboard, ô gợi ý,
// phím ký tự, emoji… chính là nội dung người dùng.
import XCTest
import UIKit

final class TouchLogFormatTests: XCTestCase {
    private func context() -> TouchLogFormat.Context {
        var c = TouchLogFormat.Context()
        c.version = "1.2.31"; c.build = "52"; c.os = "iOS 26.1"; c.device = "iPhone17,3"; c.idiom = "phone"
        c.install = "testflight"; c.locale = "vi_VN"; c.keyboards = ["vi", "en-US"]; c.fullAccess = true
        c.uiLanguage = "vi"
        return c
    }

    func testHeaderHasContextAndSettings() {
        var s = KeyboardSettings()
        s.vniMode = true
        var a = TouchLogFormat.Appearance()
        a.theme = "sakura"; a.effect = "heart"
        let h = TouchLogFormat.header(context(), settings: s, appearance: a)
        XCTAssertEqual(h[0], "=== VietTelex iOS 1.2.31 (52) keyboard debug log")
        XCTAssertEqual(h[1], "device: iPhone17,3 phone · iOS 26.1 · install testflight")
        XCTAssertEqual(h[2], "locale: vi_VN · ui vi · keyboards: vi,en-US")
        XCTAssertEqual(h[3], "access: fullAccess=1")
        XCTAssertTrue(h[4].hasPrefix("typing: method=vni "))
        XCTAssertTrue(h.contains { $0.hasPrefix("ui: theme=sakura effect=heart ") })
        s.vniMode = false; s.simpleTelex = false
        XCTAssertTrue(TouchLogFormat.header(context(), settings: s, appearance: a)[4].hasPrefix("typing: method=telex "))
    }

    func testHeaderCountsShortcutsNeverContent() {
        var s = KeyboardSettings()
        s.shortcuts = ShortcutTable(["vn": "Việt Nam bí mật"])
        let text = TouchLogFormat.header(context(), settings: s, appearance: .init()).joined(separator: "\n")
        XCTAssertTrue(text.contains("shortcuts: on:1 "))
        XCTAssertFalse(text.contains("Việt Nam"))
    }

    func testCollapserFoldsRepeats() {
        var c = TouchLogFormat.Collapser()
        XCTAssertEqual(c.push("a"), ["a"])
        XCTAssertEqual(c.push("a"), [])
        XCTAssertEqual(c.push("a"), [])
        XCTAssertEqual(c.push("b"), ["  ×3", "b"])
        XCTAssertEqual(c.push("c"), ["c"])
        XCTAssertEqual(c.flush(), [])
        XCTAssertEqual(c.push("c"), [])
        XCTAssertEqual(c.flush(), ["  ×2"])
        XCTAssertEqual(c.push("c"), ["c"], "sau flush là chuỗi mới")
    }

    func testTrimKeepsNewestLinesBehindHeader() {
        let body = (1...100).map { "10:00:00.000 line \($0)" }.joined(separator: "\n") + "\n"
        let out = String(decoding: TouchLogFormat.trimmed(Data(body.utf8), keep: 200, header: ["=== H1", "h2"]),
                         as: UTF8.self)
        let lines = out.split(separator: "\n").map(String.init)
        XCTAssertEqual(Array(lines.prefix(3)), ["=== H1", "h2", "… (older lines trimmed)"])
        XCTAssertEqual(lines.last, "10:00:00.000 line 100")
        // Cắt ở đầu dòng: không có mảnh dòng dở.
        XCTAssertTrue(lines.dropFirst(3).allSatisfy { $0.hasPrefix("10:00:00.000 line ") })
        XCTAssertLessThan(out.utf8.count, 260)
    }

    func testTrimSmallFileKeepsEverything() {
        let out = String(decoding: TouchLogFormat.trimmed(Data("a\nb\n".utf8), keep: 1000, header: []), as: UTF8.self)
        XCTAssertEqual(out, "… (older lines trimmed)\na\nb\n")
    }

    // #223: mốc vòng đời lần hiện — phân biệt tiến trình lạnh, controller mới / dựng lại, và lần co
    // khung sau "oversize → remeasure" (do hệ thống hay do lời xin của mình). Chỉ số + thời gian.
    func testShowTraceLinesCarryOnlyGeometryAndTiming() {
        XCTAssertEqual(ShowTraceFormat.viewDidLoad(processFirst: true, sinceProcess: 0, controllers: 1),
                       "life load ctl#1 cold-process")
        XCTAssertEqual(ShowTraceFormat.viewDidLoad(processFirst: false, sinceProcess: 2.5004, controllers: 3),
                       "life load ctl#3 sinceProc=2500ms")
        XCTAssertEqual(ShowTraceFormat.configure(reason: "willAppear", processShow: 2, controllerShow: 1,
                                                 reinstalled: true, sinceLoad: 0.0346, viewHeight: 932),
                       "life willAppear show#2 ctlShow#1 reinstall=1 sinceLoad=35ms view=932.0")
        XCTAssertEqual(ShowTraceFormat.didAppear(sinceWillAppear: 0.0301, viewHeight: 419),
                       "life didAppear view=419.0 +30ms")
        XCTAssertEqual(ShowTraceFormat.didAppear(sinceWillAppear: nil, viewHeight: 266),
                       "life didAppear view=266.0 (no willAppear)")
        XCTAssertEqual(ShowTraceFormat.animFlags(view: false, superview: true, window: false), "anim=v0/s1/w0")
    }

    func testRemeasureFollowUpReportsFirstFrameChangeOnce() {
        var f = RemeasureFollowUp()
        XCTAssertNil(f.observe(now: 1, viewHeight: 266), "chưa xin đo lại: im")
        f.arm(now: 10, viewHeight: 419)
        XCTAssertNil(f.observe(now: 10.001, viewHeight: 419), "khung chưa đổi")
        XCTAssertEqual(f.observe(now: 10.008, viewHeight: 266), "oversize followup view=419.0→266.0 +8ms")
        XCTAssertNil(f.observe(now: 10.02, viewHeight: 300), "một lần mỗi lần xin")
        f.arm(now: 20, viewHeight: 461)
        f.reset()
        XCTAssertNil(f.observe(now: 20.01, viewHeight: 266), "lần hiện mới: bỏ lời chờ cũ")
    }

    // MARK: dòng HIT — tên cố định của control, không bao giờ nội dung người dùng

    /// Chuỗi đánh dấu bịa ra cho test: có dấu cách + dấu tiếng Việt ⇒ không thể trùng một tên cố định.
    private let secret = "Zq7 mật mã"
    /// Ký tự được phép trong đích của dòng HIT: tên cố định (a–z, số, gạch nối) hoặc tên lớp view.
    private let targetAlphabet = CharacterSet(charactersIn:
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.?[]<>")

    @MainActor private func allViews(_ root: UIView) -> [UIView] {
        var out: [UIView] = [root]
        var i = 0
        while i < out.count { out += out[i].subviews; i += 1 }
        return out
    }

    /// Đích ghi vào dòng HIT ở bản phát hành (bản phát hành không ghi ký tự).
    @MainActor private func target(_ v: UIView?, in root: UIView) -> String {
        TouchLogFormat.hitTarget(v, router: root, recordsCharacters: false)
    }

    @MainActor private func withKeyboard(_ pairs: [String: Any] = [:],
                                         _ body: (KeyboardView) throws -> Void) rethrows {
        let suite = "vt-touchlog-hit-tests"
        let d = UserDefaults(suiteName: suite)!
        d.removePersistentDomain(forName: suite)
        for (k, v) in pairs { d.set(v, forKey: k) }
        let saved = UserDefaultsProvider.shared
        UserDefaultsProvider.shared = d
        let win = UIWindow(frame: CGRect(x: 0, y: 0, width: 390, height: 320))
        win.isHidden = false
        defer {
            win.isHidden = true
            UserDefaultsProvider.shared = saved
            d.removePersistentDomain(forName: suite)
        }
        let kb = KeyboardView(needsGlobe: false, inputController: nil) { _ in }
        kb.frame = win.bounds
        win.addSubview(kb)
        kb.applyAppearance(.light, style: .light)
        kb.setSuggestionsEnabled(true)
        kb.setNeedsLayout(); kb.layoutIfNeeded()
        _ = kb.hitTest(.zero, with: nil)             // ảnh lưới phím lúc khởi động ⇒ phím thật
        kb.layoutIfNeeded()
        try body(kb)
    }

    /// Mọi view dưới `kb`: đích của dòng HIT không chứa chuỗi đánh dấu, chỉ gồm ký tự của tên cố định / tên lớp.
    @MainActor private func sweep(_ kb: KeyboardView, _ what: String) {
        kb.layoutIfNeeded()
        let views = allViews(kb)
        XCTAssertGreaterThan(views.count, 10, what)
        for v in views {
            let t = target(v, in: kb)
            XCTAssertFalse(t.contains(secret), "\(what): \(t)")
            XCTAssertNil(t.rangeOfCharacter(from: targetAlphabet.inverted), "\(what): \(t)")
        }
    }

    /// Lỗi gốc: dòng HIT của một mục lịch sử clipboard ghi nguyên nhãn trợ năng "Dán: <80 ký tự đầu của mục>".
    @MainActor func testHitTargetOfClipboardRowHasNoClipboardText() throws {
        let p = ClipboardPanel(frame: CGRect(x: 0, y: 0, width: 390, height: 300))
        let win = UIWindow(frame: CGRect(x: 0, y: 0, width: 390, height: 300))
        win.addSubview(p); win.isHidden = false
        defer { win.isHidden = true }
        p.reload(items: [ClipItem(text: secret, at: 0, pinned: false, sensitive: false)],
                 dark: false, incognito: false)
        p.layoutIfNeeded()
        let cell = try XCTUnwrap(p.debugClipCell(at: 0))
        cell.layoutIfNeeded()
        let buttons = allViews(cell).compactMap { $0 as? UIButton }
        // Nút dán của dòng mang nội dung mục trong nhãn trợ năng (cho VoiceOver) — không được vào log.
        let paste = try XCTUnwrap(buttons.first { $0.accessibilityLabel?.contains(secret) == true },
                                  "dòng clipboard không còn mang nội dung trong nhãn ⇒ test này cần viết lại")
        XCTAssertEqual(target(paste, in: p), "button[clip-item]")
        for b in buttons { XCTAssertFalse(target(b, in: p).contains(secret), target(b, in: p)) }
        XCTAssertEqual(Set(buttons.map { target($0, in: p) }),
                       ["button[clip-item]", "button[clip-pin]", "button[clip-delete]"])
    }

    /// Ô gợi ý: nhãn = chữ gợi ý (từ đang gõ, từ kế tiếp, chip clipboard…) ⇒ log chỉ ghi "slotN".
    @MainActor func testHitTargetOfSuggestionSlotHasNoSuggestionText() throws {
        try withKeyboard { kb in
            kb.showSuggestions(.init(literal: "zq", word: secret, word2: secret + " hai", emojis: ["🦄"]))
            kb.layoutIfNeeded()
            let slots = (0..<3).map { kb.debugSlotControl($0) }
            XCTAssertTrue(slots.contains { $0.accessibilityLabel?.contains(secret) == true },
                          "ô gợi ý không còn mang chữ trong nhãn ⇒ test này cần viết lại")
            for (i, s) in slots.enumerated() { XCTAssertEqual(target(s, in: kb), "button[slot\(i)]") }
            // Emoji gợi ý trên thanh: emoji người dùng sắp chọn cũng là nội dung.
            let emoji = try XCTUnwrap(allViews(kb).first { $0 is UIControl && $0.accessibilityLabel == "🦄" },
                                      "không thấy ô emoji gợi ý")
            XCTAssertEqual(target(emoji, in: kb), "button[emoji-slot0]")
        }
    }

    /// Phím ký tự là nút thật ở bàn số / ký hiệu (và "," "." ở bàn chữ): nhãn = ký tự sẽ gõ ra
    /// (số điện thoại, mã OTP, mật khẩu số) ⇒ log chỉ ghi "key". Phím chức năng giữ tên riêng.
    @MainActor func testHitTargetOfCharacterKeyHasNoCharacter() throws {
        try withKeyboard { kb in
            let shift = try XCTUnwrap(kb.debugControl("Shift"))
            let delete = try XCTUnwrap(kb.debugControl(L("Xoá")))
            let space = try XCTUnwrap(kb.debugControl(L("Dấu cách")))
            XCTAssertEqual(target(shift, in: kb), "button[shift]")
            XCTAssertEqual(target(delete, in: kb), "button[delete]")
            XCTAssertEqual(target(space, in: kb), "button[space]")
            kb.debugSetPlane(numbers: true)
            kb.layoutIfNeeded()
            for ch in ["5", "0", "@", "."] {
                let key = try XCTUnwrap(kb.debugKeyButton(ch), "không thấy phím \(ch)")
                XCTAssertEqual(target(key, in: kb), "button[key]", "phím \(ch)")
            }
        }
    }

    /// Ô mẫu câu (nhãn + nội dung do người dùng soạn): log ghi loại ô, không ghi chữ trên ô.
    @MainActor func testHitTargetOfPhraseCellHasNoPhraseText() throws {
        try withKeyboard(["userTemplates": [["label": secret + " nhãn", "text": secret + " câu"]]]) { kb in
            kb.debugTapBurger()
            XCTAssertTrue(kb.debugInTemplates)
            kb.layoutIfNeeded()
            let cells = allViews(kb).compactMap { $0 as? UICollectionViewCell }
            XCTAssertFalse(cells.isEmpty, "lưới mẫu câu chưa dựng ô")
            let targets = Set(cells.flatMap { [target($0, in: kb), target($0.contentView, in: kb)] })
            XCTAssertTrue(targets.contains("view[phrase-cell]"), "\(targets)")
            XCTAssertTrue(targets.isSubset(of: ["view[phrase-cell]", "view[phrase-add]", "view[phrase-manage]"]),
                          "\(targets)")
        }
    }

    /// Quét MỌI view của bàn phím qua các bàn phím con (chữ + gợi ý, số, mẫu câu, emoji): đích của dòng
    /// HIT chỉ gồm tên cố định / tên lớp — không view nào đưa được nhãn hay tiêu đề của nó vào log.
    @MainActor func testNoViewInTheKeyboardLogsItsLabelOrTitle() throws {
        try withKeyboard(["userTemplates": [["label": secret + " nhãn", "text": secret + " câu"]]]) { kb in
            kb.showSuggestions(.init(literal: "zq", word: secret, word2: secret + " hai", emojis: ["🦄"]))
            sweep(kb, "bàn chữ + gợi ý")
            kb.showSuggestions(.init(nextWords: [secret, secret + " hai", secret + " ba"]))
            sweep(kb, "từ kế tiếp")
            kb.debugSetPlane(numbers: true)
            sweep(kb, "bàn số")
            kb.debugSetPlane(numbers: false)
            kb.debugTapBurger()
            XCTAssertTrue(kb.debugInTemplates)
            sweep(kb, "mẫu câu")
            kb.debugShowEmojiPlane()
            sweep(kb, "emoji")
        }
    }

    /// An toàn mặc định: control CHƯA khai tên (nút thêm sau này) ghi tên lớp của nó, không bao giờ
    /// nhãn / tiêu đề. Bản dev (recordsCharacters) vẫn kèm nhãn để gỡ lỗi.
    @MainActor func testUnnamedControlLogsItsClassNeverItsLabel() {
        let root = UIView()
        let b = UIButton(type: .custom)
        b.setTitle(secret, for: .normal)
        b.accessibilityLabel = secret
        root.addSubview(b)
        XCTAssertEqual(target(b, in: root), "button[?UIButton]")
        let k = KeyboardView.KeyButton()
        k.setTitle(secret, for: .normal)          // KeyButton: nhãn trợ năng mặc định = tiêu đề
        root.addSubview(k)
        XCTAssertEqual(target(k, in: root), "button[?KeyButton]")
        let plain = UIView()
        plain.accessibilityLabel = secret
        root.addSubview(plain)
        XCTAssertEqual(target(plain, in: root), "UIView")
        XCTAssertEqual(target(root, in: root), "router")
        XCTAssertEqual(target(nil, in: root), "nil")
        XCTAssertTrue(TouchLogFormat.hitTarget(b, router: root, recordsCharacters: true).contains(secret))
    }

    /// Tên trong log = chuỗi viết sẵn trong mã (+ số thứ tự). `TouchLogName` không có khởi tạo nào nhận
    /// `String` lúc chạy — đó là chốt chặn ở trình biên dịch, test chỉ ghim dạng chữ ghi ra.
    func testTouchLogNameIsFixedTextPlusIndex() {
        let name: TouchLogName = "clip-item"
        XCTAssertEqual(name.text, "clip-item")
        XCTAssertEqual(TouchLogName("slot", 2).text, "slot2")
        XCTAssertEqual(TouchLogName("slot", 2), TouchLogName("slot", 2))
        XCTAssertNotEqual(TouchLogName("slot", 2), TouchLogName("slot", 3))
    }

    /// View cha khai tên cho view con (TouchLogNaming): nút ⇒ "button[tên]", view thường ⇒ "view[tên]";
    /// view cha không biết ⇒ như chưa khai tên. Bản dev kèm nhãn SAU tên; bản phát hành thì không.
    @MainActor func testContainerNamesItsChildren() {
        let root = UIView()
        let panel = TouchLogNamingPanel()
        root.addSubview(panel)
        for v in [panel.known, panel.row, panel.unknown] as [UIView] { v.accessibilityLabel = secret }
        XCTAssertEqual(target(panel.known, in: root), "button[panel-button]")
        XCTAssertEqual(target(panel.row, in: root), "view[panel-row]")
        XCTAssertEqual(target(panel.unknown, in: root), "button[?UIButton]")
        XCTAssertEqual(TouchLogFormat.hitTarget(panel.known, router: root, recordsCharacters: true),
                       "button[panel-button \(secret)]")
        XCTAssertEqual(TouchLogFormat.declaredName(of: panel.row, upTo: root)?.text, "panel-row")
        XCTAssertNil(TouchLogFormat.declaredName(of: panel.unknown, upTo: root))
    }
}

/// Bảng giả cho test: khai tên một nút và một dòng, không khai nút còn lại.
private final class TouchLogNamingPanel: UIView, TouchLogNaming {
    let known = UIButton(type: .custom)
    let unknown = UIButton(type: .custom)
    let row = UIView()

    override init(frame: CGRect) {
        super.init(frame: frame)
        for v in [known, unknown, row] as [UIView] { addSubview(v) }
    }
    required init?(coder: NSCoder) { fatalError() }

    func touchLogName(for view: UIView) -> TouchLogName? {
        if view === known { return "panel-button" }
        if view === row { return "panel-row" }
        return nil
    }
}
