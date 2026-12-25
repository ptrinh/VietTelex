// TypingField.swift — ô nhập mô phỏng có CON TRỎ, cho bài "gõ như người thật".
//
// `Sim` (Simulator.swift) chỉ gõ tới, luôn ở cuối văn bản: đủ để chấm điểm câu. Ô này thêm những
// gì người thật làm với văn bản đã có — ⌫ qua dấu cách vào từ trước, mũi tên, bấm chuột, bật/tắt
// bộ gõ — và nối engine đúng thứ tự controller macOS (TelexInputController / TerminalTap):
//   • chữ: engine rỗng ⇒ thử "Sửa dấu từ đã gõ" (seed từ liền trước con trỏ) rồi feed;
//   • ⌫: engine rỗng ⇒ hoàn tác lần sửa vừa rồi → mở lại từ vừa chốt (#40, #227) → ⌫ thường;
//   • ranh giới: commitBoundary → sửa ngược → noteBoundaryCharacter → ghi hoàn tác → chèn ký tự;
//   • mũi tên: chốt từ + forgetLastCommit; bấm chuột: reset; Enter: chốt, forget, resetContext.
//
// Khác host thật ở một điểm CỐ Ý: host đọc lại màn hình và im lặng bỏ qua khi engine nói sai; ở
// đây engine nói sai là LỖI. Mỗi lệnh sửa được đối chiếu với sổ RIÊNG của ô (từ đang gõ bắt đầu ở
// đâu, con trỏ nhảy lần cuối ở đâu, các từ đã chốt), không phải với điều engine tự nhận.

import TelexCore

/// Một thao tác của người gõ.
public enum TypingEvent: Equatable, Sendable {
    case key(Character)         // chữ, số, dấu câu, dấu cách
    case backspace, enter
    case left(Int), right(Int)  // mũi tên, n lần
    case click(fromEnd: Int)    // bấm chuột, tính từ CUỐI văn bản (bớt phím phía trước vẫn đúng chỗ)
    case toggle                 // Việt ⇄ Anh

    /// Dạng in / dạng lưu file: ký tự gõ để nguyên, thao tác trong ngoặc nhọn.
    public static func text(_ events: [TypingEvent]) -> String {
        events.map { e in
            switch e {
            case let .key(c): return String(c)
            case .backspace: return "{bs}"
            case .enter: return "{enter}"
            case let .left(n): return "{left \(n)}"
            case let .right(n): return "{right \(n)}"
            case let .click(n): return "{click \(n)}"
            case .toggle: return "{toggle}"
            }
        }.joined()
    }

    /// Ngược lại của `text`. nil = sai cú pháp.
    public static func parse(_ s: String) -> [TypingEvent]? {
        var out: [TypingEvent] = [], rest = Substring(s)
        while let c = rest.first {
            guard c == "{" else { out.append(.key(c)); rest.removeFirst(); continue }
            guard let close = rest.firstIndex(of: "}") else { return nil }
            let f = rest[rest.index(after: rest.startIndex)..<close].split(separator: " ")
            let n = f.count > 1 ? Int(f[1]) : nil
            switch (f.first, n) {
            case ("bs", _): out.append(.backspace)
            case ("enter", _): out.append(.enter)
            case ("toggle", _): out.append(.toggle)
            case let ("left", n?): out.append(.left(n))
            case let ("right", n?): out.append(.right(n))
            case let ("click", n?): out.append(.click(fromEnd: n))
            default: return nil
            }
            rest = rest[rest.index(after: close)...]
        }
        return out
    }
}

public struct TypingField {
    /// Điều bị vi phạm (docs/REGRESSION.md "Gõ như người thật").
    public enum Rule: String, Sendable {
        /// Màn hình khác chữ engine đang giữ.
        case screenMismatch = "màn hình khác engine"
        /// Lệnh sửa xoá quá đầu từ đang gõ.
        case overDelete = "xoá quá từ đang gõ"
        /// Chữ ngoài vùng được phép đổi.
        case outsideChanged = "chữ ngoài từ đang gõ bị đổi"
        /// Lệnh sửa / mở lại từ dựa trên vị trí cũ hoặc chữ không còn ở đó.
        case stalePosition = "sửa theo vị trí cũ"
        /// Lúc chốt, từ thành thứ không phải chữ đang hiện, phím thô, hay kéo dài teencode.
        case commitText = "chốt ra chữ lạ"
        /// Sửa ngược đổi một từ thành thứ không phải dạng còn lại của chính nó.
        case retroText = "sửa ngược ra chữ lạ"
        /// Quyết Anh/Việt cho từ đang gõ theo từ trước vị trí cũ của con trỏ.
        case staleContext = "ngữ cảnh của vị trí cũ"
        /// commitText và commitBoundary (hai đường của các host) ra hai kết quả.
        case commitPaths = "commitText khác commitBoundary"
    }

    public struct Violation: Sendable {
        public let rule: Rule
        public let detail: String
        public let before: String   // màn hình, con trỏ là "|"
        public let after: String
    }

    /// Từ đã chốt: phím thô, chữ soạn, chữ để lại trên màn hình.
    struct Committed { let raw: String, composed: String, shown: String }

    private struct Undo { let previous: [Character], current: [Character], restore: Bool }
    /// Đếm phím thừa sau ranh giới (#227) — bản rút gọn của ReopenAfterJunk.
    private enum Stray { case idle, boundary, typing(keys: Int), deleting, ready }

    public private(set) var engine: TelexEngine
    public private(set) var text: [Character] = []
    public private(set) var caret = 0
    public private(set) var vietnamese = true
    public private(set) var violation: Violation?
    /// LỖI đã biết (PersonTypingTests): từ đầu tiên gõ sau khi con trỏ nhảy vẫn được quyết Anh/Việt
    /// theo từ đứng trước vị trí CŨ. Ghi lại riêng để các quy tắc khác vẫn được kiểm tới hết câu.
    public private(set) var staleContext: Violation?
    /// Số lần engine quên những gì đứng trước con trỏ (con trỏ nhảy, ⌫ vào chữ đã chốt, hoàn tác).
    private(set) var forgets = 0
    /// Lần quên gần nhất có xoá cả ngữ cảnh Anh/Việt không (⌫, hoàn tác: có; con trỏ nhảy: không).
    private(set) var forgotContext = false
    /// Số lần từng tính năng viết lại / mở lại chữ đã chốt (để biết bài test có chạm tới nó).
    public private(set) var restores = 0, retros = 0, undos = 0, reopens = 0, reEdits = 0

    /// Bản đối chứng cho PersonCheck: ⌫ trả engine về ĐÚNG trạng thái trước đó — mở lại từ thì như ngay
    /// trước lúc chốt, xoá hết từ đang gõ thì như trước phím đầu. Chỉ cụm từ trước là vẫn quên như
    /// `reopenLastCommit`. Khác bản thật ⇒ engine đánh rơi trạng thái khi ⌫.
    var idealBackspace = false
    private var beforeWord: TelexEngine?
    private var lastCommit: (engine: TelexEngine, beforeWord: TelexEngine?)?

    private let cfg: SimConfig
    private let category: String
    private var wordStart = 0       // đầu từ đang gõ (khi engine không rỗng)
    private var floor = 0           // chữ trước đây có từ trước lần con trỏ nhảy / đổi chế độ gần nhất
    private var undo: Undo?
    /// Chữ trước con trỏ lúc rời đi; nil = đã chốt ít nhất một từ từ lần nhảy đó.
    private var leftFrom: [Character]?
    private var stray = Stray.idle
    private(set) var committed: [Committed] = []

    public init(_ cfg: SimConfig, category: String = "") {
        self.cfg = cfg
        self.category = category
        engine = cfg.engine(category: category)
    }

    public var string: String { String(text) }
    public var stringWithCaret: String { String(text[..<caret]) + "|" + String(text[caret...]) }
    /// Đang có từ dở trong engine.
    public var composing: Bool { !engine.isEmpty }

    // MARK: Một thao tác

    public mutating func apply(_ event: TypingEvent) {
        guard violation == nil else { return }
        let before = text, caretBefore = caret
        editFloor = caret
        switch event {
        case let .key(c):
            if !vietnamese { insert(c) }
            else if isWordKey(c) { letter(c) }
            else { boundary(c) }
        case .backspace: vietnamese ? backspace() : deleteNative()
        case .enter: enter()
        case let .left(n): navigate(to: max(0, caret - n))
        case let .right(n): navigate(to: min(text.count, caret + n))
        case let .click(n):
            if vietnamese { engine.reset() }
            jump(to: max(0, text.count - n))
        case .toggle:
            if vietnamese { commit(nil, lineEnd: true); engine.forgetLastCommit() } else { engine.reset(); engine.resetContext() }
            vietnamese.toggle()
            jump(to: caret)
        }
        // Đối chiếu độc lập với mọi đường ở trên: trước `editFloor` và sau con trỏ, văn bản y nguyên.
        // (Mũi tên / chuột đổi con trỏ sau khi chốt từ ⇒ phần đuôi tính theo con trỏ CŨ.)
        let tail = before.count - caretBefore
        if violation == nil, !(text.count >= tail && text[(text.count - tail)...] == before[caretBefore...]
                               && text.count >= editFloor && text[..<editFloor] == before[..<editFloor]) {
            fail(.outsideChanged, "vùng được phép: từ ký tự \(editFloor) tới con trỏ")
        }
        let shownBefore = { String(before[..<caretBefore]) + "|" + String(before[caretBefore...]) }
        if let v = violation {
            violation = Violation(rule: v.rule, detail: v.detail, before: shownBefore(), after: stringWithCaret)
        }
        if let v = staleContext, v.before.isEmpty {
            staleContext = Violation(rule: v.rule, detail: v.detail, before: shownBefore(), after: stringWithCaret)
        }
    }

    public mutating func apply(_ events: [TypingEvent]) { for e in events { apply(e) } }

    /// Đầu vùng mà thao tác đang chạy được phép đổi — mỗi đường sửa tự khai, `apply` kiểm lại.
    private var editFloor = 0

    private mutating func fail(_ rule: Rule, _ detail: String) {
        if violation == nil { violation = Violation(rule: rule, detail: detail, before: "", after: "") }
    }

    private func isWordKey(_ c: Character) -> Bool {
        guard c.isASCII else { return false }
        return c.isLetter || (cfg.vniMode && c.isNumber)
    }

    // MARK: Sửa văn bản

    private mutating func insert(_ c: Character) { text.insert(c, at: caret); caret += 1 }

    private mutating func deleteNative() {
        guard caret > 0 else { return }
        caret -= 1
        text.remove(at: caret)
        editFloor = min(editFloor, caret)
        floor = min(floor, caret)
    }

    private mutating func replace(_ n: Int, _ s: [Character]) {
        text.replaceSubrange((caret - n)..<caret, with: s)
        caret += s.count - n
    }

    private func endsWith(_ s: [Character], at end: Int) -> Bool {
        end >= s.count && text[(end - s.count)..<end].elementsEqual(s)
    }

    /// Lệnh của engine cho từ đang gõ.
    private mutating func applyEngine(_ a: TelexAction, typed: Character?) {
        editFloor = min(editFloor, wordStart)
        switch a {
        case .none: break
        case .passthrough:
            if let typed { insert(typed) } else { deleteNative() }
        case let .replace(bs, s):
            guard bs <= caret - wordStart else {
                return fail(.overDelete, "engine xoá \(bs) ký tự, từ đang gõ có \(caret - wordStart)")
            }
            replace(bs, Array(s))
        }
        if !engine.isOverflowed, !text[wordStart..<caret].elementsEqual(engine.composed) {
            fail(.screenMismatch, "engine giữ \"\(engine.composed)\", màn hình \"\(String(text[wordStart..<caret]))\"")
        }
    }

    // MARK: Chữ

    private mutating func letter(_ c: Character) {
        undo = nil
        let was = stray
        stray = .idle
        let starting = engine.isEmpty
        if starting {
            beforeWord = idealBackspace ? engine : nil
            wordStart = caret
            reEdit(c)
        }
        let reEdited = starting && !engine.isEmpty
        applyEngine(engine.feed(c), typed: c)
        switch was {
        case .boundary where starting && !reEdited: stray = .typing(keys: 1)
        case let .typing(n) where !starting && n < 8: stray = .typing(keys: n + 1)
        default: break
        }
    }

    /// "Sửa dấu từ đã gõ": phím chỉ-thêm-dấu (hoặc a/e/o khi vừa ra vẫn là chữ Việt) ngay sau một từ.
    private mutating func reEdit(_ c: Character) {
        let k = Character(c.lowercased())
        let tone = cfg.vniMode ? c.isNumber : "sfrxjzw".contains(k)
        let vowel = !cfg.vniMode && "aeo".contains(k) && !engine.canReopenLastCommit
        guard tone || vowel else { return }
        var start = caret
        while start > 0, text[start - 1].isLetter { start -= 1 }
        guard start < caret, caret - start <= 12 else { return }
        let word = String(text[start..<caret])
        if vowel {
            var seeded = engine
            guard seeded.seed(word) else { return }
            var trial = seeded
            _ = trial.feed(c)
            let out = trial.composed
            guard out.count == word.count, out != word,
                  SyllableValidator.isValidPrefix(out.lowercased(), teencode: engine.teencode) else { return }
            engine = seeded
        } else {
            guard engine.seed(word) else { return }
        }
        wordStart = start
        floor = min(floor, start)       // người gõ vừa chọn sửa từ này
        reEdits += 1
    }

    // MARK: ⌫

    private mutating func backspace() {
        let was = stray, lastEdit = undo
        stray = .idle
        undo = nil
        if !engine.isEmpty {
            applyEngine(engine.backspace(), typed: nil)
            if engine.isEmpty, let saved = beforeWord { engine = saved }
            switch was {
            case .typing, .deleting: stray = engine.isEmpty ? .ready : .deleting
            default: break
            }
            return
        }
        if let u = lastEdit {
            guard endsWith(u.current, at: caret) else {
                return fail(.stalePosition, "hoàn tác \"\(String(u.current))\" không còn trước con trỏ")
            }
            editFloor = min(editFloor, caret - u.current.count)
            replace(u.current.count, u.previous)
            forgets += 1
            forgotContext = true
            if u.restore { engine.restoreUndoApplied() } else { engine.reset() }
            undos += 1
            return
        }
        var word: String?
        if engine.canReopenLastCommit {
            word = engine.reopenLastCommit()
        } else if case .ready = was, engine.canReopenParkedCommit {
            word = engine.reopenParkedCommit()
        }
        guard let word else { engine.resetContext(); forgets += 1; forgotContext = true; deleteNative(); return }
        // Engine nói "từ này nằm ngay trước ký tự ranh giới sắp bị xoá".
        let w = Array(word)
        guard caret > 0, endsWith(w, at: caret - 1), caret - 1 - w.count >= floor else {
            return fail(.stalePosition, "⌫ mở lại \"\(word)\" không nằm trước con trỏ")
        }
        deleteNative()
        wordStart = caret - w.count
        if let saved = lastCommit {
            engine = saved.engine
            engine.forgetLastCommit()
            beforeWord = saved.beforeWord
            beforeWord?.forgetLastCommit()
            // forgetLastCommit quên luôn ký tự dính liền trước từ ("my_", "100").
            if wordStart > 0, "_0123456789".contains(text[wordStart - 1]) {
                beforeWord?.noteBoundaryCharacter(text[wordStart - 1])
            }
        }
        reopens += 1
    }

    // MARK: Ranh giới

    /// Chốt từ đang gõ (nil = Enter / mũi tên / đổi chế độ) và áp sửa ngược.
    private mutating func commit(_ ch: Character?, lineEnd: Bool = false) {
        undo = nil
        stray = .idle
        guard !engine.isEmpty else { engine.reset(); return }
        let restoreAllowed = cfg.autoRestore && !(ch.map { "[]{}()".contains($0) } ?? false)
        let overflowed = engine.isOverflowed
        let composed = engine.composed, raw = engine.rawKeystrokes
        lastCommit = idealBackspace ? (engine, beforeWord) : nil
        var other = engine
        let otherText = other.commitText(autoRestore: restoreAllowed, boundary: ch)
        let action = engine.commitBoundary(autoRestore: restoreAllowed, boundary: ch)
        editFloor = min(editFloor, wordStart)
        if case let .replace(bs, s) = action {
            guard bs <= caret - wordStart else {
                return fail(.overDelete, "chốt từ xoá \(bs) ký tự, từ có \(caret - wordStart)")
            }
            replace(bs, Array(s))
        }
        if !overflowed {
            let shown = String(text[wordStart..<caret])
            if shown != otherText { fail(.commitPaths, "commitText \"\(otherText)\", màn hình \"\(shown)\"") }
            if shown != composed, shown != raw, !isElongation(shown, of: composed) {
                fail(.commitText, "\"\(composed)\" (phím \"\(raw)\") thành \"\(shown)\"")
            }
            if shown != composed { restores += 1 }
            if leftFrom != nil { checkFreshContext(raw: raw, shown: shown, restoreAllowed, ch) }
            committed.append(Committed(raw: raw, composed: composed, shown: shown))
        }
        guard let c = engine.pendingRetroCorrection else { return }
        // Kiểm cả khi chỉ đề xuất: host hiện gợi ý theo đúng `expected` này.
        let old = Array(c.expected), new = Array(c.insert)
        guard endsWith(old, at: caret), caret - old.count >= floor, c.backspaces == old.count else {
            return fail(.stalePosition, "sửa ngược \"\(c.expected)\" không còn trước con trỏ")
        }
        checkRetroWords(old, new, flipBack: c.flipBack)
        guard c.flipBack || (cfg.retroApply && !lineEnd) else { return }
        _ = engine.takeRetroCorrection()
        editFloor = min(editFloor, caret - old.count)
        replace(old.count, new)
        retros += 1
        if let ch { undo = Undo(previous: old + [ch], current: new + [ch], restore: false) }
    }

    /// Con trỏ vừa nhảy tới chỗ khác: engine không biết từ đứng trước là gì, nên từ đầu tiên phải chốt
    /// như ở ô mới, hoặc như sau một từ Việt (mặc định khi không biết). Về lại đúng chỗ cũ thì ngữ
    /// cảnh cũ vẫn đúng.
    private mutating func checkFreshContext(raw: String, shown: String, _ autoRestore: Bool, _ ch: Character?) {
        defer { leftFrom = nil }
        guard staleContext == nil, let left = leftFrom, !text[..<wordStart].elementsEqual(left) else { return }
        var afterVietnamese = cfg
        afterVietnamese.englishByFrequency = false
        let allowed = [cfg, afterVietnamese].map { c in
            var fresh = c.engine(category: category)
            for c in raw { _ = fresh.feed(c) }
            return fresh.commitText(autoRestore: autoRestore, boundary: ch)
        }
        if !allowed.contains(shown) {
            staleContext = Violation(rule: .staleContext,
                                     detail: "\"\(raw)\" chốt thành \"\(shown)\", không có từ trước thì là \"\(allowed[0])\"",
                                     before: "", after: stringWithCaret)
        }
    }

    /// Kéo dài teencode ở ranh giới: "dậ" → "dạa" (chỉ chữ cuối).
    private func isElongation(_ shown: String, of composed: String) -> Bool {
        engine.teencode && shown.count == composed.count + 1 && "aA".contains(shown.last!)
            && shown.dropLast(2) == composed.dropLast()
    }

    /// Mỗi từ bị sửa ngược phải là một từ đã chốt đổi sang dạng CÒN LẠI của chính nó.
    private mutating func checkRetroWords(_ old: [Character], _ new: [Character], flipBack: Bool) {
        // Nới về đầu từ: `expected` đã bỏ phần đầu chung ("H" của "Hí" → "His").
        var from = caret - old.count
        while from > 0, text[from - 1].isLetter { from -= 1 }
        let head = Array(text[from..<(caret - old.count)])
        let a = MixedCorpus.tokenize(String(head + old)), b = MixedCorpus.tokenize(String(head + new))
        guard a.words.count == b.words.count, a.gaps == b.gaps else {
            return fail(.retroText, "\"\(String(head + old))\" → \"\(String(head + new))\" đổi số từ hoặc dấu cách")
        }
        for (i, (x, y)) in zip(a.words, b.words).enumerated() where x != y {
            let ok = committed.contains { w in
                let (from, to) = flipBack ? (w.raw, w.composed) : (w.shown, w.raw)
                // Từ đầu có thể gõ dính sau chữ có sẵn (bấm chuột vào cuối một từ rồi gõ tiếp).
                return x == from && y == to
                    || i == 0 && x.hasSuffix(from) && y.hasSuffix(to) && x.dropLast(from.count) == y.dropLast(to.count)
            }
            if !ok { fail(.retroText, "\"\(x)\" → \"\(y)\" không phải hai dạng của một từ đã gõ") }
        }
    }

    private mutating func boundary(_ c: Character) {
        commit(c)
        guard violation == nil else { return }
        engine.noteBoundaryCharacter(c)
        if let u = engine.takeRestoreUndo(), undo == nil {
            undo = Undo(previous: Array(u.vietnamese) + [c], current: Array(u.restored) + [c], restore: true)
        }
        insert(c)
        if undo == nil, engine.canReopenLastCommit { stray = .boundary }
    }

    private mutating func enter() {
        if vietnamese {
            commit(nil, lineEnd: true)
            engine.forgetLastCommit()
            engine.resetContext()
        }
        insert("\n")
        floor = caret
        leftFrom = nil      // resetContext: đã là ô mới
    }

    // MARK: Con trỏ

    private mutating func navigate(to target: Int) {
        let from = caret
        if vietnamese { commit(nil); engine.forgetLastCommit() }
        // Chốt có thể đổi độ dài từ: đi đúng số bước từ con trỏ mới.
        jump(to: min(text.count, max(0, caret + target - from)))
    }

    /// Đi một đường vòng; nếu ở ô này nó không trở lại màn hình cũ (⌫ gặp phép hoàn tác mà ô kia không
    /// có) thì người gõ đã không gõ như vậy ⇒ bỏ qua.
    @discardableResult
    mutating func detour(_ events: [TypingEvent], ideal: Bool) -> Bool {
        var f = self
        f.idealBackspace = ideal
        f.apply(events)
        guard f.text == text, f.caret == caret, f.violation == nil else { return false }
        f.idealBackspace = idealBackspace
        self = f
        return true
    }

    /// Quên các từ trước cho "Tự sửa từ phía trước", giữ nguyên từ đang gõ và ngữ cảnh.
    mutating func forgetPhrase() { engine.forgetLastCommit() }

    /// Ô này sau khi quên MỌI thứ đứng trước con trỏ, chỉ còn từ đang gõ dở (nếu có).
    func forgetting(context: Bool) -> TypingField {
        var f = self
        f.engine.reset()
        if context { f.engine.resetContext() }
        f.jump(to: caret)
        for c in engine.rawKeystrokes { _ = f.engine.feed(c) }
        f.wordStart = caret - f.engine.composed.count
        return f
    }

    private mutating func jump(to position: Int) {
        forgets += 1
        forgotContext = false
        if leftFrom == nil { leftFrom = Array(text[..<caret]) }
        caret = position
        floor = position
        undo = nil
        stray = .idle
    }
}
