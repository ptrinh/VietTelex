// LearnedPhrases.swift — cụm TỰ HỌC theo thói quen gõ (#191): phần "cá nhân" của "Gợi ý cả cụm từ"
// (công tắc `phraseSuggestions`, mặc định TẮT; tắt ⇒ không dòng nào ở đây chạy). Đang gõ dở từ đầu
// đã gợi ý cụm NGƯỜI DÙNG hay gõ liền ("họ" → "học sinh", "cam" → "cảm ơn bạn nhiều"). THUẦN, không
// dữ liệu mới: đọc cặp từ / bộ ba UserLangModel đã đếm sẵn (qua `Source`).
// Song sinh android/keyboard/.../LearnedPhrases.kt — cùng ngưỡng, cùng ca kiểm (LearnedPhrasesTests).
//
// Đầu cụm: chữ đang gõ + vài ứng viên đầu pool. Mắt xích đầu (đầu → kế): số lần người dùng gõ cặp đó
// (đã trừ phần seed, SeedPairs) ≥ `minPair` và chiếm ≥ `minShare` những gì họ gõ sau đầu cụm (thay
// cho PMI của cụm tĩnh: "có" đi với đủ thứ ⇒ không cặp nào đủ phần). Nối dài tới `maxParts` âm tiết
// theo bộ ba (không có seed): ứng viên đứng đầu ≥ `minExt` lần, ≥ `extShare` của dòng bộ ba VÀ
// ≥ `extKeep` số lần của mắt xích trước ("cảm ơn" 20 lần mà "cảm ơn bạn" 3 lần ⇒ dừng ở "cảm ơn").
// Điểm = số lần gõ cặp đầu.
import Foundation

enum LearnedPhrases {
    static let minPair = 3
    static let minShare = 0.2
    static let minExt = 2
    static let extShare = 0.6
    static let extKeep = 0.5
    static let maxParts = 4
    /// Số đầu cụm xét (chữ đang gõ + ứng viên đầu pool) — chạy trên main, giữ nhỏ.
    static let maxHeads = 4
    static let nextPerHead = 2

    typealias Count = (word: String, count: Int)

    /// Số đếm cá nhân (chữ thường): sau một từ (đã trừ seed) và sau hai từ. Chỉ mục > 0, gợi ý được.
    struct Source {
        let after: (String) -> [Count]
        let after2: (String, String) -> [Count]
    }

    /// Đầu cụm: chữ đang gõ rồi các ứng viên đầu `pool` (chữ thường, không trùng), tối đa `maxHeads`.
    static func heads(_ typed: String, pool: [String]) -> [String] {
        var out: [String] = []
        for w in [typed] + pool {
            if out.count == maxHeads { break }
            let k = w.lowercased()
            if !k.isEmpty && !out.contains(k) { out.append(k) }
        }
        return out
    }

    /// Tối đa `limit` cụm (điểm giảm dần) cho các đầu cụm `heads` sau từ `prev` (`prev2` — chỉ để lọc).
    /// `allowed(từ, từ trước, từ trước nữa)` = lọc nhạy cảm cho TỪNG âm tiết. limit = 0 ⇒ không tra gì.
    static func build(_ heads: [String], src: Source, limit: Int, prev: String? = nil, prev2: String? = nil,
                      allowed: (String, String?, String?) -> Bool = { _, _, _ in true }) -> [PhraseSuggest.Phrase] {
        guard limit > 0 else { return [] }
        let prevLow = prev?.lowercased()
        var out: [PhraseSuggest.Phrase] = []
        for h in heads {
            let row = src.after(h)
            if row.isEmpty || !allowed(h, prevLow, prev2) { continue }
            let total = row.reduce(0) { $0 + $1.count }
            var taken = 0
            for n in ranked(row) {
                if taken == nextPerHead || n.count < minPair || Double(n.count) < minShare * Double(total) { break }
                if n.word == h || !allowed(n.word, h, prevLow) { continue }
                var parts = [h, n.word]
                var link = n.count
                while parts.count < maxParts {
                    let ext = src.after2(parts[parts.count - 2], parts[parts.count - 1])
                    guard let top = ranked(ext).first else { break }
                    let sum = ext.reduce(0) { $0 + $1.count }
                    if top.count < minExt || Double(top.count) < extShare * Double(sum) || Double(top.count) < extKeep * Double(link) { break }
                    if parts.contains(top.word) || !allowed(top.word, parts[parts.count - 1], parts[parts.count - 2]) { break }
                    parts.append(top.word); link = top.count
                }
                out.append(PhraseSuggest.Phrase(parts: parts, score: Double(n.count)))
                taken += 1
            }
        }
        // điểm giảm dần, hoà giữ thứ tự sinh (sort Swift không ổn định ⇒ so chỉ số); trùng chữ ⇒ giữ bản đầu
        let sorted = out.enumerated().sorted { a, b in
            a.element.score != b.element.score ? a.element.score > b.element.score : a.offset < b.offset
        }.map(\.element)
        var seen = Set<String>(), res: [PhraseSuggest.Phrase] = []
        for p in sorted where seen.insert(p.text).inserted {
            res.append(p)
            if res.count == limit { break }
        }
        return res
    }

    /// Số lần giảm dần, hoà theo chữ (ổn định giữa hai nền tảng — so theo đơn vị UTF-16 như Kotlin).
    private static func ranked(_ row: [Count]) -> [Count] {
        row.sorted { a, b in
            a.count != b.count ? a.count > b.count : a.word.utf16.lexicographicallyPrecedes(b.word.utf16)
        }
    }

    /// Cụm tự học đứng trước cụm tĩnh; trùng chữ ⇒ giữ bản tự học; tổng không quá `limit`.
    static func combine(_ learned: [PhraseSuggest.Phrase], fixed: [PhraseSuggest.Phrase], limit: Int) -> [PhraseSuggest.Phrase] {
        if learned.isEmpty { return fixed }
        var seen = Set<String>()
        return Array((learned + fixed).filter { seen.insert($0.text).inserted }.prefix(limit))
    }
}

extension UserLangModel {
    /// Nguồn cho LearnedPhrases (main): cặp từ trừ phần seed (`seed`: khoá SeedPairs.key), bộ ba nguyên.
    func learnedSource(seed: [String: Int]) -> LearnedPhrases.Source {
        LearnedPhrases.Source(
            after: { [unowned self] h in self.learnedCounts(after: h) { seed[SeedPairs.key(h, $0)] ?? 0 } },
            after2: { [unowned self] a, b in self.learnedCounts(after: a, b) })
    }
}

/// Số đếm seed của từng cặp từ (SeedData.bigrams) — để tách phần NGƯỜI DÙNG gõ khỏi phần mồi sẵn
/// trong bảng cặp từ của UserLangModel. Nạp lười ở lượt nền (`warm`, chỉ khi "Gợi ý cả cụm từ" bật);
/// main chỉ đọc `ifLoaded` (chưa nạp ⇒ lượt này chưa có cụm tự học).
enum SeedPairs {
    private static let lock = NSLock()
    private static var map: [String: Int]?

    static func key(_ a: String, _ b: String) -> String { a + UserLangModel.sep + b }

    /// Gọi ở luồng nền. Nạp một lần.
    static func warm(load: () -> [(String, String, Int)] = { SeedData.bigrams }) {
        lock.lock(); let have = map != nil; lock.unlock()
        if have { return }
        var m: [String: Int] = [:]
        for (a, b, c) in load() { m[key(a, b)] = c }
        lock.lock(); if map == nil { map = m }; lock.unlock()
    }

    static var ifLoaded: [String: Int]? { lock.lock(); defer { lock.unlock() }; return map }

    /// Test: đặt / bỏ bảng.
    static func setForTest(_ m: [String: Int]?) { lock.lock(); map = m; lock.unlock() }
}
