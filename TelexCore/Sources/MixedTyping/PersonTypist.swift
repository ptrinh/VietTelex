// PersonTypist.swift — người gõ thật: gõ câu của corpus, gõ nhầm rồi sửa, đi lại trong văn bản.
//
// Từ một câu + seed sinh ra một KỊCH BẢN phím cố định. Người gõ nhìn màn hình (chạy TypingField
// song song) để biết cần ⌫ mấy lần, nhưng kịch bản ghi ra là phím cụ thể nên phát lại, rút gọn và
// chạy ở nơi khác (C++) được mà không cần người gõ.
//
// Kịch bản gồm hai loại bước:
//   • `.common` — phím của câu. Chỉ gõ các bước này = gõ câu không lỗi;
//   • `.detour` — đi vòng rồi trở lại ĐÚNG màn hình trước đó (gõ nhầm + sửa, phím thừa + xoá, ⌫ qua
//     dấu cách rồi gõ lại, đi xem từ trước rồi về). Bỏ hết đi thì văn bản cuối phải y như cũ.
//   • `.wild` — việc làm đổi văn bản thật (sửa giữa từ khác, bỏ dở từ). Có bước này thì không so
//     với bản gõ sạch, chỉ còn kiểm từng phím.

import TelexCore

public struct TypingStep: Equatable, Sendable {
    public enum Kind: String, Sendable { case common, detour, wild }
    public let kind: Kind
    /// Tên việc (cho thống kê và báo lỗi).
    public let what: String
    public var events: [TypingEvent]

    public init(_ kind: Kind, _ what: String, _ events: [TypingEvent]) {
        self.kind = kind; self.what = what; self.events = events
    }
}

public struct TypingScript: Sendable {
    public let sentence: MixedSentence
    public let seed: UInt64
    public var steps: [TypingStep]

    public var events: [TypingEvent] { steps.flatMap(\.events) }
    public var cleanEvents: [TypingEvent] { steps.filter { $0.kind == .common }.flatMap(\.events) }
    public var isWild: Bool { steps.contains { $0.kind == .wild } }
}

public enum PersonTypist {
    /// Tỉ lệ mỗi TỪ (cao hơn đời thật vài lần: mỗi câu đều nên có chuyện xảy ra).
    struct Rates {
        var typo = 0.10, stray = 0.05, backOverSpace = 0.05, lateTone = 0.06, look = 0.05
        var toggle = 0.02, enter = 0.02
        var wildEdit = 0.05, leaveMidWord = 0.04
    }

    public static func script(_ s: MixedSentence, _ cfg: SimConfig, seed: UInt64) -> TypingScript {
        var p = Person(s, cfg, seed)
        p.typeSentence()
        return TypingScript(sentence: s, seed: seed, steps: p.steps)
    }

    /// Phím VNI của một từ Việt: chữ trần, số mang dấu ngay sau chữ, số thanh cuối từ (75%) hoặc
    /// ngay sau nguyên âm. nil = có ký tự không gõ được.
    static func vniKeys(_ word: String, _ rng: inout SplitMix64) -> [Character]? {
        let toneKey: [UInt32: Character] = [0x301: "1", 0x300: "2", 0x309: "3", 0x303: "4", 0x323: "5"]
        var keys: [Character] = [], tone: Character?, toneAt = 0
        for ch in word {
            if ch == "đ" || ch == "Đ" { keys += [ch == "đ" ? "d" : "D", "9"]; continue }
            let sc = Array(String(ch).decomposedStringWithCanonicalMapping.unicodeScalars)
            guard let b = sc.first, b.isASCII, Character(b).isLetter else { return nil }
            keys.append(Character(b))
            var toned = false
            for m in sc.dropFirst() {
                if let t = toneKey[m.value] { tone = t; toned = true; continue }
                switch m.value {
                case 0x302: keys.append("6")
                case 0x31B: keys.append("7")
                case 0x306: keys.append("8")
                default: return nil
                }
            }
            if toned { toneAt = keys.count }
        }
        if let tone { keys.insert(tone, at: rng.unit() < 0.75 ? keys.count : toneAt) }
        return keys
    }

    static func neighbor(of c: Character, _ rng: inout SplitMix64) -> Character {
        guard let d = c.wholeNumberValue, c.isASCII else { return Typist.neighbor(of: c, &rng) }
        return Character(String(min(9, max(1, d + (rng.below(2) == 0 ? -1 : 1)))))
    }
}

private struct Person {
    let sentence: MixedSentence
    let cfg: SimConfig
    let wild: Bool
    var rates = PersonTypist.Rates()
    var rng: SplitMix64
    var field: TypingField
    var steps: [TypingStep] = []

    init(_ s: MixedSentence, _ cfg: SimConfig, _ seed: UInt64) {
        sentence = s
        self.cfg = cfg
        rng = SplitMix64(seed: fnv1a(s.text) ^ (seed &* 0x9E37_79B9_7F4A_7C15))
        field = TypingField(cfg, category: s.category)
        wild = rng.unit() < 0.4       // còn lại: mọi chuyện đều sửa sạch ⇒ so được với bản gõ sạch
    }

    mutating func common(_ e: TypingEvent) {
        field.apply(e)
        if steps.last?.kind == .common { steps[steps.count - 1].events.append(e) }
        else { steps.append(TypingStep(.common, "gõ", [e])) }
    }

    /// Ghi một đoạn đi vòng — chỉ khi nó thật sự trở lại màn hình cũ (ô đã chạy sẵn đoạn đó).
    mutating func add(_ kind: TypingStep.Kind, _ what: String, _ events: [TypingEvent], _ after: TypingField) {
        field = after
        steps.append(TypingStep(kind, what, events))
    }

    func same(_ a: TypingField, _ b: TypingField) -> Bool { a.caret == b.caret && a.text == b.text }

    mutating func chance(_ p: Double) -> Bool { rng.unit() < p }

    // MARK: Cả câu

    mutating func typeSentence() {
        let s = sentence
        for c in s.gaps[0] { common(.key(c)) }
        for i in s.words.indices {
            var english = false
            if chance(rates.toggle) { common(.toggle); english = true }
            typeWord(s.words[i], english: s.english[i] || !field.vietnamese)
            if english { common(.key(" ")); common(.toggle) }
            let gap = s.gaps[i + 1]
            if gap == " ", chance(rates.enter) { common(.enter); continue }
            if english, gap.hasPrefix(" ") { for c in gap.dropFirst() { common(.key(c)) } }
            else { for c in gap { common(.key(c)) } }
            if gap.last == " " { betweenWords() }
        }
        common(.enter)
    }

    mutating func keys(_ w: String, english: Bool) -> [Character] {
        if english || w.allSatisfy(\.isASCII) { return Array(w) }
        if cfg.vniMode { return PersonTypist.vniKeys(w, &rng) ?? Array(w) }
        return Typist.telexKeys(w, &rng, TypistOptions()) ?? Array(w)
    }

    // MARK: Trong một từ

    mutating func typeWord(_ w: String, english: Bool) {
        let k = keys(w, english: english)
        // Màn hình sau j phím đúng: người gõ ⌫ tới khi thấy lại một trong các bản này.
        var seen = [field]
        let typoAt = field.vietnamese && k.count >= 2 && chance(rates.typo) ? rng.below(k.count) : -1
        let lateAt = field.vietnamese && k.count >= 3 && !(k.last!.isLetter && !"sfrxj".contains(k.last!.lowercased()))
            && chance(rates.lateTone) ? k.count - 1 : -1
        let leaveAt = wild && field.vietnamese && k.count >= 3 && chance(rates.leaveMidWord) ? 1 + rng.below(k.count - 1) : -1
        for (j, c) in k.enumerated() {
            if j == typoAt { typo(k, j, seen) }
            if j == lateAt { spaceTooEarly() }
            if j == leaveAt { leaveAndComeBack() }
            common(.key(c))
            seen.append(field)
        }
    }

    /// Phím kề thay cho phím đúng, thấy ra sau 0–3 phím nữa (có thể đã qua dấu cách).
    mutating func typo(_ k: [Character], _ j: Int, _ seen: [TypingField]) {
        var events: [TypingEvent] = [.key(PersonTypist.neighbor(of: k[j], &rng))]
        if rng.unit() < 0.25 { events.append(.key(k[j])) }         // chèn thừa thay vì thay phím
        events += (k[(j + 1)...] + [" "]).prefix(rng.below(4)).map(TypingEvent.key)
        backAndRetype(k, j, seen, events, "gõ nhầm")
    }

    /// ⌫ tới khi màn hình là một tiền tố đúng, gõ lại tới đúng chỗ đang đứng.
    mutating func backAndRetype(_ k: [Character], _ j: Int, _ seen: [TypingField],
                                _ wrong: [TypingEvent], _ what: String) {
        var f = field, events = wrong
        f.apply(wrong)
        for _ in 0..<40 {
            f.apply(.backspace)
            events.append(.backspace)
            if let back = (0...j).reversed().first(where: { same(seen[$0], f) }) {
                for c in k[back..<j] { f.apply(.key(c)); events.append(.key(c)) }
                if same(f, field) || f.violation != nil { add(.detour, what, events, f) }
                return
            }
            if f.violation != nil { return add(.detour, what, events, f) }
        }
    }

    /// Bấm cách trước khi gõ phím cuối (dấu thanh), có khi thêm phím thừa, ⌫ hết rồi gõ tiếp (#40, #227).
    mutating func spaceTooEarly() {
        var f = field, events: [TypingEvent] = [.key(" ")]
        for _ in 0..<rng.below(4) { events.append(.key(strayKey())) }
        f.apply(events)
        while f.text.count > field.text.count, events.count < 40, f.violation == nil {
            f.apply(.backspace); events.append(.backspace)
        }
        if same(f, field) || f.violation != nil { add(.detour, "cách quá sớm", events, f) }
    }

    mutating func strayKey() -> Character {
        let pool = Array(cfg.vniMode ? "asdfjklenhoi12345" : "asdfjklenhoiwrx")
        return pool[rng.below(pool.count)]
    }

    /// Bỏ dở từ, bấm / đi mũi tên tới chỗ khác — có khi gõ hoặc xoá ngay ở đó — rồi quay lại gõ tiếp.
    mutating func leaveAndComeBack() {
        let there = 1 + rng.below(field.text.count + 1)
        var events: [TypingEvent] = [rng.below(2) == 0 ? .left(there) : .click(fromEnd: there)]
        for _ in 0..<rng.below(3) { events.append(rng.below(2) == 0 ? .backspace : .key(strayKey())) }
        events.append(.click(fromEnd: 0))
        var f = field
        f.apply(events)
        add(.wild, "bỏ dở từ", events, f)
    }

    // MARK: Giữa hai từ (con trỏ ngay sau dấu cách)

    mutating func betweenWords() {
        guard field.vietnamese else { return }
        if chance(rates.stray) { strayAndDelete() }
        if chance(rates.backOverSpace) { backOverSpace() }
        if chance(rates.look) { lookBack() }
        if wild, chance(rates.wildEdit) { editEarlierWord() }
    }

    mutating func strayAndDelete() {
        var f = field, events: [TypingEvent] = []
        for _ in 0..<(1 + rng.below(4)) { events.append(.key(strayKey())) }
        f.apply(events)
        while f.text.count > field.text.count, events.count < 40, f.violation == nil {
            f.apply(.backspace); events.append(.backspace)
        }
        if same(f, field) || f.violation != nil { add(.detour, "phím thừa", events, f) }
    }

    /// ⌫ qua dấu cách vào từ trước (thêm 0–2 chữ cuối), rồi gõ lại y như cũ.
    mutating func backOverSpace() {
        var f = field, events: [TypingEvent] = []
        for _ in 0..<(1 + rng.below(3)) { f.apply(.backspace); events.append(.backspace) }
        // Chữ trần cuối từ gõ lại được bằng chính nó; chữ có dấu thì phải biết phím ⇒ thôi.
        let gone = field.text[min(f.caret, field.caret)...]
        guard f.text.count < field.text.count, gone.allSatisfy(\.isASCII) else {
            if f.violation != nil { add(.detour, "⌫ qua dấu cách", events, f) }
            return
        }
        for c in gone { f.apply(.key(c)); events.append(.key(c)) }
        if same(f, field) || f.violation != nil { add(.detour, "⌫ qua dấu cách", events, f) }
    }

    /// Đưa con trỏ tới cuối (hoặc giữa) một từ trước rồi về cuối, không gõ gì.
    mutating func lookBack() {
        let back = earlierSpot()
        var f = field
        var events: [TypingEvent] = rng.below(2) == 0 ? [.click(fromEnd: back)] : [.left(back)]
        events.append(rng.below(2) == 0 ? .click(fromEnd: 0) : .right(back))
        f.apply(events)
        if same(f, field) || f.violation != nil { add(.detour, "xem từ trước", events, f) }
    }

    /// Khoảng cách từ cuối văn bản tới cuối một từ trước (đôi khi rơi vào giữa từ).
    mutating func earlierSpot() -> Int {
        var ends: [Int] = []
        for i in stride(from: field.text.count, to: 0, by: -1)
        where field.text[i - 1].isLetter && (i == field.text.count || !field.text[i].isLetter) {
            ends.append(field.text.count - i)
        }
        guard !ends.isEmpty else { return 0 }
        return min(field.text.count, ends[rng.below(min(ends.count, 6))] + (rng.unit() < 0.2 ? 1 : 0))
    }

    /// Quay lại một từ trước, sửa thật (thêm dấu / thêm chữ / xoá), rồi về cuối gõ tiếp.
    mutating func editEarlierWord() {
        let back = earlierSpot()
        var events: [TypingEvent] = rng.below(2) == 0 ? [.click(fromEnd: back)] : [.left(back)]
        for _ in 0..<(1 + rng.below(4)) {
            switch rng.below(10) {
            case 0..<3: events.append(.backspace)
            case 3: events.append(.key(" "))
            default: events.append(.key(strayKey()))
            }
        }
        events.append(rng.below(4) == 0 ? .right(back) : .click(fromEnd: 0))
        var f = field
        f.apply(events)
        add(.wild, "sửa từ trước", events, f)
    }
}
