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
//
// Gõ TRỌN âm tiết có nhiều cụm mạnh (#191 tiếp, "hôm" → hôm nay / hôm qua): chữ đang gõ là đúng một âm
// tiết lexicon, không kém tần suất ứng viên đầu pool (gõ thiếu dấu "cong" — ý là "công" — không tính), và
// có ≥ `exactMin` cụm đạt ngưỡng thường bắt đầu bằng chính nó ⇒ cụm được lấy tới `wideLimit(forSlots:)`
// ô (mọi ô trừ ứng viên chính). Mắt xích của riêng đầu cụm đó xét rộng hơn: `widePerHead` đầu của
// topNext, PMI ≥ `widePmi` (đầu cụm đã chốt bằng chữ gõ ⇒ nới nhẹ; dưới 3,5 nhiễu mảnh từ ghép "quan
// đến", "giới thứ", "bình toàn"). Gõ tiền tố / cụm yếu ⇒ y như cũ (`limit(forSlots:)`).
//
// Ô LẤP (#191 tiếp, `fill`): đang gõ trọn âm tiết mà bar còn ô trống sau ứng viên đơn + cụm mạnh ⇒ lấp
// bằng cụm bắt đầu bằng CHÍNH chữ gõ, ngưỡng nới nhẹ ("ảnh" → ảnh hưởng, ảnh chụp; "vài" → vài tuần,
// vài giây) TRƯỚC khi đệm từ hay gõ chung chung. Mắt xích: `fillPerHead` đầu của topNext, PMI ≥
// `fillPmi` (= sàn nhiễu `widePmi`: "quan đến" 2,8, "ảnh và" 2,9 vẫn loại), s ≥ `fillLink` (nới từ
// `minLink`); mắt xích ngoài ngưỡng thường mà là mảnh từ ghép rẽ hai nhánh ("người đàn" → ông / bà) ⇒
// bỏ (`fillForkLink`). Chỉ tính ở lượt nền khi pool + cụm chưa đủ ô; cache chung với các mắt xích khác.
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
    /// Gõ trọn âm tiết: số cụm đạt ngưỡng thường (đầu = chữ gõ) tối thiểu để cụm lấy hết các ô sau ô chính.
    static let exactMin = 2
    /// Gõ trọn âm tiết (đã đủ `exactMin`): xét `widePerHead` âm tiết kế đầu, PMI ≥ `widePmi`.
    static let widePerHead = 6
    static let widePmi = 3.5
    /// Ô lấp (`fill`): xét `fillPerHead` âm tiết kế đầu, PMI ≥ `fillPmi`, s ≥ `fillLink`.
    static let fillPerHead = 12
    static let fillPmi = 3.5
    static let fillLink = 10.0
    /// Ô lấp: mắt xích mà hai âm tiết thứ ba hàng đầu đều mạnh tới mức này (và PMI ≥ `triPmi`) là mảnh
    /// từ ghép ("người đàn") ⇒ bỏ. Chọn trên 427 đầu cụm tần suất cao: 12,0 còn loại cả "ảnh chụp"
    /// (nhánh hai s 12,3), 13,0 lọt "người đàn" (12,7).
    static let fillForkLink = 12.5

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

    /// Số cụm tối đa khi gõ TRỌN một âm tiết có nhiều cụm mạnh ("hôm"): mọi ô trừ ô ứng viên chính
    /// (3 ô ⇒ 2, 5 ô ⇒ 4); không bao giờ ít hơn `limit(forSlots:)`.
    static func wideLimit(forSlots slots: Int) -> Int {
        max(limit(forSlots: slots), slots - 1)
    }

    /// Tối đa `limit` cụm (điểm giảm dần) cho chữ đang gõ `typed` với pool VNSuggest `pool`, sau
    /// từ `prev` (và `prev2` — chỉ để lọc). `allowed(từ, từ trước, từ trước nữa)` = lọc nhạy cảm
    /// cho TỪNG âm tiết trong cụm. limit = 0 ⇒ không tra gì. `wide` (> limit, thường
    /// `wideLimit(forSlots:)`): trần khi `typed` là trọn âm tiết có ≥ `exactMin` cụm mạnh — xem đầu
    /// file; nil ⇒ = limit (hành vi cũ).
    static func build(_ typed: String, pool: [VNSuggest.Match], prev: String?, limit: Int,
                      wide: Int? = nil, prev2: String? = nil,
                      allowed: (String, String?, String?) -> Bool = { _, _, _ in true },
                      lm: SyllableLM? = SyllableLM.shared) -> [Phrase] {
        guard limit > 0, let lm, typed.count >= minTyped else { return [] }
        let wide = wide ?? limit
        // đầu cụm: chữ đang gõ (đúng âm tiết) trước, rồi pool; trùng id ⇒ bỏ
        var hs: [Int] = []
        let typedId = VNSuggest.lexiconId(of: typed)
        if let id = typedId { hs.append(id) }
        for m in pool {
            if hs.count > heads { break }
            if m.id >= 0 && !hs.contains(m.id) { hs.append(m.id) }
        }
        let prevLow = prev?.lowercased()
        var out: [Phrase] = []
        var exact = false
        for h in hs {
            let n = emit(h, links(h, lm: lm), prevLow: prevLow, prev2: prev2, allowed: allowed, into: &out)
            // gõ trọn âm tiết (không kém tần suất ứng viên đầu pool — pool xếp tần suất giảm dần) có
            // ≥ exactMin cụm mạnh ⇒ thêm mắt xích rộng của riêng nó, trần thành `wide`
            if h == typedId && wide > limit && n >= exactMin &&
                (pool.isEmpty || VNSuggest.freq(id: h) >= pool[0].freq) {
                exact = true
                emit(h, links(h + wideKey, lm: lm), prevLow: prevLow, prev2: prev2, allowed: allowed, into: &out)
            }
        }
        let cap = exact ? max(wide, limit) : limit
        // ô nới rộng (`wide`) chỉ cho cụm bắt đầu bằng chữ đang gõ ("hổm nay" khi gõ "hôm" vẫn theo limit)
        let tw = exact ? typedId.map { VNSuggest.display($0) } : nil
        // điểm giảm dần, hoà giữ thứ tự sinh (sort Swift không ổn định ⇒ so chỉ số); trùng chữ ⇒ giữ bản đầu
        let sorted = out.enumerated().sorted { a, b in
            a.element.score != b.element.score ? a.element.score > b.element.score : a.offset < b.offset
        }.map(\.element)
        var seen = Set<String>(), res: [Phrase] = []
        for p in sorted {
            if res.count >= cap { break }
            if res.count >= (p.parts[0] == tw ? wide : limit) { continue }
            if seen.insert(p.text).inserted { res.append(p) }
        }
        return res
    }

    /// Ô LẤP (#191 tiếp): tối đa `limit` cụm (điểm giảm dần) bắt đầu bằng CHÍNH chữ gõ `typed` theo
    /// ngưỡng nới (`fillPmi` / `fillLink` / `fillPerHead`) — để lấp ô còn trống SAU ứng viên đơn + cụm
    /// mạnh, trước từ đệm chung chung (`appendFill`). Chỉ khi `typed` là đúng một âm tiết lexicon không
    /// kém tần suất ứng viên đầu pool (như ô nới rộng của `build`); lọc nhạy cảm `allowed` y như `build`.
    static func fill(_ typed: String, pool: [VNSuggest.Match], prev: String?, limit: Int,
                     prev2: String? = nil,
                     allowed: (String, String?, String?) -> Bool = { _, _, _ in true },
                     lm: SyllableLM? = SyllableLM.shared) -> [Phrase] {
        guard limit > 0, let lm, typed.count >= minTyped, let h = VNSuggest.lexiconId(of: typed),
              pool.isEmpty || VNSuggest.freq(id: h) >= pool[0].freq else { return [] }
        var out: [Phrase] = []
        emit(h, links(h + fillKey, lm: lm), prevLow: prev?.lowercased(), prev2: prev2, allowed: allowed, into: &out)
        // điểm giảm dần, hoà giữ thứ tự sinh
        let sorted = out.enumerated().sorted { a, b in
            a.element.score != b.element.score ? a.element.score > b.element.score : a.offset < b.offset
        }.map(\.element)
        var seen = Set<String>(), res: [Phrase] = []
        for p in sorted where res.count < limit && seen.insert(p.text).inserted { res.append(p) }
        return res
    }

    /// Lấp `base` (ô đã có: ứng viên đơn + cụm) tới `need` bằng cụm lấp `fill` (đã hoa/thường hiển
    /// thị), bỏ cụm trùng (không phân biệt hoa/thường) ô đã có; đủ ô ⇒ trả `base` nguyên vẹn.
    static func appendFill(_ base: [String], fill: [String], need: Int) -> [String] {
        guard base.count < need, !fill.isEmpty else { return base }
        var seen = Set(base.map { $0.lowercased() }), out = base
        for f in fill where out.count < need && seen.insert(f.lowercased()).inserted { out.append(f) }
        return out
    }

    /// Thêm cụm của đầu cụm `h` (mắt xích `ls`) qua ngưỡng tổng + lọc nhạy cảm; trả số cụm đã thêm.
    @discardableResult
    private static func emit(_ h: Int, _ ls: [Link], prevLow: String?, prev2: String?,
                             allowed: (String, String?, String?) -> Bool, into out: inout [Phrase]) -> Int {
        guard let hw = ls.first?.parts[0], allowed(hw, prevLow, prev2) else { return 0 }
        let headTerm = fw * Double(VNSuggest.freq(id: h))
        var n = 0
        for l in ls {
            if headTerm + l.score < minTotal { continue }
            if !allowed(l.parts[1], hw, prevLow) { continue }
            // âm tiết thứ ba bị lọc ⇒ bỏ cả cụm (cắt còn hai có thể thành tên dở: "hồ chí")
            if l.parts.count == 3 && !allowed(l.parts[2], l.parts[1], hw) { continue }
            out.append(Phrase(parts: l.parts, score: headTerm + l.score)); n += 1
        }
        return n
    }

    private static let fw = SuggestRank.nextFreqWeight / 255

    /// Mắt xích của một đầu cụm (không phụ thuộc ngữ cảnh): âm tiết + điểm s (đã cộng thưởng trigram).
    private struct Link { let parts: [String]; let score: Double }

    /// Khoá cache mắt xích RỘNG của đầu cụm h = h + wideKey (id lexicon < 2^24); mắt xích LẤP = h + fillKey.
    private static let wideKey = 1 << 24
    private static let fillKey = 2 << 24

    /// Cache theo id đầu cụm — gõ thêm chữ, pool đổi nhưng đầu cụm lặp lại ⇒ không tra lại vnlm.
    /// Khoá ≥ wideKey = mắt xích rộng (chỉ tính khi gõ trọn âm tiết có nhiều cụm mạnh); ≥ fillKey = mắt
    /// xích lấp (chỉ tính khi bar còn ô trống).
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
        let ls = h >= fillKey ? computeLinks(h - fillKey, lm: lm, per: fillPerHead, minPmi: fillPmi, minLink: fillLink, fill: true)
            : h >= wideKey ? computeLinks(h - wideKey, lm: lm, per: widePerHead, minPmi: widePmi)
            : computeLinks(h, lm: lm, per: nextPerHead, minPmi: minPmi)
        lock.lock()
        if cacheLm === lm {
            if cache.count >= cacheLimit { cache.removeAll(keepingCapacity: true) }
            cache[h] = ls
        }
        lock.unlock()
        return ls
    }

    /// `per` âm tiết kế đầu của topNext, giữ khi PMI ≥ `minPmi` và s ≥ `minLink`. `fill` (mắt xích lấp):
    /// mắt xích không đạt ngưỡng thường mà là mảnh mở đầu của ≥ 2 cụm ba âm tiết mạnh (`fork`) ⇒ bỏ.
    private static func computeLinks(_ h: Int, lm: SyllableLM, per: Int, minPmi: Double,
                                     minLink: Double = PhraseSuggest.minLink, fill: Bool = false) -> [Link] {
        let hw = VNSuggest.display(h)
        guard let top = SuggestRank.topNext(hw, prev2: nil, limit: per, lm: lm) else { return [] }
        var out: [Link] = []
        for i in top.ids.indices {
            let s = top.scores[i]
            let pmi = s - fw * Double(VNSuggest.freq(id: top.ids[i]))
            if s < minLink || pmi < minPmi { continue }
            let nw = VNSuggest.display(top.ids[i])
            let t = SuggestRank.topNext(nw, prev2: hw, limit: 2, lm: lm)
            let mw = third(hw, t)
            if fill, mw == nil, !(i < nextPerHead && pmi >= Self.minPmi && s >= Self.minLink), fork(t) { continue }
            let parts = mw.map { [hw, nw, $0] } ?? [hw, nw]
            if incompleteName(parts, lm: lm) { continue }
            out.append(Link(parts: parts, score: mw != nil ? s + triBonus : s))
        }
        return out
    }

    /// Âm tiết thứ ba sau (đầu `hw`, kế) — `t` = topNext(kế, đầu, 2); chỉ khi dòng trigram cho một ứng
    /// viên vượt hẳn; nil nếu không.
    private static func third(_ hw: String, _ t: SuggestRank.Top?) -> String? {
        guard let t, t.trigram, let s = t.scores.first else { return nil }
        let margin = t.scores.count > 1 ? s - t.scores[1] : s
        if s - fw * Double(VNSuggest.freq(id: t.ids[0])) < triPmi || s < triLink || margin < triMargin { return nil }
        let mw = VNSuggest.display(t.ids[0])
        // "viện trưởng viện" (mảnh của chuỗi dài hơn) ⇒ không nối
        return mw == hw ? nil : mw
    }

    /// (đầu, kế) là MẢNH của từ ghép dài hơn rẽ hai nhánh ("người đàn" → ông / bà, "máy khử" → độc /
    /// trùng): dòng trigram có hai ứng viên đầu đều mạnh (PMI ≥ `triPmi`, s ≥ `fillForkLink`) — `third`
    /// không chọn được nhánh nào. `t` = topNext(kế, đầu, 2).
    private static func fork(_ t: SuggestRank.Top?) -> Bool {
        guard let t, t.trigram, t.ids.count >= 2 else { return false }
        for j in 0..<2 where t.scores[j] < fillForkLink || t.scores[j] - fw * Double(VNSuggest.freq(id: t.ids[j])) < triPmi {
            return false
        }
        return true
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
