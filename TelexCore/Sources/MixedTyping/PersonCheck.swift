// PersonCheck.swift — phát lại kịch bản "gõ như người thật", kết luận, rút gọn phím gây lỗi.

import TelexCore

public struct TypingFailure: Sendable {
    public let what: String             // quy tắc bị vi phạm + chi tiết
    public let config: String
    public let category: String
    public let seed: UInt64
    public let sentence: String
    public let events: [TypingEvent]    // đã rút gọn
    public let before: String, after: String

    public var report: String {
        """
        \(what)
          cấu hình \(config), nhóm \(category), seed \(seed), câu «\(sentence)»
          phím:  \(TypingEvent.text(events))
          trước: \(before)
          sau:   \(after)
        """
    }
}

/// Vì sao văn bản cuối khác bản gõ sạch dù mọi lỗi đã sửa. Mỗi lý do được CHỨNG MINH bằng cách phát
/// lại với đúng điều đó thay đổi (PersonCheck.compare), không suy từ hình dạng chữ.
public enum CleanDifference: String, CaseIterable, Sendable {
    /// Đúng thiết kế: ⌫ vào chữ đã chốt, mũi tên, chuột, hoàn tác ⇒ engine quên câu trước con trỏ;
    /// từ phía sau quyết Anh/Việt như ở đầu câu (`resetContext`).
    case contextForgotten
    /// Đúng thiết kế: ⌫ mở lại một từ thì "Tự sửa từ phía trước" / phép lật lại bắt đầu cụm mới từ
    /// đó, không với tới các từ trước nữa (`reset` xoá lịch sử sửa ngược).
    case phraseForgotten
    /// Đúng thiết kế: ⌫ xoá theo KÝ TỰ trên màn hình nên phím thô được viết lại ("did" → "đi", ⌫ rồi
    /// `i` ⇒ phím "ddi"); màn hình như cũ nhưng không còn đọc ra từ tiếng Anh để khôi phục.
    case keysRewritten
    /// LỖI đã biết: ⌫ làm engine đánh rơi trạng thái của từ (PersonTypingTests.testKnownBug…).
    case backspaceLosesState
}

public enum PersonCheck {
    public struct Outcome {
        public var failure: TypingFailure?
        public var difference: CleanDifference?
        /// Từ đầu sau khi con trỏ nhảy chốt theo ngữ cảnh cũ (lỗi đã biết, không dừng kịch bản).
        public var staleContext: TypingFailure?
        public var field: TypingField
    }

    public static func run(_ s: TypingScript, _ cfg: SimConfig) -> Outcome {
        var o = check(s, cfg)
        if o.field.staleContext != nil {
            let events = shrink(s.events) { replay($0, s, cfg).staleContext != nil }
            if let v = replay(events, s, cfg).staleContext {
                o.staleContext = failure("\(v.rule.rawValue): \(v.detail)", s, cfg, events, v.before, v.after)
            }
        }
        return o
    }

    private static func check(_ s: TypingScript, _ cfg: SimConfig) -> Outcome {
        let dirty = replay(s.events, s, cfg)
        if let v = dirty.violation {
            let events = shrink(s.events) { replay($0, s, cfg).violation?.rule == v.rule }
            let w = replay(events, s, cfg).violation ?? v
            return Outcome(failure: failure("\(w.rule.rawValue): \(w.detail)", s, cfg, events, w.before, w.after),
                           difference: nil, field: dirty)
        }
        guard !s.isWild else { return Outcome(failure: nil, difference: nil, field: dirty) }
        switch compare(s.steps, s, cfg) {
        case .same, .notADetour: return Outcome(failure: nil, difference: nil, field: dirty)
        case let .explained(d) where d != .backspaceLosesState:
            return Outcome(failure: nil, difference: d, field: dirty)
        case let verdict:
            // Bỏ bước nào thì bỏ ở cả hai bản: bản sạch vẫn là cùng câu, không đi vòng.
            let atoms = s.steps.flatMap { step in
                step.kind == .common ? step.events.map { TypingStep(.common, step.what, [$0]) } : [step]
            }
            var steps = shrink(atoms) { compare($0, s, cfg) == verdict }
            for i in steps.indices where steps[i].kind == .detour {
                steps[i].events = shrink(steps[i].events) { e in
                    var t = steps
                    t[i].events = e
                    return compare(t, s, cfg) == verdict
                }
            }
            let clean = replay(steps.filter { $0.kind == .common }.flatMap(\.events), s, cfg)
            let after = replay(steps.flatMap(\.events), s, cfg)
            var why: CleanDifference?
            if case let .explained(d) = verdict { why = d }
            return Outcome(failure: failure("sửa sạch rồi mà văn bản cuối khác bản gõ sạch", s, cfg,
                                            steps.flatMap(\.events), "(gõ sạch) " + clean.string, after.string),
                           difference: why, field: dirty)
        }
    }

    private static func replay(_ e: [TypingEvent], _ s: TypingScript, _ cfg: SimConfig) -> TypingField {
        var f = TypingField(cfg, category: s.sentence.category)
        f.apply(e)
        return f
    }

    private static func failure(_ what: String, _ s: TypingScript, _ cfg: SimConfig, _ e: [TypingEvent],
                                _ before: String, _ after: String) -> TypingFailure {
        TypingFailure(what: what, config: cfg.name, category: s.sentence.category, seed: s.seed,
                      sentence: s.sentence.text, events: e, before: before, after: after)
    }

    // MARK: So với bản gõ sạch

    private enum Comparison: Equatable { case same, explained(CleanDifference), unexplained, notADetour }

    private static func compare(_ steps: [TypingStep], _ s: TypingScript, _ cfg: SimConfig) -> Comparison {
        let clean = replay(steps.filter { $0.kind == .common }.flatMap(\.events), s, cfg)
        // `forgetful`: gõ sạch, nhưng ở mỗi đường vòng làm engine quên thì quên thật sạch ngay chỗ đó
        // (rồi gõ nốt phần còn lại của đường vòng). `phraseless`: thêm quên cụm từ ở mỗi lần mở lại từ.
        // `ideal`: gõ y hệt, nhưng ⌫ không đánh rơi gì (TypingField.idealBackspace).
        var typed = TypingField(cfg, category: s.sentence.category), forgetful = typed, phraseless = typed, ideal = typed
        ideal.idealBackspace = true
        for step in steps {
            guard step.kind == .detour else {
                typed.apply(step.events); forgetful.apply(step.events); phraseless.apply(step.events); ideal.apply(step.events)
                continue
            }
            if typed.composing, step.what == "xem từ trước" { return .notADetour }
            let start = typed
            var fresh: TypingField?
            for e in step.events {
                let forgets = typed.forgets
                typed.apply(e)
                if typed.forgets != forgets { fresh = typed.forgetting(context: typed.forgotContext) }
                else { fresh?.apply(e) }
            }
            if typed.text != start.text || typed.caret != start.caret { return .notADetour }
            if let fresh { forgetful = fresh; phraseless = fresh }
            if typed.reopens != start.reopens {
                // Từ mở lại đã chốt lại ngay trong đường vòng ⇒ nó mở đầu cụm mới: gõ lại đúng đoạn đó.
                if typed.composing || !phraseless.detour(step.events, ideal: true) { phraseless.forgetPhrase() }
            }
            ideal.detour(step.events, ideal: true)
        }
        func explain(_ f: TypingField) -> CleanDifference? {
            if f.text == forgetful.text { return .contextForgotten }
            if f.text == phraseless.text { return .phraseForgotten }
            if [clean, forgetful, phraseless].contains(where: { onlyRewrittenKeysDiffer(f, $0) }) { return .keysRewritten }
            return nil
        }
        if typed.text == clean.text { return .same }
        if let why = explain(typed) { return .explained(why) }
        let fixed = ideal.text == clean.text || explain(ideal) != nil
        return fixed && isKnownLoss(typed, ideal, cfg) ? .explained(.backspaceLosesState) : .unexplained
    }

    /// Chỉ hai trạng thái ĐÃ BIẾT là bị rơi khi ⌫: từ đang dính sau "_" / số / "." / "/", và từ mở đầu
    /// cụm (chỉ luật tần suất đọc). Rơi thứ khác là lỗi mới.
    private static func isKnownLoss(_ a: TypingField, _ b: TypingField, _ cfg: SimConfig) -> Bool {
        if cfg.englishByFrequency { return true }
        let x = MixedCorpus.tokenize(a.string), y = MixedCorpus.tokenize(b.string)
        guard x.words.count == y.words.count, x.gaps == y.gaps else { return false }
        return x.words.indices.allSatisfy { i in
            x.words[i] == y.words[i] || x.gaps[i].last.map { "_./0123456789".contains($0) } == true
        }
    }

    /// Mỗi chỗ khác nhau là một từ gõ ra CÙNG chữ soạn nhưng bằng phím thô khác, và chỉ khác ở chỗ
    /// khôi phục phím thô hay không.
    private static func onlyRewrittenKeysDiffer(_ a: TypingField, _ b: TypingField) -> Bool {
        let x = MixedCorpus.tokenize(a.string), y = MixedCorpus.tokenize(b.string)
        guard x.words.count == y.words.count, x.gaps == y.gaps else { return false }
        return zip(x.words, y.words).allSatisfy { v, w in
            v == w || a.committed.contains { m in
                (m.shown == v || m.raw == v) && b.committed.contains { n in
                    (n.shown == w || n.raw == w) && m.composed == n.composed && m.raw != n.raw
                }
            }
        }
    }

    // MARK: Rút gọn

    /// Bỏ dần từng khúc (nửa, phần tư… một phần tử) chừng nào lỗi còn tái hiện.
    static func shrink<T>(_ items: [T], _ fails: ([T]) -> Bool) -> [T] {
        var cur = items
        var size = max(1, cur.count / 2)
        while true {
            var i = 0, removed = false
            while i < cur.count {
                var t = cur
                t.removeSubrange(i..<min(cur.count, i + size))
                if fails(t) { cur = t; removed = true } else { i += size }
            }
            if size > 1 { size /= 2 } else if !removed { return cur }
        }
    }
}
