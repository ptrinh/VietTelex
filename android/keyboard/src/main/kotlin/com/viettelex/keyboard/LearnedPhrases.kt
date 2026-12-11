package com.viettelex.keyboard

/**
 * Cụm TỰ HỌC theo thói quen gõ (#191) — phần "cá nhân" của "Gợi ý cả cụm từ"
 * ([KeyboardSettings.phraseSuggestions], mặc định TẮT; tắt ⇒ không dòng nào ở đây chạy). Đang gõ dở
 * từ đầu đã gợi ý cụm NGƯỜI DÙNG hay gõ liền ("họ" → "học sinh", "cam" → "cảm ơn bạn nhiều").
 * THUẦN, không dữ liệu mới: đọc cặp từ / bộ ba [UserLangModel] đã đếm sẵn (qua [Source]).
 * Song sinh iOS LearnedPhrases.swift — cùng ngưỡng, cùng ca kiểm (LearnedPhrasesTests).
 *
 * Đầu cụm: chữ đang gõ + vài ứng viên đầu pool. Mắt xích đầu (đầu → kế): số lần người dùng gõ cặp
 * đó (đã trừ phần seed, [SeedPairs]) ≥ [MIN_PAIR] và chiếm ≥ [MIN_SHARE] những gì họ gõ sau đầu cụm
 * (thay cho PMI của cụm tĩnh: "có" đi với đủ thứ ⇒ không cặp nào đủ phần). Nối dài tới [MAX_PARTS]
 * âm tiết theo bộ ba (không có seed): ứng viên đứng đầu ≥ [MIN_EXT] lần, ≥ [EXT_SHARE] của dòng bộ
 * ba VÀ ≥ [EXT_KEEP] số lần của mắt xích trước ("cảm ơn" 20 lần mà "cảm ơn bạn" 3 lần ⇒ dừng ở
 * "cảm ơn"). Điểm = số lần gõ cặp đầu.
 */
object LearnedPhrases {
    const val MIN_PAIR = 3
    const val MIN_SHARE = 0.2
    const val MIN_EXT = 2
    const val EXT_SHARE = 0.6
    const val EXT_KEEP = 0.5
    const val MAX_PARTS = 4
    /** Số đầu cụm xét (chữ đang gõ + ứng viên đầu pool) — chạy trên main, giữ nhỏ. */
    const val HEADS = 4
    const val NEXT_PER_HEAD = 2

    class Count(val word: String, val count: Int)

    /** Số đếm cá nhân (chữ thường): sau một từ (đã trừ seed) và sau hai từ. Chỉ mục > 0, gợi ý được. */
    interface Source {
        fun after(head: String): List<Count>
        fun after(prev2: String, prev: String): List<Count>
    }

    /** Đầu cụm: chữ đang gõ rồi các ứng viên đầu [pool] (chữ thường, không trùng), tối đa [HEADS]. */
    fun heads(typed: String, pool: List<String>): List<String> {
        val out = ArrayList<String>(HEADS)
        for (w in listOf(typed) + pool) {
            if (out.size == HEADS) break
            val k = w.lowercase()
            if (k.isNotEmpty() && k !in out) out.add(k)
        }
        return out
    }

    /**
     * Tối đa [limit] cụm (điểm giảm dần) cho các đầu cụm [heads] sau từ [prev] ([prev2] — chỉ để lọc).
     * [allowed] (từ, từ trước, từ trước nữa) = lọc nhạy cảm cho TỪNG âm tiết. limit = 0 ⇒ không tra gì.
     */
    fun build(heads: List<String>, src: Source, limit: Int, prev: String? = null, prev2: String? = null,
              allowed: (word: String, after: String?, prev2: String?) -> Boolean = { _, _, _ -> true }): List<PhraseSuggest.Phrase> {
        if (limit <= 0) return emptyList()
        val prevLow = prev?.lowercase()
        val out = ArrayList<PhraseSuggest.Phrase>()
        for (h in heads) {
            val row = src.after(h)
            if (row.isEmpty() || !allowed(h, prevLow, prev2)) continue
            val total = row.sumOf { it.count }
            var taken = 0
            for (n in ranked(row)) {
                if (taken == NEXT_PER_HEAD || n.count < MIN_PAIR || n.count < MIN_SHARE * total) break
                if (n.word == h || !allowed(n.word, h, prevLow)) continue
                val parts = arrayListOf(h, n.word)
                var link = n.count
                while (parts.size < MAX_PARTS) {
                    val ext = src.after(parts[parts.size - 2], parts[parts.size - 1])
                    val top = ranked(ext).firstOrNull() ?: break
                    if (top.count < MIN_EXT || top.count < EXT_SHARE * ext.sumOf { it.count } || top.count < EXT_KEEP * link) break
                    if (top.word in parts || !allowed(top.word, parts[parts.size - 1], parts[parts.size - 2])) break
                    parts.add(top.word); link = top.count
                }
                out.add(PhraseSuggest.Phrase(parts, n.count.toDouble()))
                taken++
            }
        }
        // điểm giảm dần, hoà giữ thứ tự sinh (sortedByDescending ổn định); trùng chữ ⇒ giữ bản đầu
        val seen = HashSet<String>()
        return out.sortedByDescending { it.score }.filter { seen.add(it.text) }.take(limit)
    }

    /** Số lần giảm dần, hoà theo chữ (ổn định giữa hai nền tảng). */
    private fun ranked(row: List<Count>): List<Count> =
        row.sortedWith(compareByDescending<Count> { it.count }.thenBy { it.word })

    /** Cụm tự học đứng trước cụm tĩnh; trùng chữ ⇒ giữ bản tự học; tổng không quá [limit]. */
    fun combine(learned: List<PhraseSuggest.Phrase>, fixed: List<PhraseSuggest.Phrase>, limit: Int): List<PhraseSuggest.Phrase> {
        if (learned.isEmpty()) return fixed
        val seen = HashSet<String>()
        return (learned + fixed).filter { seen.add(it.text) }.take(limit)
    }
}

/**
 * Số đếm seed của từng cặp từ (assets/seed.tsv) — để tách phần NGƯỜI DÙNG gõ khỏi phần mồi sẵn trong
 * bảng cặp từ của [UserLangModel]. Nạp lười ở lượt nền ([warm], chỉ khi "Gợi ý cả cụm từ" bật);
 * main chỉ đọc [ifLoaded] (chưa nạp ⇒ lượt này chưa có cụm tự học).
 */
object SeedPairs {
    @Volatile private var map: Map<String, Int>? = null

    fun key(a: String, b: String) = a + UserLangModel.SEP + b

    /** Gọi ở luồng nền. Nạp một lần; lỗi đọc asset ⇒ bảng rỗng (không trừ gì). */
    fun warm(load: () -> SeedData.Seed = SeedData::load) {
        if (map != null) return
        val m = HashMap<String, Int>(2048)
        try { for ((a, b, c) in load().bigrams) m[key(a, b)] = c } catch (_: Exception) {}
        map = m
    }

    val ifLoaded: Map<String, Int>? get() = map

    /** Test: đặt / bỏ bảng. */
    internal fun setForTest(m: Map<String, Int>?) { map = m }
}
