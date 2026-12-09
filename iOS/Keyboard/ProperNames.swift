// ProperNames.swift — "Gợi ý tên riêng" (#191, công tắc `properNameSuggestions`, mặc định BẬT).
// Song sinh android/keyboard/.../ProperNames.kt — cùng luật, cùng ca kiểm (ProperNamesTests). Dữ liệu:
// Scripts/proper-names.txt → ProperNamesData.swift (sinh bởi Scripts/gen-proper-names.py).
// Tài liệu: docs/IOS-SUGGESTIONS.md tầng 7b.
//
// Đang gõ dở mà chữ vừa gõ là đầu một tên riêng ⇒ gợi ý tên viết hoa chuẩn: "cầu" → "Cầu Giấy",
// "hồ chí" → "Hồ Chí Minh". So khớp từng âm tiết, không phân biệt hoa/thường và vị trí dấu ("hoà" ≡ "hòa"):
// - âm tiết gõ CÓ dấu ⇒ so cả dấu: phần chữ (bỏ dấu thanh) bằng nhau / là tiền tố, dấu thanh trùng (gõ dở
//   chưa có dấu thanh thì bỏ qua thanh);
// - âm tiết gõ KHÔNG dấu ("ho chi") ⇒ so dạng bỏ hết dấu — trừ khi chỉ có MỘT âm tiết (không từ đã chốt
//   nào thuộc tên): khi đó phải đúng cả dấu ("an" → An Giang; "cau", "la", "ha" không kéo tên lên).
// Hạng: MẠNH = ≥ 2 âm tiết trọn vẹn khớp (từ đã chốt + chữ đang gõ), hoặc 2 từ đã chốt + chữ đang gõ
// dở, hoặc 1 từ đã chốt + chữ đang gõ dở mà đã đủ rõ (chỉ MỘT tên khớp tiền tố, đã gõ ≥ `minPrefix` chữ:
// "hồ ch" → Hồ Chí Minh, "cầu giây" → Cầu Giấy) — đứng ngay sau ứng viên chính, tối đa `strongLimit`.
// YẾU = một âm tiết trọn, hoặc 1 từ đã chốt + chữ đang gõ dở chưa đủ rõ ("hà n": Hà Nội / Hà Nam) — xếp
// CUỐI, chỉ hiện khi còn ô, tối đa 1. Chạm tên có từ đã chốt (`Match.context`) ⇒
// thay cả đuôi "từ đã chốt + chữ đang gõ" (kiểm lại trước khi xoá).
// Hiệu năng: tắt ⇒ không gọi gì, ProperNamesData không đọc. Bật ⇒ lần tra đầu dựng chỉ mục (~1.100
// tên, một lần, ở suggestQueue); mỗi phím = ≤ 3 lần tra Dictionary + so vài chuỗi đã tính sẵn.
import Foundation

enum ProperNames {
    /// Số tên MẠNH tối đa mỗi lượt.
    static let strongLimit = 2
    /// Chữ đang gõ dở (dạng bỏ dấu) tối thiểu để một tên DUY NHẤT khớp tiền tố thành MẠNH.
    static let minPrefix = 2

    /// Một tên khớp: `name` viết hoa chuẩn; `context` = các từ đã chốt trước con trỏ thuộc tên (sẽ bị thay).
    struct Match: Equatable {
        let name: String
        let context: [String]
        let strong: Bool
    }

    /// Một âm tiết đã tính sẵn: dạng bỏ hết dấu, phần chữ (bỏ dấu thanh), dấu thanh (0 = ngang).
    struct Syl: Equatable {
        let fold: String
        let base: String
        let tone: Int
        var plain: Bool { fold == base && tone == 0 }
    }

    struct Entry {
        let name: String
        let category: String
        let syls: [Syl]
    }

    private final class Index {
        let entries: [Entry]
        /// khoá: dạng bỏ dấu của âm tiết đầu.
        let byFirst: [String: [Int]]
        /// khoá: dạng bỏ dấu của hai âm tiết đầu (tên ≥ 3 âm tiết).
        let byTwo: [String: [Int]]
        init(entries: [Entry], byFirst: [String: [Int]], byTwo: [String: [Int]]) {
            self.entries = entries; self.byFirst = byFirst; self.byTwo = byTwo
        }
    }

    private static let lock = NSLock()
    private static var index: Index?

    /// Đã dựng chỉ mục chưa (test: tắt công tắc ⇒ không nạp).
    static var isLoaded: Bool { lock.lock(); defer { lock.unlock() }; return index != nil }

    /// Test: bỏ chỉ mục (kiểm "tắt ⇒ không nạp").
    static func unloadForTest() { lock.lock(); index = nil; lock.unlock() }

    /// Mọi tên theo thứ tự nguồn (test dữ liệu).
    static func entries() -> [Entry] { load().entries }

    private static func load() -> Index {
        lock.lock(); defer { lock.unlock() }
        if let ix = index { return ix }
        let entries = parse(ProperNamesData.text)
        var first: [String: [Int]] = [:]
        var two: [String: [Int]] = [:]
        first.reserveCapacity(entries.count * 2)
        for (i, e) in entries.enumerated() {
            first[e.syls[0].fold, default: []].append(i)
            if e.syls.count >= 3 { two[e.syls[0].fold + " " + e.syls[1].fold, default: []].append(i) }
        }
        let ix = Index(entries: entries, byFirst: first, byTwo: two)
        index = ix
        return ix
    }

    /// Đọc văn bản nguồn: "@nhóm" đổi nhóm, "#" chú thích, dòng trống bỏ; còn lại một tên mỗi dòng.
    static func parse(_ text: String) -> [Entry] {
        var out: [Entry] = []
        out.reserveCapacity(512)
        var cat = ""
        for sub in text.split(separator: "\n", omittingEmptySubsequences: true) {
            let line = String(sub)
            if line.hasPrefix("#") { continue }
            if line.hasPrefix("@") { cat = String(line.dropFirst()); continue }
            let parts = line.split(separator: " ", omittingEmptySubsequences: false).map(String.init)
            if parts.count < 2 { continue }
            out.append(Entry(name: line, category: cat, syls: parts.map(syl)))
        }
        return out
    }

    /// Tách dấu một âm tiết: NFD, bỏ dấu thanh (sắc/huyền/hỏi/ngã/nặng → 1…5) ⇒ `base` (dựng lại NFC,
    /// chữ thường); bỏ mọi dấu + đ→d ⇒ `fold`. = Kotlin `syl`.
    static func syl(_ w: String) -> Syl {
        var base = String.UnicodeScalarView()
        var fold = String.UnicodeScalarView()
        var tone = 0
        for u in w.lowercased().decomposedStringWithCanonicalMapping.unicodeScalars {
            let t = toneOf(u.value)
            if t > 0 { tone = t; continue }
            base.append(u)
            if u.properties.generalCategory == .nonspacingMark { continue }
            fold.append(u == "đ" ? "d" : u)
        }
        return Syl(fold: String(fold), base: String(base).precomposedStringWithCanonicalMapping, tone: tone)
    }

    private static func toneOf(_ v: UInt32) -> Int {
        switch v {
        case 0x301: return 1
        case 0x300: return 2
        case 0x309: return 3
        case 0x303: return 4
        case 0x323: return 5
        default: return 0
        }
    }

    /// Âm tiết gõ `t` khớp TRỌN âm tiết tên `s`.
    private static func same(_ s: Syl, _ t: Syl) -> Bool {
        t.plain ? s.fold == t.fold : (s.base == t.base && s.tone == t.tone)
    }

    /// Khớp ĐÚNG cả dấu (kể cả khi gõ không dấu): âm tiết đầu đứng một mình.
    private static func exact(_ s: Syl, _ t: Syl) -> Bool { s.base == t.base && s.tone == t.tone }

    /// Âm tiết gõ dở `t` là tiền tố âm tiết tên `s` (chưa gõ dấu thanh ⇒ bỏ qua thanh).
    private static func prefix(_ s: Syl, _ t: Syl) -> Bool {
        t.plain ? s.fold.hasPrefix(t.fold) : (s.base.hasPrefix(t.base) && (t.tone == 0 || s.tone == t.tone))
    }

    private static func word(_ w: String?) -> String? {
        guard let w, !w.isEmpty, !w.contains(" ") else { return nil }
        return w
    }

    /// Tên khớp với chữ đang gõ `typed` sau các từ đã chốt `prev` (ngay trước) và `prev2`: tối đa
    /// `strongLimit` tên MẠNH (đứng trước) rồi tối đa 1 tên YẾU. Chữ đang gõ rỗng / có dấu cách ⇒ rỗng.
    static func lookup(_ typed: String, prev: String?, prev2: String?) -> [Match] {
        if typed.isEmpty || typed.contains(" ") { return [] }
        let ix = load()
        let t = syl(typed)
        if t.fold.isEmpty { return [] }
        var strong: [Match] = []
        var weak: Match?
        let w1 = word(prev)
        let w2 = w1 == nil ? nil : word(prev2)
        let p1 = w1.map(syl)
        let p2 = w2.map(syl)
        func has(_ name: String) -> Bool { strong.contains { $0.name == name } || weak?.name == name }
        // 2 từ đã chốt + chữ đang gõ (dở cũng được): mạnh
        if let p1, let p2, let w1, let w2, let list = ix.byTwo[p2.fold + " " + p1.fold] {
            for i in list {
                if strong.count >= strongLimit { break }
                let e = ix.entries[i]
                if same(e.syls[0], p2) && same(e.syls[1], p1) && prefix(e.syls[2], t) && !has(e.name) {
                    strong.append(Match(name: e.name, context: [w2, w1], strong: true))
                }
            }
        }
        // 1 từ đã chốt + chữ đang gõ: trọn ⇒ mạnh; dở ⇒ mạnh khi chỉ MỘT tên khớp và đã gõ ≥ minPrefix chữ, không thì yếu
        if let p1, let w1, let list = ix.byFirst[p1.fold] {
            var partial: Int?
            var partials = 0
            for i in list {
                let e = ix.entries[i]
                if !same(e.syls[0], p1) || has(e.name) { continue }
                if same(e.syls[1], t) {
                    if strong.count < strongLimit { strong.append(Match(name: e.name, context: [w1], strong: true)) }
                } else if prefix(e.syls[1], t) {
                    if partial == nil { partial = i }
                    partials += 1
                }
            }
            if let i = partial {
                let name = ix.entries[i].name
                if partials == 1 && t.fold.count >= minPrefix && strong.count < strongLimit {
                    strong.append(Match(name: name, context: [w1], strong: true))
                } else if weak == nil {
                    weak = Match(name: name, context: [w1], strong: false)
                }
            }
        }
        // không ngữ cảnh: chữ đang gõ là trọn âm tiết đầu ⇒ yếu
        if weak == nil && strong.isEmpty, let list = ix.byFirst[t.fold] {
            for i in list where exact(ix.entries[i].syls[0], t) {
                weak = Match(name: ix.entries[i].name, context: [], strong: false)
                break
            }
        }
        if let weak { return strong + [weak] }
        return strong
    }

    /// Ghép vào danh sách ứng viên đơn `words`: ứng viên chính giữ ô, `front` (tên MẠNH + cụm) ngay sau,
    /// ứng viên đơn còn lại, rồi `back` (tên YẾU) ở CUỐI. Trùng (không phân biệt hoa/thường) ⇒ bỏ.
    static func place(_ words: [String], front: [String], back: [String]) -> [String] {
        let merged = PhraseSuggest.merge(words, phrases: front)
        if back.isEmpty { return merged }
        var seen = Set(merged.map { $0.lowercased() })
        let add = back.filter { seen.insert($0.lowercased()).inserted }
        return add.isEmpty ? merged : merged + add
    }
}
