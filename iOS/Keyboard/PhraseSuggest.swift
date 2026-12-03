// PhraseSuggest.swift — "Gợi ý cả cụm từ" (#191, công tắc `phraseSuggestions`, mặc định TẮT).
// Song sinh android/keyboard/.../PhraseSuggest.kt — cùng ngưỡng, cùng ca kiểm (PhraseSuggestTests),
// fixture phrase-parity.txt do Kotlin sinh. Tài liệu: docs/IOS-SUGGESTIONS.md tầng 7.
//
// Đang gõ dở từ đầu đã gợi ý luôn cụm hay đi liền — "cong" → "công ty", "hồ" → "hồ chí minh". THUẦN,
// chỉ đọc vnlexicon + vnlm.bin. Đầu cụm: chữ đang gõ (nếu là âm tiết) + `heads` ứng viên đầu pool.
// Âm tiết kế: `nextPerHead` đầu của SuggestRank.topNext (bigram của đầu cụm, KHÔNG theo từ trước —
// trigram (từ trước, đầu) thưa và nhiễu) — s = PMI + 10·freq/255 ≈ ln P(kế | đầu) + C. Giữ khi
// PMI ≥ `minPmi` (cụm cố định — loại "tôi sẽ", "có thể", "công việc") và s ≥ `minLink`. Điểm cụm =
// 10·freq(đầu)/255 + s ≈ ln P(đầu, kế); < `minTotal` ⇒ bỏ. Âm tiết thứ ba: chỉ khi dòng trigram
// (đầu, kế) cho một ứng viên vượt hẳn ("hồ chí" → minh), thưởng `triBonus`. Mắt xích mỗi đầu cụm
// không phụ thuộc ngữ cảnh ⇒ cache theo id.
import Foundation

enum PhraseSuggest {
    static let minPmi = 4.0
    static let minLink = 10.5
    static let minTotal = 15.5
    static let triPmi = 5.0
    static let triLink = 12.0
    static let triMargin = 3.0
    static let triBonus = 1.0
    static let heads = 16
    static let nextPerHead = 3
    /// Gõ ít hơn 2 chữ ⇒ không gợi ý cụm (một chữ cái quá mơ hồ).
    static let minTyped = 2

    /// Một cụm: âm tiết chữ thường (dạng lexicon) + điểm xếp hạng.
    struct Phrase: Equatable {
        let parts: [String]
        let score: Double
        var text: String { parts.joined(separator: " ") }
    }

    /// Số cụm theo số ô bar: 1 ô ⇒ 0 (chỉ ứng viên chính), ≤ 4 ô ⇒ 1, 5 ô ⇒ 2.
    static func limit(forSlots slots: Int) -> Int {
        slots >= 5 ? 2 : (slots >= 2 ? 1 : 0)
    }

    /// Tối đa `limit` cụm (điểm giảm dần) cho chữ đang gõ `typed` với pool VNSuggest `pool`, sau
    /// từ `prev` (và `prev2` — chỉ để lọc). `allowed(từ, từ trước, từ trước nữa)` = lọc nhạy cảm
    /// cho TỪNG âm tiết trong cụm. limit = 0 ⇒ không tra gì.
    static func build(_ typed: String, pool: [VNSuggest.Match], prev: String?, limit: Int,
                      prev2: String? = nil,
                      allowed: (String, String?, String?) -> Bool = { _, _, _ in true },
                      lm: SyllableLM? = SyllableLM.shared) -> [Phrase] {
        guard limit > 0, let lm, typed.count >= minTyped else { return [] }
        // đầu cụm: chữ đang gõ (đúng âm tiết) trước, rồi pool; trùng id ⇒ bỏ
        var hs: [Int] = []
        if let id = VNSuggest.lexiconId(of: typed) { hs.append(id) }
        for m in pool {
            if hs.count > heads { break }
            if m.id >= 0 && !hs.contains(m.id) { hs.append(m.id) }
        }
        let prevLow = prev?.lowercased()
        var out: [Phrase] = []
        for h in hs {
            let ls = links(h, lm: lm)
            guard let hw = ls.first?.parts[0], allowed(hw, prevLow, prev2) else { continue }
            let headTerm = fw * Double(VNSuggest.freq(id: h))
            for l in ls {
                if headTerm + l.score < minTotal { continue }
                if !allowed(l.parts[1], hw, prevLow) { continue }
                // âm tiết thứ ba bị lọc ⇒ bỏ cả cụm (cắt còn hai có thể thành tên dở: "hồ chí")
                if l.parts.count == 3 && !allowed(l.parts[2], l.parts[1], hw) { continue }
                out.append(Phrase(parts: l.parts, score: headTerm + l.score))
            }
        }
        // điểm giảm dần, hoà giữ thứ tự sinh (sort Swift không ổn định ⇒ so chỉ số); trùng chữ ⇒ giữ bản đầu
        let sorted = out.enumerated().sorted { a, b in
            a.element.score != b.element.score ? a.element.score > b.element.score : a.offset < b.offset
        }.map(\.element)
        var seen = Set<String>(), res: [Phrase] = []
        for p in sorted where seen.insert(p.text).inserted {
            res.append(p)
            if res.count == limit { break }
        }
        return res
    }

    private static let fw = SuggestRank.nextFreqWeight / 255

    /// Mắt xích của một đầu cụm (không phụ thuộc ngữ cảnh): âm tiết + điểm s (đã cộng thưởng trigram).
    private struct Link { let parts: [String]; let score: Double }

    /// Cache theo id đầu cụm — gõ thêm chữ, pool đổi nhưng đầu cụm lặp lại ⇒ không tra lại vnlm.
    private static let cacheLimit = 1024
    private static var cache: [Int: [Link]] = [:]
    private static weak var cacheLm: SyllableLM?
    private static let lock = NSLock()

    /// Test / đo: bỏ cache (đo lượt lạnh).
    static func clearCache() { lock.lock(); cache.removeAll(); lock.unlock() }

    private static func links(_ h: Int, lm: SyllableLM) -> [Link] {
        lock.lock()
        if cacheLm !== lm { cache.removeAll(); cacheLm = lm }
        if let c = cache[h] { lock.unlock(); return c }
        lock.unlock()
        let ls = computeLinks(h, lm: lm)
        lock.lock()
        if cacheLm === lm {
            if cache.count >= cacheLimit { cache.removeAll(keepingCapacity: true) }
            cache[h] = ls
        }
        lock.unlock()
        return ls
    }

    private static func computeLinks(_ h: Int, lm: SyllableLM) -> [Link] {
        let hw = VNSuggest.display(h)
        guard let top = SuggestRank.topNext(hw, prev2: nil, limit: nextPerHead, lm: lm) else { return [] }
        var out: [Link] = []
        for i in top.ids.indices {
            let s = top.scores[i]
            if s < minLink || s - fw * Double(VNSuggest.freq(id: top.ids[i])) < minPmi { continue }
            let nw = VNSuggest.display(top.ids[i])
            let mw = third(hw, nw, lm: lm)
            let parts = mw.map { [hw, nw, $0] } ?? [hw, nw]
            if incompleteName(parts, lm: lm) { continue }
            out.append(Link(parts: parts, score: mw != nil ? s + triBonus : s))
        }
        return out
    }

    /// Âm tiết thứ ba sau (đầu, kế) — chỉ khi dòng trigram cho một ứng viên vượt hẳn; nil nếu không.
    private static func third(_ hw: String, _ nw: String, lm: SyllableLM) -> String? {
        guard let t = SuggestRank.topNext(nw, prev2: hw, limit: 2, lm: lm), t.trigram, let s = t.scores.first
        else { return nil }
        let margin = t.scores.count > 1 ? s - t.scores[1] : s
        if s - fw * Double(VNSuggest.freq(id: t.ids[0])) < triPmi || s < triLink || margin < triMargin { return nil }
        let mw = VNSuggest.display(t.ids[0])
        // "viện trưởng viện" (mảnh của chuỗi dài hơn) ⇒ không nối
        return mw == hw ? nil : mw
    }

    /// Cụm dừng giữa tên riêng: có mắt xích chuỗi tên (DisplayCase.chains) mà âm tiết hay theo sau
    /// nhất lại nối tiếp chuỗi ("phố hồ chí" — thiếu "minh") ⇒ bỏ. "việt nam" giữ (sau là "cộng").
    private static func incompleteName(_ parts: [String], lm: SyllableLM) -> Bool {
        guard let last = parts.last, let cont = DisplayCase.chains[last],
              (1..<parts.count).contains(where: { DisplayCase.chainCapitalizes(parts[$0], after: parts[$0 - 1]) }),
              let t = SuggestRank.topNext(last, prev2: parts[parts.count - 2], limit: 1, lm: lm), let id = t.ids.first
        else { return false }
        return cont.contains(VNSuggest.display(id))
    }

    /// Hoa/thường của cụm khi hiển thị: từng âm tiết qua `resolve` (DisplayCase + hoa/thường đã học,
    /// ngữ cảnh là âm tiết trước); có một mắt xích là CHUỖI tên riêng ⇒ hoa đầu mọi âm tiết
    /// ("Hồ Chí Minh"). Shift / chữ đã gõ áp SAU (SuggestionCase).
    static func properCase(_ parts: [String], after: String?,
                           resolve: (String, String?) -> String = { DisplayCase.apply($0, after: $1) }) -> String {
        let chain = parts.indices.dropFirst().contains { DisplayCase.chainCapitalizes(parts[$0], after: parts[$0 - 1]) }
        if chain { return parts.map { $0.prefix(1).uppercased() + $0.dropFirst() }.joined(separator: " ") }
        return parts.indices.map { resolve(parts[$0], $0 == 0 ? after : parts[$0 - 1]) }.joined(separator: " ")
    }

    /// Ghép cụm vào danh sách ứng viên đơn: ứng viên chính (`words[0]`) giữ ô, cụm chiếm ngay các ô
    /// sau, ứng viên đơn còn lại dời phải. Cụm trùng (không phân biệt hoa/thường) một ứng viên đơn,
    /// hoặc trùng nhau, bị bỏ. Không có ứng viên đơn (gõ đủ "việt") ⇒ cụm đứng đầu.
    static func merge(_ words: [String], phrases: [String]) -> [String] {
        if phrases.isEmpty { return words }
        var seen = Set(words.map { $0.lowercased() })
        let add = phrases.filter { seen.insert($0.lowercased()).inserted }
        if add.isEmpty { return words }
        return Array(words.prefix(1)) + add + Array(words.dropFirst())
    }
}
