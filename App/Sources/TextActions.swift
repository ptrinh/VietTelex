// TextActions.swift
// Công cụ văn bản cho VÙNG CHỌN ở app bất kỳ: Thêm dấu (đoạn không dấu → có dấu) +
// HOA / thường / Hoa Đầu Từ / Hoa đầu câu / Xoá dấu. Gọi từ menu VietTelex (IMK) hoặc
// phím tắt Thêm dấu (TextActionHotkey). KHÔNG BAO GIỜ chạy theo phím gõ: không có
// observer, timer hay cache nào sống ngoài một lần bấm.
//
// Logic thuần dùng chung với iOS/Android, biên dịch theo đường dẫn (project.yml):
// TextTools.swift (fixture chung text-tools.txt) và AddTones.swift + lexicon.
//
// Dịch (macOS 26+): Apple Translation ngay trên máy, gói ngôn ngữ đã cài — xem
// TranslateAction.swift (chiều dịch dùng chung iOS: Translate.swift + TranslatePrefs.swift).
//
// Thêm dấu chạy trong PROCESS CON (`VietTelex --add-tones`, stdin → stdout): bảng
// lexicon/bigram/tiếng Anh giải mã ra ~1 MB heap dạng `static let` — nạp trong process
// IME thì sống tới hết phiên đăng nhập. Process con thoát là trả sạch RAM.
//
// Đọc vùng chọn: AX kAXSelectedText → IMK attributedSubstring → ⌘C (khôi phục clipboard).
// Thay: IMK insertText (thay đúng vùng chọn, không đụng clipboard) → ⌘V rồi trả lại
// clipboard cũ. Secure input / ô mật khẩu: không đọc, không copy, chỉ beep.
// Ngay trước khi ghi luôn kiểm lại app, ô, vùng chọn và clipboard (TextActionTarget):
// có gì đổi trong lúc chờ thì bỏ, không ghi và không đè clipboard mới của người dùng.

import AppKit
import Carbon.HIToolbox
import InputMethodKit

enum TextAction: String, CaseIterable {
    case addTones, upper, lower, title, sentence, stripDiacritics, translate

    /// Khoá VTLocalized (vi.lproj dịch).
    var titleKey: String {
        switch self {
        case .addTones: return "Add tones to selection"
        case .upper: return "UPPERCASE"
        case .lower: return "lowercase"
        case .title: return "Title Case"
        case .sentence: return "Sentence case"
        case .stripDiacritics: return "Remove tones"
        case .translate: return "Translate"
        }
    }

    var textTool: TextTool? {
        switch self {
        case .addTones, .translate: return nil
        case .upper: return .upper
        case .lower: return .lower
        case .title: return .title
        case .sentence: return .sentence
        case .stripDiacritics: return .stripDiacritics
        }
    }
}

// MARK: - Biến đổi (thuần, trừ Thêm dấu đi qua process con)

enum TextActionTransform {
    /// Trần độ dài vùng chọn (UTF-16) — to hơn thì không xử lý (dán nhầm cả tài liệu).
    static let maxLength = 20_000
    static let helperFlag = "--add-tones"

    /// Thêm dấu trong process hiện tại — chỉ process con và test gọi.
    static func addTonesInProcess(_ text: String) -> String {
        AddTones.restore(text.precomposedStringWithCanonicalMapping).text
    }

    /// nil = không đổi gì / không xử lý được.
    static func apply(_ action: TextAction, _ text: String, addTones: (String) -> String?) -> String? {
        guard !text.isEmpty, (text as NSString).length <= maxLength else { return nil }
        let out: String?
        if let tool = action.textTool { out = TextTools.apply(tool, text) } else { out = addTones(text) }
        guard let out, !out.isEmpty, !out.unicodeScalars.elementsEqual(text.unicodeScalars) else { return nil }
        return out
    }

    /// `main.swift` gọi đầu tiên: đang là process con thì đọc stdin, ghi kết quả, thoát.
    static func runHelperIfRequested() {
        guard CommandLine.arguments.dropFirst().first == helperFlag else { return }
        let data = FileHandle.standardInput.readDataToEndOfFile()
        let input = String(decoding: data, as: UTF8.self)
        FileHandle.standardOutput.write(Data(addTonesInProcess(input).utf8))
        exit(0)
    }

    /// Chạy process con (ĐỪNG gọi trên main — chờ tới `timeout`).
    static func addTonesViaHelper(_ text: String, timeout: TimeInterval = 5) -> String? {
        guard let exe = Bundle.main.executableURL else { return nil }
        return runHelper(exe, [helperFlag], input: Data(text.utf8), timeout: timeout)
            .map { String(decoding: $0, as: UTF8.self) }
    }

    /// stdin → stdout của một process con; nil = lỗi / mã thoát ≠ 0 / quá `timeout`. MỘT hạn
    /// chung cho ghi, đọc và chờ thoát; process con chết sớm không kéo process IME chết theo.
    static func runHelper(_ exe: URL, _ arguments: [String], input: Data, timeout: TimeInterval) -> Data? {
        let deadline = DispatchTime.now() + timeout
        let p = Process()
        p.executableURL = exe
        p.arguments = arguments
        // Môi trường trống: không thừa hưởng biến XCTest/DYLD của process cha.
        p.environment = [:]
        let inPipe = Pipe(), outPipe = Pipe()
        let toChild = inPipe.fileHandleForWriting, fromChild = outPipe.fileHandleForReading
        // Ghi vào pipe mà process con đã đóng = SIGPIPE, mặc định giết CẢ bộ gõ. Cờ này đổi
        // thành lỗi EPIPE cho riêng fd này. Không đặt được cờ thì thà không chạy.
        guard fcntl(toChild.fileDescriptor, F_SETNOSIGPIPE, 1) == 0 else { return nil }
        p.standardInput = inPipe
        p.standardOutput = outPipe
        p.standardError = FileHandle.nullDevice
        let exited = DispatchSemaphore(value: 0)
        p.terminationHandler = { _ in exited.signal() }
        do { try p.run() } catch { return nil }
        // Đọc và ghi song song: dữ liệu lớn hơn buffer pipe thì hai bên không chờ nhau mãi.
        // `write(contentsOf:)` báo lỗi Swift; `write(_:)` cũ ném NSException không bắt được.
        DispatchQueue.global(qos: .userInitiated).async {
            try? toChild.write(contentsOf: input)
            try? toChild.close()
        }
        let result = HelperOutput()
        let readDone = DispatchSemaphore(value: 0)
        DispatchQueue.global(qos: .userInitiated).async {
            result.data = try? fromChild.readToEnd() ?? Data()
            readDone.signal()
        }
        guard exited.wait(timeout: deadline) == .success else {
            kill(p.processIdentifier, SIGKILL)      // không có gì để dọn; SIGTERM có thể bị bỏ qua
            return nil
        }
        // Chỉ đọc `result` khi luồng đọc đã xong (semaphore = rào bộ nhớ).
        guard readDone.wait(timeout: deadline) == .success, p.terminationStatus == 0 else { return nil }
        return result.data
    }

    /// Hộp kết quả giữa luồng đọc và luồng gọi: ghi trước `signal`, đọc sau `wait`.
    private final class HelperOutput: @unchecked Sendable { var data: Data? }
}

// MARK: - Đọc / thay vùng chọn

/// Nơi sẽ ghi kết quả, chụp lúc đọc vùng chọn rồi chụp lại NGAY TRƯỚC khi ghi. Khác nhau ở bất
/// kỳ điểm nào ⇒ người dùng đã chuyển app / ô / vùng chọn ⇒ không ghi.
struct TextActionTarget {
    var pid: pid_t?
    /// nil = AX không đọc được ô đang gõ (cả hai lần đều nil mới coi là không đổi).
    var element: AXUIElement?
    /// Vùng chọn UTF-16 + chữ trong đó: hai đoạn giống hệt nhau vẫn phân biệt được bằng vị trí.
    var range: NSRange?
    var text: String?
    /// Số lần bấm phím/chuột THẬT của phiên — dùng khi không đọc được ô hoặc vị trí vùng chọn.
    var inputs: [UInt32] = []

    /// Thiếu ô hoặc vị trí ⇒ phần còn lại không đủ phân biệt hai chỗ cùng chữ (ô cũ vẫn giữ
    /// nguyên vùng chọn sau khi đổi focus) ⇒ kèm bộ đếm phím/chuột: bấm gì cũng là đã đổi.
    static func reading(pid: pid_t?, element: AXUIElement?, range: NSRange?, text: String?,
                        inputs: () -> [UInt32]) -> TextActionTarget {
        // Vị trí không khớp độ dài chữ (vd. (0,0)) cũng là không biết vị trí.
        let located = element != nil && range != nil && range?.length == text?.utf16.count
        return TextActionTarget(pid: pid, element: element, range: range, text: text,
                                inputs: located ? [] : inputs())
    }

    static func unchanged(_ a: TextActionTarget, _ b: TextActionTarget) -> Bool {
        guard let pid = a.pid, pid == b.pid, a.range == b.range, a.text == b.text, a.inputs == b.inputs
        else { return false }
        switch (a.element, b.element) {
        case (nil, nil): return true
        case let (x?, y?): return CFEqual(x, y)
        default: return false
        }
    }
}

enum TextActionRunner {
    /// Một thao tác tại một thời điểm, tính tới khi clipboard đã được trả lại (bấm hotkey liên
    /// tục không chồng ⌘C/⌘V lên nhau, không chụp nhầm kết quả tạm làm "clipboard gốc").
    private static var busy = false
    private static let bridge = PasteboardBridge()

    /// MAIN thread. `client` = client IMK khi gọi từ menu VietTelex; nil khi từ hotkey.
    static func run(_ action: TextAction, client: IMKTextInput?) {
        guard !busy else { return }
        guard !IsSecureEventInputEnabled() else { return fail("secure input") }
        let trusted = Accessibility.isTrusted
        let focused = trusted ? focusedElement() : nil
        if let focused, isSecureField(focused) { return fail("password field") }
        busy = true
        NotificationCenter.default.post(name: .telexResetComposition, object: nil)

        // Mốc so sánh dựng từ ĐÚNG ô và chữ vừa đọc (không đọc lần hai): app bận tới mức lần đọc
        // cuối không trả lời thì thành "đã đổi", không thành "hai lần đều nil nên giống nhau".
        if let focused, let s = axSelectedText(focused) {
            let before = target(focused, axSelectedRange(focused), s)
            transform(action, s, client: client, clipboard: nil, same: {
                let el = focusedElement()
                return TextActionTarget.unchanged(before, target(el, el.flatMap(axSelectedRange), el.flatMap(axSelectedText)))
            })
        } else if let client, let s = imkSelectedText(client) {
            let before = target(focused, client.selectedRange(), s)
            transform(action, s, client: client, clipboard: nil, same: {
                TextActionTarget.unchanged(before, target(trusted ? focusedElement() : nil,
                                                          client.selectedRange(), imkSelectedText(client)))
            })
        } else if trusted {
            // ⌘C: không đọc lại vùng chọn được (lại ⌘C) ⇒ app + ô như cũ, và chưa bấm phím hay
            // chuột nào từ lúc copy (gõ tiếp / bôi đen chỗ khác đều phải bấm).
            let before = TextActionTarget(pid: frontmostPID, element: focused)
            let sameField = {
                let el = focusedElement()                  // có thể chậm ⇒ hỏi app trước mặt SAU
                return TextActionTarget.unchanged(before, TextActionTarget(pid: frontmostPID, element: el))
            }
            bridge.copySelection(canCopy: { sameField() && !IsSecureEventInputEnabled() }) { s, snapshot in
                guard let snapshot, let s, !s.isEmpty else {
                    snapshot?.restoreIfOurs()
                    return fail("no selection (copy)")
                }
                transform(action, s, client: client, clipboard: snapshot,
                          same: { sameField() && snapshot.noInputSinceCopy() })   // AX chậm: đếm SAU cùng
            }
        } else {
            fail("no selection, no Accessibility")
        }
    }

    private static var frontmostPID: pid_t? { NSWorkspace.shared.frontmostApplication?.processIdentifier }
    private static func target(_ element: AXUIElement?, _ range: NSRange?, _ text: String?) -> TextActionTarget {
        .reading(pid: frontmostPID, element: element, range: range, text: text, inputs: bridge.inputs)
    }

    private static func transform(_ action: TextAction, _ text: String, client: IMKTextInput?,
                                  clipboard: PasteboardBridge.Snapshot?, same: @escaping () -> Bool) {
        if action == .translate {
            return translate(text, client: client, clipboard: clipboard, same: same)
        }
        let finish: (String?) -> Void = { result in
            guard let result else {
                clipboard?.restoreIfOurs()
                return fail("\(action.rawValue): unchanged")
            }
            replace(text, with: result, label: action.rawValue, client: client, clipboard: clipboard, same: same)
        }
        if action == .addTones {
            DispatchQueue.global(qos: .userInitiated).async {
                let r = TextActionTransform.apply(action, text) { TextActionTransform.addTonesViaHelper($0) }
                DispatchQueue.main.async { finish(r) }
            }
        } else {
            finish(TextActionTransform.apply(action, text) { _ in nil })
        }
    }

    // MARK: Dịch (bất đồng bộ — Apple Translation)

    /// Lần dịch đang chờ; tăng khi xong / hết giờ ⇒ kết quả về muộn bị bỏ.
    private static var translateGen = 0
    /// Trần chờ một bản dịch (gói đã cài thường < 1 s).
    static let translateTimeout: TimeInterval = 20

    private static func translate(_ text: String, client: IMKTextInput?,
                                  clipboard: PasteboardBridge.Snapshot?, same: @escaping () -> Bool) {
        guard #available(macOS 26.0, *) else {
            clipboard?.restoreIfOurs()
            return fail("translate: macOS < 26")
        }
        let target = AppState.shared.translateTarget
        guard (text as NSString).length <= TextActionTransform.maxLength,
              let pair = TranslateDirection.resolve(detected: TranslateText.detect(text, target: target),
                                                    target: target) else {
            clipboard?.restoreIfOurs()
            return fail("translate: nothing to translate")
        }
        let core = TranslateText.splitWhitespace(text).core
        translateGen &+= 1
        let gen = translateGen
        TranslateToast.show(VTLocalized("Translating…"), client: client, sticky: true)
        // Session sống trong OnDeviceTranslator.translate (Task tách khỏi main), nhả ngay sau.
        Task.detached(priority: .userInitiated) {
            let r = await OnDeviceTranslator.translate(core, pair: pair)
            DispatchQueue.main.async {
                guard gen == translateGen else { return }      // đã hết giờ
                translateGen &+= 1
                finishTranslate(r, text, pair: pair, client: client, clipboard: clipboard, same: same)
            }
        }
        DispatchQueue.main.asyncAfter(deadline: .now() + translateTimeout) {
            guard gen == translateGen else { return }
            translateGen &+= 1
            TranslateToast.hide()
            clipboard?.restoreIfOurs()
            fail("translate: timed out")
        }
    }

    private static func finishTranslate(_ r: Result<String, TranslateFailure>, _ text: String,
                                        pair: TranslateDirection.Pair, client: IMKTextInput?,
                                        clipboard: PasteboardBridge.Snapshot?, same: @escaping () -> Bool) {
        TranslateToast.hide()
        switch r {
        case .success(let out):
            let result = TranslateText.rewrap(original: text, translated: out)
            guard !TranslateText.splitWhitespace(out).core.isEmpty,
                  !result.unicodeScalars.elementsEqual(text.unicodeScalars) else {
                clipboard?.restoreIfOurs()
                return fail("translate: unchanged")
            }
            replace(text, with: result, label: "translate \(pair.source)→\(pair.target)",
                    client: client, clipboard: clipboard, same: same)
        case .failure(let f):
            clipboard?.restoreIfOurs()
            busy = false
            DebugLog.log("text-action translate \(pair.source)→\(pair.target) failed: \(f)")
            switch f {
            case .notInstalled:
                TranslateToast.show(VTLocalized("Translation pack not downloaded — open VietTelex Settings → Suggestions & tools."),
                                    client: client, sticky: false) {
                    SettingsWindowController.shared.show(tab: .tools)
                }
            case .unsupported:
                TranslateToast.show(VTLocalized("This Mac can’t translate this language pair."),
                                    client: client, sticky: false)
            case .unknownLanguage, .failed:
                NSSound.beep()
            }
        }
    }

    /// Ghi `result` đè vùng chọn nếu `same()` còn đúng NGAY lúc ghi, rồi mới nhả `busy`.
    private static func replace(_ text: String, with result: String, label: String, client: IMKTextInput?,
                                clipboard: PasteboardBridge.Snapshot?, same: @escaping () -> Bool) {
        let done: (Bool) -> Void = { written in
            guard written else { return fail("\(label): target or clipboard changed — not written") }
            busy = false
            DebugLog.log("text-action \(label): \((text as NSString).length) → \((result as NSString).length) chars")
        }
        let canWrite = { same() && !IsSecureEventInputEnabled() }
        guard let client else {
            return bridge.paste(result, restoring: clipboard, canPaste: canWrite, completion: done)
        }
        let ok = canWrite()
        if ok {
            // NotFound = thay vùng chọn hiện tại (như gõ đè lên chữ đang bôi đen) —
            // đúng cả ở app bỏ qua replacementRange.
            client.insertText(result, replacementRange: NSRange(location: NSNotFound, length: 0))
        }
        clipboard?.restoreIfOurs()
        if ok { NotificationCenter.default.post(name: .telexResetComposition, object: nil) }
        done(ok)
    }

    private static func fail(_ why: String) {
        busy = false
        DebugLog.log("text-action skipped: \(why)")
        NSSound.beep()
    }

    // MARK: AX / IMK

    private static func focusedElement() -> AXUIElement? {
        let systemWide = AXUIElementCreateSystemWide()
        AXUIElementSetMessagingTimeout(systemWide, 0.2)
        var ref: CFTypeRef?
        if AXUIElementCopyAttributeValue(systemWide, kAXFocusedUIElementAttribute as CFString, &ref) != .success {
            // Chrome có máy không trả lời câu hỏi toàn hệ thống (xem TerminalTap) ⇒ hỏi thẳng app.
            ref = nil
            guard let pid = frontmostPID else { return nil }
            let app = AXUIElementCreateApplication(pid)
            AXUIElementSetMessagingTimeout(app, 0.05)      // app treo: đừng giữ main thêm 0,2 s nữa
            guard AXUIElementCopyAttributeValue(app, kAXFocusedUIElementAttribute as CFString, &ref) == .success
            else { return nil }
        }
        guard let el = ref, CFGetTypeID(el) == AXUIElementGetTypeID() else { return nil }
        let element = el as! AXUIElement
        AXUIElementSetMessagingTimeout(element, 0.2)
        return element
    }

    private static func isSecureField(_ el: AXUIElement) -> Bool {
        var ref: CFTypeRef?
        guard AXUIElementCopyAttributeValue(el, kAXSubroleAttribute as CFString, &ref) == .success else { return false }
        return (ref as? String) == (kAXSecureTextFieldSubrole as String)
    }

    private static func axSelectedText(_ el: AXUIElement) -> String? {
        var ref: CFTypeRef?
        guard AXUIElementCopyAttributeValue(el, kAXSelectedTextAttribute as CFString, &ref) == .success,
              let s = ref as? String, !s.isEmpty else { return nil }
        return s
    }

    private static func axSelectedRange(_ el: AXUIElement) -> NSRange? {
        var ref: CFTypeRef?
        guard AXUIElementCopyAttributeValue(el, kAXSelectedTextRangeAttribute as CFString, &ref) == .success,
              let v = ref, CFGetTypeID(v) == AXValueGetTypeID() else { return nil }
        var r = CFRange()
        guard AXValueGetValue(v as! AXValue, .cfRange, &r) else { return nil }
        return NSRange(location: r.location, length: r.length)
    }

    private static func imkSelectedText(_ client: IMKTextInput) -> String? {
        let sel = client.selectedRange()
        guard sel.location != NSNotFound, sel.length > 0,
              sel.length <= TextActionTransform.maxLength,
              let s = client.attributedSubstring(from: sel)?.string,
              (s as NSString).length == sel.length else { return nil }
        return s
    }
}

// MARK: - Clipboard (⌘C / ⌘V) — luôn trả lại nội dung cũ

struct PasteboardBridge {
    /// Toàn bộ item + mọi kiểu dữ liệu của clipboard lúc chụp.
    final class Snapshot {
        private let pb: NSPasteboard
        private let items: [[(NSPasteboard.PasteboardType, Data)]]
        /// `changeCount` của nội dung MÌNH đặt vào gần nhất (hoặc lúc chụp). Khác số hiện tại =
        /// người dùng / app khác đã copy thứ mới ⇒ không được đè.
        fileprivate(set) var ours: Int
        init(_ pb: NSPasteboard = .general) {
            self.pb = pb
            ours = pb.changeCount
            items = (pb.pasteboardItems ?? []).map { item in
                item.types.compactMap { t in item.data(forType: t).map { (t, $0) } }
            }
        }
        /// Chưa có phím / chuột thật nào từ NGAY TRƯỚC ⌘C (không phải từ lúc copy xong: app chép
        /// chậm thì cú bấm xen giữa cũng đã đổi vùng chọn).
        fileprivate(set) var noInputSinceCopy: () -> Bool = { true }
        var isOurs: Bool { pb.changeCount == ours }
        func restoreIfOurs() { if isOurs { restore() } }
        func restore() {
            pb.clearContents()
            let restored: [NSPasteboardItem] = items.map { pairs in
                let it = NSPasteboardItem()
                for (t, d) in pairs { it.setData(d, forType: t) }
                return it
            }
            if !restored.isEmpty { pb.writeObjects(restored) }
            ours = pb.changeCount
        }
    }

    /// Quy ước nspasteboard.org: trình quản lý clipboard bỏ qua nội dung tạm của mình.
    static let transientType = NSPasteboard.PasteboardType("org.nspasteboard.TransientType")

    // Thay được trong test: clipboard riêng, không phím thật, không gửi ⌘C/⌘V thật.
    var pb: NSPasteboard = .general
    var modifiersHeld: () -> Bool = {
        !CGEventSource.flagsState(.combinedSessionState)
            .intersection([.maskCommand, .maskControl, .maskAlternate, .maskShift]).isEmpty
    }
    var post: (Character) -> Void = { PasteboardBridge.postCommand($0) }
    /// Bộ đếm sự kiện PHẦN CỨNG (.hidSystemState): ⌘C/⌘V và phím dò do chính bộ gõ gửi không tính.
    var inputs: () -> [UInt32] = {
        [CGEventType.leftMouseDown, .rightMouseDown, .keyDown].map {
            CGEventSource.counterForEventType(.hidSystemState, eventType: $0)
        }
    }

    /// `canCopy` hỏi ngay trước ⌘C. Chữ nil = bỏ; có snapshot thì bên gọi `restoreIfOurs()`,
    /// không có thì không được đụng clipboard.
    func copySelection(canCopy: @escaping () -> Bool, _ completion: @escaping (String?, Snapshot?) -> Void) {
        whenModifiersReleased { released in
            guard released else { return completion(nil, nil) }
            let snapshot = Snapshot(pb)                    // có thể chậm ⇒ trước canCopy (xem paste)
            let before = snapshot.ours, inputsBefore = inputs()
            snapshot.noInputSinceCopy = { inputs() == inputsBefore }
            guard canCopy(), snapshot.isOurs, snapshot.noInputSinceCopy() else { return completion(nil, nil) }
            var last = before
            var mine: Int?         // số của nội dung chắc chắn do ⌘C này: tới lúc đó chưa ai bấm gì
            let finish = {
                // Đã bấm phím / chuột trong lúc chờ ⇒ bỏ. Trả bản cũ chỉ khi clipboard vẫn là
                // `mine`; còn lại có thể là thứ người dùng vừa copy ⇒ để nguyên.
                guard snapshot.noInputSinceCopy() else {
                    guard let mine else { return completion(nil, nil) }
                    snapshot.ours = mine
                    return completion(nil, snapshot)
                }
                snapshot.ours = last
                completion(pb.string(forType: .string), snapshot)
            }
            post("c")
            Self.poll(tries: 25) {
                // Đứng yên qua một nhịp mới nhận: app ghi clipboard làm hai bước thì số của
                // bước đầu không phải số cuối, và clipboard gốc sẽ không được trả lại.
                let now = pb.changeCount
                if now != before, snapshot.noInputSinceCopy() { mine = now }
                guard now != before, now == last else { last = now; return false }
                finish()
                return true
            } timeout: {
                if last != before { finish() } else { completion(nil, nil) }
            }
        }
    }

    /// `canPaste` hỏi ngay trước ⌘V. `completion` chạy khi clipboard đã trả lại xong;
    /// false = đã bỏ (đích hoặc clipboard đổi, phím bổ trợ không nhả), không có gì được dán.
    func paste(_ text: String, restoring snapshot: Snapshot?, canPaste: @escaping () -> Bool,
               completion: @escaping (Bool) -> Void) {
        whenModifiersReleased { released in
            guard released else {
                snapshot?.restoreIfOurs()
                return completion(false)
            }
            // Chụp TRƯỚC, hỏi SAU: đọc clipboard có thể chờ app nguồn tạo dữ liệu (ảnh lớn, Office).
            let original = snapshot ?? Snapshot(pb)
            guard canPaste(), original.isOurs else {
                snapshot?.restoreIfOurs()
                return completion(false)
            }
            pb.clearContents()
            pb.setString(text, forType: .string)
            pb.setData(Data(), forType: Self.transientType)
            original.ours = pb.changeCount
            post("v")
            // App đọc clipboard bất đồng bộ sau ⌘V — trả lại sớm quá thì nó dán bản cũ.
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.6) {
                original.restoreIfOurs()
                completion(true)
            }
        }
    }

    /// Hotkey (⌃⌥T…) còn đang giữ thì ⌘C gửi đi thành ⌃⌥⌘C — đợi nhả (tối đa ~1s).
    /// `body(false)` = vẫn giữ: bên gọi phải bỏ, không gửi phím.
    private func whenModifiersReleased(_ body: @escaping (Bool) -> Void) {
        Self.poll(tries: 50) {
            guard !modifiersHeld() else { return false }
            body(true)
            return true
        } timeout: { body(false) }
    }

    private static func poll(tries: Int, _ check: @escaping () -> Bool, timeout: @escaping () -> Void) {
        if check() { return }
        guard tries > 0 else { return timeout() }
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.02) { poll(tries: tries - 1, check, timeout: timeout) }
    }

    /// ⌘ + phím ra `letter` trên layout đang dùng (Dvorak: phím khác QWERTY).
    static func keyCode(for letter: Character) -> CGKeyCode {
        let fallback: CGKeyCode = letter == "c" ? CGKeyCode(kVK_ANSI_C) : CGKeyCode(kVK_ANSI_V)
        guard let ascii = letter.asciiValue,
              let src = TISCopyCurrentKeyboardLayoutInputSource()?.takeRetainedValue(),
              let t = KeyboardLayoutTranslator(layoutID: "live", source: src),
              let code = t.keyCode(forASCII: ascii, shift: false) else { return fallback }
        return CGKeyCode(code)
    }

    private static func postCommand(_ letter: Character) {
        let src = CGEventSource(stateID: .privateState)
        src?.userData = SyntheticKeyboard.magic       // tap/IMK nhận ra là phím của mình
        let key = keyCode(for: letter)
        guard let down = CGEvent(keyboardEventSource: src, virtualKey: key, keyDown: true),
              let up = CGEvent(keyboardEventSource: src, virtualKey: key, keyDown: false) else { return }
        down.flags = .maskCommand
        up.flags = .maskCommand
        down.post(tap: .cgSessionEventTap)
        up.post(tap: .cgSessionEventTap)
    }
}
