package com.viettelex.keyboard

/**
 * "Gợi ý cả cụm từ" (#191, công tắc [KeyboardSettings.phraseSuggestions], mặc định TẮT): đang gõ
 * dở từ đầu đã gợi ý luôn cụm hay đi liền — "cong" → "công ty", "ho" → "hồ chí minh". THUẦN, chỉ
 * đọc vnlexicon + vnlm.bin (không dữ liệu mới); song sinh iOS PhraseSuggest.swift (cùng ngưỡng,
 * cùng ca kiểm PhraseSuggestTests). Tài liệu: iOS/docs/IOS-SUGGESTIONS.md tầng 7.
 *
 * Đầu cụm: chữ đang gõ (nếu là âm tiết) + [HEADS] ứng viên đầu pool VNSuggest (tần suất tĩnh).
 * Âm tiết kế: [NEXT_PER_HEAD] đầu của [SuggestRank.topNext] (bigram của đầu cụm, KHÔNG theo từ
 * trước: trigram (từ trước, đầu) thưa và nhiễu — "phố hỏi cửa", "đi hai ô") — điểm
 * s = PMI + 10·freq/255 ≈ ln P(kế | đầu) + C. Giữ khi PMI ≥ [MIN_PMI] (cụm cố định: P(kế|đầu) ≥ ~55
 * lần bình thường — loại "tôi sẽ", "có thể", "công việc" là ghép tự do) và s ≥ [MIN_LINK].
 * Điểm cụm = 10·freq(đầu)/255 + s ≈ ln P(đầu, kế); < [MIN_TOTAL] ⇒ bỏ (đầu hiếm: "xình xịch").
 * Âm tiết thứ ba: chỉ khi có dòng trigram (đầu, kế) và hạng 1 vượt hẳn — PMI ≥ [TRI_PMI],
 * s ≥ [TRI_LINK], hơn hạng 2 ≥ [TRI_MARGIN] ("hồ chí" → minh), thưởng [TRI_BONUS] (một chạm
 * thêm cả âm tiết gần như chắc chắn). Mắt xích mỗi đầu cụm không phụ thuộc ngữ cảnh ⇒ cache
 * theo id (gõ thêm chữ, đầu cụm lặp lại). Ngưỡng chọn bằng tay trên bảng in PhraseSuggestTests.table.
 */
object PhraseSuggest {
    const val MIN_PMI = 4.0
    const val MIN_LINK = 10.5
    const val MIN_TOTAL = 15.5
    const val TRI_PMI = 5.0
    const val TRI_LINK = 12.0
    const val TRI_MARGIN = 3.0
    const val TRI_BONUS = 1.0
    const val HEADS = 16
    const val NEXT_PER_HEAD = 3
    /** Gõ ít hơn 2 chữ ⇒ không gợi ý cụm (một chữ cái quá mơ hồ). */
    const val MIN_TYPED = 2

    /** Một cụm: âm tiết chữ thường (dạng lexicon) + điểm xếp hạng. */
    class Phrase(val parts: List<String>, val score: Double) {
        val text: String get() = parts.joinToString(" ")
    }

    /** Số cụm theo số ô bar: 1 ô ⇒ 0 (chỉ ứng viên chính), ≤ 4 ô ⇒ 1, 5 ô ⇒ 2. */
    fun limitFor(slots: Int): Int = when {
        slots >= 5 -> 2
        slots >= 2 -> 1
        else -> 0
    }

    /**
     * Tối đa [limit] cụm (điểm giảm dần) cho chữ đang gõ [typed] với pool VNSuggest [pool] (đã
     * xếp theo tần suất), sau từ [prev] (và [prev2] — chỉ để lọc). [allowed] (từ, từ trước, từ trước
     * nữa) = lọc nhạy cảm cho TỪNG âm tiết trong cụm theo ngữ cảnh của nó. limit = 0 ⇒ không tra gì.
     */
    fun build(typed: String, pool: List<VNSuggest.Match>, prev: String?, limit: Int,
              prev2: String? = null,
              allowed: (word: String, after: String?, prev2: String?) -> Boolean = { _, _, _ -> true },
              lm: SyllableLM? = SyllableLM.shared): List<Phrase> {
        if (limit <= 0 || lm == null || Cp.count(typed) < MIN_TYPED) return emptyList()
        // đầu cụm: chữ đang gõ (đúng âm tiết) trước, rồi pool; trùng id ⇒ bỏ
        val heads = ArrayList<Int>(HEADS + 1)
        VNSuggest.lexiconId(typed).let { if (it >= 0) heads.add(it) }
        for (m in pool) {
            if (heads.size > HEADS) break
            if (m.id >= 0 && m.id !in heads) heads.add(m.id)
        }
        val prevLow = prev?.lowercase()
        val out = ArrayList<Phrase>()
        for (h in heads) {
            val ls = links(h, lm)
            if (ls.isEmpty()) continue
            val hw = ls[0].parts[0]
            if (!allowed(hw, prevLow, prev2)) continue
            val headTerm = FW * VNSuggest.freq(h)
            for (l in ls) {
                if (headTerm + l.score < MIN_TOTAL) continue
                if (!allowed(l.parts[1], hw, prevLow)) continue
                // âm tiết thứ ba bị lọc ⇒ bỏ cả cụm (cắt còn hai có thể thành tên dở: "hồ chí")
                if (l.parts.size == 3 && !allowed(l.parts[2], l.parts[1], hw)) continue
                out.add(Phrase(l.parts, headTerm + l.score))
            }
        }
        // điểm giảm dần, hoà giữ thứ tự sinh; trùng chữ ⇒ giữ bản đầu
        out.sortWith { a, b -> b.score.compareTo(a.score) }
        val seen = HashSet<String>()
        return out.filter { seen.add(it.text) }.take(limit)
    }

    private const val FW = SuggestRank.NEXT_FREQ_WEIGHT / 255.0

    /** Mắt xích của một đầu cụm (không phụ thuộc ngữ cảnh): âm tiết + điểm s (đã cộng thưởng trigram). */
    private class Link(val parts: List<String>, val score: Double)

    /** Cache theo id đầu cụm — gõ tiếp một chữ, pool đổi nhưng đầu cụm lặp lại ⇒ không tra lại vnlm. */
    private const val CACHE = 1024
    private val cache = object : LinkedHashMap<Int, List<Link>>(64, 0.75f, true) {
        override fun removeEldestEntry(e: MutableMap.MutableEntry<Int, List<Link>>?) = size > CACHE
    }
    private var cacheLm: SyllableLM? = null

    /** Test / đo: bỏ cache (đo lượt lạnh). */
    internal fun clearCache() = synchronized(cache) { cache.clear() }

    private fun links(h: Int, lm: SyllableLM): List<Link> {
        synchronized(cache) {
            if (cacheLm !== lm) { cache.clear(); cacheLm = lm }
            cache[h]?.let { return it }
        }
        val ls = computeLinks(h, lm)
        synchronized(cache) { if (cacheLm === lm) cache[h] = ls }
        return ls
    }

    private fun computeLinks(h: Int, lm: SyllableLM): List<Link> {
        val hw = VNSuggest.display(h)
        val top = SuggestRank.topNext(hw, null, NEXT_PER_HEAD, lm) ?: return emptyList()
        var out: ArrayList<Link>? = null
        for (i in 0 until top.n) {
            val s = top.scores[i]
            if (s < MIN_LINK || s - FW * VNSuggest.freq(top.ids[i]) < MIN_PMI) continue
            val nw = VNSuggest.display(top.ids[i])
            val mw = third(hw, nw, lm)
            val parts = if (mw != null) listOf(hw, nw, mw) else listOf(hw, nw)
            if (incompleteName(parts, lm)) continue
            if (out == null) out = ArrayList(2)
            out.add(Link(parts, if (mw != null) s + TRI_BONUS else s))
        }
        return out ?: emptyList()
    }

    /** Âm tiết thứ ba sau (đầu, kế) — chỉ khi dòng trigram cho một ứng viên vượt hẳn; null nếu không. */
    private fun third(hw: String, nw: String, lm: SyllableLM): String? {
        val t = SuggestRank.topNext(nw, hw, 2, lm) ?: return null
        if (!t.trigram || t.n == 0) return null
        val s = t.scores[0]
        val margin = if (t.n > 1) s - t.scores[1] else s
        if (s - FW * VNSuggest.freq(t.ids[0]) < TRI_PMI || s < TRI_LINK || margin < TRI_MARGIN) return null
        val mw = VNSuggest.display(t.ids[0])
        // "viện trưởng viện" (mảnh của chuỗi dài hơn) ⇒ không nối
        return if (mw == hw) null else mw
    }

    /**
     * Cụm dừng giữa tên riêng: có mắt xích chuỗi tên (DisplayCase.chains) mà âm tiết hay theo sau
     * nhất lại nối tiếp chuỗi ("phố hồ chí" — thiếu "minh") ⇒ bỏ. "việt nam" giữ (sau là "cộng").
     */
    private fun incompleteName(parts: List<String>, lm: SyllableLM): Boolean {
        val last = parts.last()
        val cont = DisplayCase.chains[last] ?: return false
        if ((1 until parts.size).none { DisplayCase.chainCapitalizes(parts[it], parts[it - 1]) }) return false
        val t = SuggestRank.topNext(last, parts[parts.size - 2], 1, lm) ?: return false
        return VNSuggest.display(t.ids[0]) in cont
    }

    /**
     * Hoa/thường của cụm khi hiển thị: từng âm tiết qua [resolve] (DisplayCase + hoa/thường đã học,
     * ngữ cảnh là âm tiết trước); có một mắt xích là CHUỖI tên riêng (DisplayCase.chains: hồ → chí,
     * việt → nam) ⇒ hoa đầu mọi âm tiết ("Hồ Chí Minh"). Shift / chữ đã gõ áp SAU (SuggestionCase).
     */
    fun properCase(parts: List<String>, after: String?,
                   resolve: (word: String, after: String?) -> String = { w, a -> DisplayCase.apply(w, a) }): String {
        val chain = (1 until parts.size).any { DisplayCase.chainCapitalizes(parts[it], parts[it - 1]) }
        if (chain) return parts.joinToString(" ") { Cp.capitalizeFirst(it) }
        return parts.indices.joinToString(" ") { i -> resolve(parts[i], if (i == 0) after else parts[i - 1]) }
    }

    /**
     * Ghép cụm vào danh sách ứng viên đơn: ô ứng viên chính ([words]\[0]) giữ nguyên, cụm chiếm
     * ngay các ô sau, ứng viên đơn còn lại dời phải. Cụm trùng (không phân biệt hoa/thường) một
     * ứng viên đơn, hoặc trùng nhau, bị bỏ. Không có ứng viên đơn (gõ đủ "việt") ⇒ cụm đứng đầu.
     */
    fun merge(words: List<String>, phrases: List<String>): List<String> {
        if (phrases.isEmpty()) return words
        val seen = words.mapTo(HashSet()) { it.lowercase() }
        val add = phrases.filter { seen.add(it.lowercase()) }
        if (add.isEmpty()) return words
        return words.take(1) + add + words.drop(1)
    }
}
