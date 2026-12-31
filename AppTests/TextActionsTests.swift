// TextActionsTests — công cụ văn bản + Thêm dấu trên macOS: cùng fixture với iOS/Android
// (iOS/KeyboardTests/Fixtures) để bản biên dịch chung trong app Mac cho đúng kết quả;
// process con --add-tones; clipboard trả lại nguyên vẹn; hotkey.
import AppKit
import XCTest
import Carbon.HIToolbox
@testable import VietTelex

final class TextActionsTests: XCTestCase {
    private static let fixtures = URL(fileURLWithPath: #filePath)
        .deletingLastPathComponent().deletingLastPathComponent()
        .appendingPathComponent("iOS/KeyboardTests/Fixtures")

    private func fixtureLines(_ name: String) throws -> [String] {
        let s = try String(contentsOf: Self.fixtures.appendingPathComponent(name), encoding: .utf8)
        return s.components(separatedBy: "\n").filter { !$0.isEmpty && !$0.hasPrefix("#") }
    }

    func testTextToolsSharedFixture() throws {
        let lines = try fixtureLines("text-tools.txt")
        XCTAssertGreaterThan(lines.count, 10)
        func unesc(_ s: String) -> String {
            s.replacingOccurrences(of: "␣", with: " ").replacingOccurrences(of: "⏎", with: "\n")
        }
        for line in lines {
            let c = line.components(separatedBy: "|")
            XCTAssertEqual(c.count, 3, line)
            let nfd = c[0].hasSuffix("@nfd")
            guard let tool = TextTool(rawValue: nfd ? String(c[0].dropLast(4)) : c[0]) else {
                XCTFail("op lạ: \(line)"); continue
            }
            var input = unesc(c[1])
            if nfd { input = input.decomposedStringWithCanonicalMapping }
            XCTAssertTrue(TextTools.apply(tool, input).unicodeScalars.elementsEqual(unesc(c[2]).unicodeScalars), line)
        }
    }

    func testAddTonesSharedFixture() throws {
        for line in try fixtureLines("add-tones.txt") {
            let c = line.components(separatedBy: "\t")
            guard c.count == 2 else { continue }
            XCTAssertEqual(TextActionTransform.addTonesInProcess(c[0]), c[1], line)
        }
    }

    func testApplyMapsActionsAndRejectsNoOps() {
        let noHelper: (String) -> String? = { _ in XCTFail("không được gọi Thêm dấu"); return nil }
        XCTAssertEqual(TextActionTransform.apply(.upper, "tiếng việt", addTones: noHelper), "TIẾNG VIỆT")
        XCTAssertEqual(TextActionTransform.apply(.lower, "TIẾNG Việt", addTones: noHelper), "tiếng việt")
        XCTAssertEqual(TextActionTransform.apply(.title, "tiếng việt", addTones: noHelper), "Tiếng Việt")
        XCTAssertEqual(TextActionTransform.apply(.sentence, "xin chào. tạm biệt", addTones: noHelper),
                       "Xin chào. Tạm biệt")
        XCTAssertEqual(TextActionTransform.apply(.stripDiacritics, "Đường phố", addTones: noHelper), "Duong pho")
        // Không đổi gì ⇒ nil (không đụng vào ô, không đụng clipboard).
        XCTAssertNil(TextActionTransform.apply(.upper, "ABC", addTones: noHelper))
        XCTAssertNil(TextActionTransform.apply(.upper, "", addTones: noHelper))
        XCTAssertNil(TextActionTransform.apply(.lower, String(repeating: "A", count: TextActionTransform.maxLength + 1),
                                               addTones: noHelper))
        XCTAssertEqual(TextActionTransform.apply(.addTones, "toi di", addTones: { _ in "tôi đi" }), "tôi đi")
        XCTAssertNil(TextActionTransform.apply(.addTones, "hello", addTones: { $0 }))
        XCTAssertNil(TextActionTransform.apply(.addTones, "toi", addTones: { _ in nil }))
    }

    /// Process con thật (chính binary app, cờ --add-tones): cùng kết quả với bản trong process.
    func testAddTonesHelperProcess() {
        let input = "Toi di hoc, hom nay troi dep!\nkhong co gi"
        XCTAssertEqual(TextActionTransform.addTonesViaHelper(input),
                       "Tôi đi học, hôm nay trời đẹp!\nkhông có gì")
        XCTAssertEqual(TextActionTransform.addTonesViaHelper(""), "")
    }

    func testPasteboardSnapshotRestoresAllTypes() {
        let pb = NSPasteboard(name: NSPasteboard.Name("vt.test.\(UUID().uuidString)"))
        defer { pb.releaseGlobally() }
        let custom = NSPasteboard.PasteboardType("com.viettelex.test")
        pb.clearContents()
        let item = NSPasteboardItem()
        item.setString("gốc", forType: .string)
        item.setData(Data([1, 2, 3]), forType: custom)
        pb.writeObjects([item])
        let snap = PasteboardBridge.Snapshot(pb)
        pb.clearContents()
        pb.setString("tạm", forType: .string)
        snap.restore()
        XCTAssertEqual(pb.string(forType: .string), "gốc")
        XCTAssertEqual(pb.data(forType: custom), Data([1, 2, 3]))
        // Clipboard rỗng lúc chụp ⇒ trả lại rỗng.
        pb.clearContents()
        let empty = PasteboardBridge.Snapshot(pb)
        pb.setString("x", forType: .string)
        empty.restore()
        XCTAssertNil(pb.string(forType: .string))
    }

    // MARK: process con chết sớm / treo

    private func helper(_ path: String, _ args: [String] = [], input: Data = Data(), timeout: TimeInterval = 5) -> Data? {
        TextActionTransform.runHelper(URL(fileURLWithPath: path), args, input: input, timeout: timeout)
    }

    /// Trước đây: ghi vào pipe đã đóng ⇒ SIGPIPE giết cả bộ gõ (tới đây là test host chết).
    func testHelperExitingEarlyDoesNotKillHost() {
        for size in [10, 1_000_000] {
            XCTAssertNil(helper("/usr/bin/false", input: Data(repeating: 65, count: size)))
            // Thoát 0 mà chưa đọc: ghi vẫn hỏng giữa chừng, tiến trình cha vẫn sống.
            XCTAssertEqual(helper("/usr/bin/true", input: Data(repeating: 65, count: size)), Data())
        }
        XCTAssertNil(helper("/khong/co/file"))
    }

    func testHelperLargeRoundTripAndTimeout() {
        let big = Data(repeating: 66, count: 1_000_000)      // > buffer pipe ở cả hai chiều
        XCTAssertEqual(helper("/bin/cat", input: big), big)
        // Không đọc stdin, không thoát: hạn chung tính cả lúc ghi đang nghẽn.
        let t0 = Date()
        XCTAssertNil(helper("/bin/sleep", ["30"], input: big, timeout: 0.3))
        XCTAssertLessThan(Date().timeIntervalSince(t0), 3)
        // Con thoát nhưng để cháu giữ stdout: hết hạn thì trả nil, không treo.
        XCTAssertNil(helper("/bin/sh", ["-c", "/bin/sleep 3 & exit 0"], timeout: 0.5))
    }

    // MARK: đích ghi

    func testTargetUnchanged() {
        let el = AXUIElementCreateApplication(getpid()), other = AXUIElementCreateApplication(1)
        func t(_ pid: pid_t? = 5, _ e: AXUIElement? = nil, _ loc: Int = 3, _ s: String? = "toi",
               _ n: [UInt32] = []) -> TextActionTarget {
            TextActionTarget(pid: pid, element: e, range: NSRange(location: loc, length: 3), text: s, inputs: n)
        }
        XCTAssertTrue(TextActionTarget.unchanged(t(5, el), t(5, AXUIElementCreateApplication(getpid()))))
        XCTAssertTrue(TextActionTarget.unchanged(t(), t()))
        XCTAssertFalse(TextActionTarget.unchanged(t(5, el), t(6, el)), "app khác")
        XCTAssertFalse(TextActionTarget.unchanged(t(nil), t(nil)), "không biết app nào")
        XCTAssertFalse(TextActionTarget.unchanged(t(5, el), t(5, other)), "ô khác")
        XCTAssertFalse(TextActionTarget.unchanged(t(5, el), t(5, nil)), "mất dấu ô")
        XCTAssertFalse(TextActionTarget.unchanged(t(5, el, 3), t(5, el, 40)), "đoạn giống hệt ở chỗ khác")
        XCTAssertFalse(TextActionTarget.unchanged(t(5, el, 3, "toi"), t(5, el, 3, "anh")))
        // App bận, lần đọc cuối không trả lời gì: mốc luôn có ô + chữ nên thành "đã đổi".
        XCTAssertFalse(TextActionTarget.unchanged(t(5, el), TextActionTarget(pid: 5)))
        XCTAssertFalse(TextActionTarget.unchanged(t(5, el, 3, "toi", [1]), t(5, el, 3, "toi", [2])), "đã bấm phím/chuột")
    }

    // MARK: clipboard khi có thay đổi xen giữa

    /// Clipboard riêng + app giả (⌘C chép "vùng chọn"); không đụng clipboard hay phím thật.
    private final class FakeApp {
        let pb = NSPasteboard(name: NSPasteboard.Name("vt.test.\(UUID().uuidString)"))
        var held = false
        var sent: [Character] = []
        var pasted: String?
        var onCopy: (() -> Void)?
        var clicks: UInt32 = 0
        lazy var bridge = PasteboardBridge(pb: pb, modifiersHeld: { [unowned self] in held }, post: { [unowned self] c in
            sent.append(c)
            if c == "c" { if let onCopy { onCopy() } else { set("vùng chọn") } } else { pasted = text }
        }, inputs: { [unowned self] in [clicks] })
        init() { set("gốc") }
        deinit { pb.releaseGlobally() }
        var text: String? { pb.string(forType: .string) }
        func set(_ s: String) { pb.clearContents(); pb.setString(s, forType: .string) }
        func copy(canCopy: Bool = true) -> (text: String?, snapshot: PasteboardBridge.Snapshot?) {
            var r: (String?, PasteboardBridge.Snapshot?)?
            bridge.copySelection(canCopy: { canCopy }) { r = ($0, $1) }
            spin { r != nil }
            return r ?? (nil, nil)
        }
        func paste(_ s: String, _ snap: PasteboardBridge.Snapshot?, canPaste: @escaping () -> Bool = { true }) -> Bool? {
            var r: Bool?
            bridge.paste(s, restoring: snap, canPaste: canPaste) { r = $0 }
            spin { r != nil }
            return r
        }
        func spin(_ until: () -> Bool) {
            let end = Date() + 4
            while !until(), Date() < end { RunLoop.main.run(until: Date() + 0.01) }
        }
    }

    func testCopyPasteRestoresClipboard() {
        let a = FakeApp()
        let c = a.copy()
        XCTAssertEqual(c.text, "vùng chọn")
        XCTAssertEqual(a.paste("kết quả", c.snapshot), true)
        XCTAssertEqual(a.pasted, "kết quả")
        XCTAssertEqual(a.text, "gốc")
        XCTAssertEqual(a.paste("lần hai", nil), true)       // không có snapshot: tự chụp
        XCTAssertEqual(a.text, "gốc")
    }

    /// `completion` (nơi runner nhả `busy`) chỉ chạy SAU khi clipboard đã trả lại.
    func testPasteCompletesOnlyAfterRestore() {
        let a = FakeApp()
        var atCompletion: String?
        a.bridge.paste("kết quả", restoring: nil, canPaste: { true }) { _ in atCompletion = a.text }
        XCTAssertNil(atCompletion)
        XCTAssertEqual(a.text, "kết quả")
        a.spin { atCompletion != nil }
        XCTAssertEqual(atCompletion, "gốc")
    }

    func testNewerClipboardIsNeverOverwritten() {
        // Copy B trong lúc chờ kết quả: không dán, không trả bản cũ đè lên B.
        let a = FakeApp()
        let c = a.copy()
        a.set("B")
        c.snapshot?.restoreIfOurs()
        XCTAssertEqual(a.text, "B")
        XCTAssertEqual(a.paste("kết quả", c.snapshot), false)
        XCTAssertNil(a.pasted)
        XCTAssertEqual(a.text, "B")
        // Copy B ngay sau ⌘V: cũng giữ B.
        var done = false
        a.bridge.paste("kết quả", restoring: nil, canPaste: { true }) { _ in done = true }
        a.set("B2")
        a.spin { done }
        XCTAssertEqual(a.text, "B2")
    }

    func testChangedTargetOrHeldModifierCancels() {
        let a = FakeApp()
        let c = a.copy()
        XCTAssertEqual(a.paste("kết quả", c.snapshot, canPaste: { false }), false)
        XCTAssertEqual(a.sent, ["c"])
        XCTAssertEqual(a.text, "gốc", "bỏ thì trả clipboard")
        XCTAssertNil(a.copy(canCopy: false).snapshot)
        a.held = true
        XCTAssertNil(a.copy().snapshot)
        XCTAssertEqual(a.paste("kết quả", nil), false)
        XCTAssertEqual(a.sent, ["c"], "phím bổ trợ còn giữ thì không gửi ⌘C/⌘V")
        XCTAssertEqual(a.text, "gốc")
    }

    /// Clipboard mà app nguồn chỉ tạo dữ liệu khi được hỏi: đọc lâu, trong lúc đó mọi thứ đổi được.
    private final class SlowItem: NSObject, NSPasteboardItemDataProvider {
        var onRead: () -> Void = {}
        func pasteboard(_ pb: NSPasteboard?, item: NSPasteboardItem, provideDataForType type: NSPasteboard.PasteboardType) {
            onRead()
            item.setString("chậm", forType: type)
        }
        func put(on pb: NSPasteboard) {
            let it = NSPasteboardItem()
            it.setDataProvider(self, forTypes: [.string])
            pb.clearContents()
            pb.writeObjects([it])
        }
    }

    func testTargetChangingWhileClipboardIsReadSendsNothing() {
        let a = FakeApp(), slow = SlowItem()
        var here = true, reads = 0
        slow.onRead = { here = false; reads += 1 }
        slow.put(on: a.pb)
        XCTAssertEqual(a.paste("kết quả", nil, canPaste: { here }), false)
        XCTAssertEqual(reads, 1)
        XCTAssertEqual(a.text, "chậm", "bỏ thì clipboard còn nguyên")
        here = true
        slow.put(on: a.pb)
        var copied: Bool?
        a.bridge.copySelection(canCopy: { here }) { s, _ in copied = s != nil }
        a.spin { copied != nil }
        XCTAssertEqual(copied, false)
        XCTAssertEqual(reads, 2)
        XCTAssertEqual(a.sent, [], "đích đã đổi: không gửi ⌘C lẫn ⌘V")
    }

    /// Không đọc được ô (chưa cấp Trợ năng) hoặc vị trí vùng chọn: chữ và vị trí vẫn y nguyên mà
    /// đã bấm phím / chuột thì coi là đã đổi chỗ. Đọc đủ cả hai thì phím không liên quan.
    func testInputCountsOnlyWhenFieldOrRangeIsUnknown() {
        let el = AXUIElementCreateApplication(getpid()), r = NSRange(location: 3, length: 3)
        func moved(_ e: AXUIElement?, _ r: NSRange?) -> Bool {
            var n: UInt32 = 0
            let read = { TextActionTarget.reading(pid: 5, element: e, range: r, text: "toi", inputs: { [n] }) }
            let before = read()
            XCTAssertTrue(TextActionTarget.unchanged(before, read()))
            n += 1
            return !TextActionTarget.unchanged(before, read())
        }
        XCTAssertTrue(moved(nil, r))
        XCTAssertTrue(moved(el, nil))
        XCTAssertTrue(moved(el, NSRange(location: 0, length: 0)))
        XCTAssertFalse(moved(el, r))
    }

    /// Click trong lúc app còn đang chép (⌘C chậm) hoặc sau đó đều tính là đã đổi chỗ.
    func testInputDuringOrAfterCopyIsNoticed() {
        let a = FakeApp()
        XCTAssertEqual(a.copy().snapshot?.noInputSinceCopy(), true)
        a.onCopy = {
            a.clicks += 1
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.1) { a.set("vùng chọn") }
        }
        XCTAssertNil(a.copy().text)
        // Không có vùng chọn nên ⌘C của mình không chép gì, người dùng tự copy B trong lúc chờ.
        a.onCopy = { a.clicks += 1; a.set("B") }
        let b = a.copy()
        XCTAssertNil(b.text)
        b.snapshot?.restoreIfOurs()
        XCTAssertEqual(a.text, "B")
        a.onCopy = nil
        // Copy xong rồi mới bấm phím, trước khi mình kịp nhận: vẫn biết là của mình nên trả lại.
        a.set("gốc")
        a.onCopy = {
            a.set("vùng chọn")
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.005) { a.clicks += 1 }
        }
        let typed = a.copy()
        XCTAssertNil(typed.text)
        typed.snapshot?.restoreIfOurs()
        XCTAssertEqual(a.text, "gốc")
        a.onCopy = nil
        a.set("B")
        // Click trong lúc còn đang hỏi đích (AX chậm): chưa gửi ⌘C, clipboard còn nguyên.
        a.sent = []
        var refused = false
        a.bridge.copySelection(canCopy: { a.clicks += 1; return true }) { s, _ in refused = s == nil }
        a.spin { refused }
        XCTAssertTrue(refused)
        XCTAssertEqual(a.sent, [])
        XCTAssertEqual(a.text, "B")
        let c = a.copy()
        a.clicks += 1
        XCTAssertEqual(c.snapshot?.noInputSinceCopy(), false)
    }

    /// App ghi clipboard làm hai bước (hai changeCount): vẫn nhận ra là của mình và trả lại.
    func testTwoStepCopyStillRestores() {
        let a = FakeApp()
        a.onCopy = {
            a.pb.clearContents()
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.01) { a.set("vùng chọn") }
        }
        let c = a.copy()
        XCTAssertEqual(c.text, "vùng chọn")
        c.snapshot?.restoreIfOurs()
        XCTAssertEqual(a.text, "gốc")
    }

    func testHotkeyChoices() {
        XCTAssertNil(TextActionHotkey.carbonModifiers(for: "off"))
        XCTAssertNil(TextActionHotkey.carbonModifiers(for: "rác"))
        for c in TextActionHotkey.choices where c.id != "off" {
            XCTAssertNotNil(TextActionHotkey.carbonModifiers(for: c.id), c.id)
            XCTAssertFalse(c.label.isEmpty)
        }
    }

    /// Phím tắt mở Công cụ: mỗi lựa chọn ↔ đúng modifier Carbon, phím C; id của slot này
    /// không lọt sang slot kia (một id Thêm dấu lưu nhầm không được đăng ký phím C).
    func testToolsPanelHotkeyChoices() {
        XCTAssertEqual(TextActionHotkey.toolsChoices.map(\.id),
                       ["off", "ctrl-opt-c", "ctrl-shift-c", "ctrl-opt-cmd-c"])
        XCTAssertNil(TextActionHotkey.carbonModifiers(for: "off", slot: .toolsPanel))
        XCTAssertEqual(TextActionHotkey.carbonModifiers(for: "ctrl-opt-c", slot: .toolsPanel),
                       UInt32(controlKey | optionKey))
        XCTAssertEqual(TextActionHotkey.carbonModifiers(for: "ctrl-shift-c", slot: .toolsPanel),
                       UInt32(controlKey | shiftKey))
        XCTAssertEqual(TextActionHotkey.carbonModifiers(for: "ctrl-opt-cmd-c", slot: .toolsPanel),
                       UInt32(controlKey | optionKey | cmdKey))
        XCTAssertNil(TextActionHotkey.carbonModifiers(for: "ctrl-opt-t", slot: .toolsPanel))
        XCTAssertNil(TextActionHotkey.carbonModifiers(for: "ctrl-opt-c", slot: .addTones))
        XCTAssertNil(TextActionHotkey.carbonModifiers(for: "ctrl-opt-c"))   // API cũ = Thêm dấu
        XCTAssertEqual(TextActionHotkey.keyCode(for: .toolsPanel), kVK_ANSI_C)
        XCTAssertEqual(TextActionHotkey.keyCode(for: .addTones), kVK_ANSI_T)
        // Hai slot không bao giờ trùng tổ hợp (khác phím).
        XCTAssertNotEqual(TextActionHotkey.keyCode(for: .toolsPanel), TextActionHotkey.keyCode(for: .addTones))
        XCTAssertEqual(TextActionHotkey.cocoaModifiers(for: "ctrl-opt-cmd-c", slot: .toolsPanel),
                       [.control, .option, .command])
    }

    /// Handler chung định tuyến theo (chữ ký, id): VTTH/1 → Thêm dấu, VTTH/2 → Công cụ;
    /// phím số của bảng Công cụ (chữ ký VTTP, id 0…) và id lạ thì bỏ qua.
    func testHotkeyRouting() {
        let sig = TextActionHotkey.signature
        XCTAssertEqual(TextActionHotkey.route(signature: sig, id: 1), .addTones)
        XCTAssertEqual(TextActionHotkey.route(signature: sig, id: 2), .toolsPanel)
        XCTAssertNil(TextActionHotkey.route(signature: sig, id: 0))
        XCTAssertNil(TextActionHotkey.route(signature: sig, id: 99))
        let panelSig: OSType = 0x5654_5450   // "VTTP" — TextToolsPanel
        for id in UInt32(0)..<UInt32(TextToolsPanelLogic.bindings.count) {
            XCTAssertNil(TextActionHotkey.route(signature: panelSig, id: id))
        }
    }

    /// Bảng đang mở nhận ra phím tắt của chính nó (để không tự đóng rồi bị mở lại).
    func testIsToolsPanelHotkey() {
        XCTAssertTrue(TextActionHotkey.isToolsPanelHotkey(keyCode: kVK_ANSI_C, flags: [.control, .option],
                                                          choice: "ctrl-opt-c"))
        XCTAssertTrue(TextActionHotkey.isToolsPanelHotkey(keyCode: kVK_ANSI_C, flags: [.control, .option, .capsLock],
                                                          choice: "ctrl-opt-c"))
        XCTAssertFalse(TextActionHotkey.isToolsPanelHotkey(keyCode: kVK_ANSI_C, flags: [.control, .option, .command],
                                                           choice: "ctrl-opt-c"))
        XCTAssertFalse(TextActionHotkey.isToolsPanelHotkey(keyCode: kVK_ANSI_T, flags: [.control, .option],
                                                           choice: "ctrl-opt-c"))
        XCTAssertFalse(TextActionHotkey.isToolsPanelHotkey(keyCode: kVK_ANSI_C, flags: [.control, .option],
                                                           choice: "off"))
    }

    /// Mặc định tắt (khoá vắng ⇒ "off" ⇒ không đăng ký gì); giá trị đặt đọc lại đúng.
    func testToolsPanelHotkeyDefaultOff() {
        let s = AppState.shared
        let saved = s.defaults.object(forKey: "toolsPanelHotkey")
        defer {
            if let saved { s.defaults.set(saved, forKey: "toolsPanelHotkey") }
            else { s.defaults.removeObject(forKey: "toolsPanelHotkey") }
        }
        s.defaults.removeObject(forKey: "toolsPanelHotkey")
        XCTAssertEqual(s.toolsPanelHotkey, "off")
        XCTAssertNil(TextActionHotkey.carbonModifiers(for: s.toolsPanelHotkey, slot: .toolsPanel))
        s.toolsPanelHotkey = "ctrl-shift-c"
        XCTAssertEqual(s.toolsPanelHotkey, "ctrl-shift-c")
    }

    /// Mọi nhãn menu có bản tiếng Việt (thiếu thì menu hiện tiếng Anh giữa UI Việt).
    func testMenuTitlesHaveVietnamese() throws {
        let path = try XCTUnwrap(Bundle.main.path(forResource: "vi", ofType: "lproj"))
        let vi = try XCTUnwrap(Bundle(path: path))
        for a in TextAction.allCases {
            XCTAssertNotEqual(vi.localizedString(forKey: a.titleKey, value: "∅", table: nil), "∅", a.titleKey)
        }
        XCTAssertEqual(vi.localizedString(forKey: "Add tones to selection", value: nil, table: nil),
                       "Thêm dấu cho vùng chọn")
        XCTAssertEqual(TextAction.allCases.compactMap(\.textTool).count, TextTool.allCases.count)
    }
}
