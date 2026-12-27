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
 *
 * **Gõ trọn âm tiết có nhiều cụm mạnh** (#191 tiếp, "hôm" → hôm nay / hôm qua): chữ đang gõ là đúng
 * một âm tiết lexicon, không kém tần suất ứng viên đầu pool (gõ thiếu dấu "cong" — ý là "công" — không
 * tính), và có ≥ [EXACT_MIN] cụm đạt ngưỡng thường bắt đầu bằng chính nó ⇒ cụm được lấy tới [wideLimitFor]
 * ô (mọi ô trừ ứng viên chính). Mắt xích của riêng đầu cụm đó xét rộng hơn: [WIDE_PER_HEAD] đầu của
 * topNext, PMI ≥ [WIDE_PMI] (đầu cụm đã chốt bằng chữ gõ ⇒ nới nhẹ; dưới 3,5 nhiễu mảnh từ ghép "quan đến",
 * "giới thứ", "bình toàn"). Gõ tiền tố / cụm yếu ⇒ y như cũ ([limitFor]).
 *
 * **Ô lấp** (#191 tiếp, [fill]): đang gõ trọn âm tiết mà bar còn ô trống sau ứng viên đơn + cụm mạnh ⇒ lấp
 * bằng cụm bắt đầu bằng CHÍNH chữ gõ, ngưỡng nới nhẹ ("ảnh" → ảnh hưởng, ảnh chụp; "vài" → vài tuần,
 * vài giây) TRƯỚC khi đệm từ hay gõ chung chung. Mắt xích: [FILL_PER_HEAD] đầu của topNext, PMI ≥
 * [FILL_PMI] (= sàn nhiễu [WIDE_PMI]: "quan đến" 2,8, "ảnh và" 2,9 vẫn loại), s ≥ [FILL_LINK] (nới từ
 * [MIN_LINK]); mắt xích ngoài ngưỡng thường mà là mảnh từ ghép rẽ hai nhánh ("người đàn" → ông / bà) ⇒
 * bỏ ([FILL_FORK_LINK]). Chỉ tính ở lượt nền khi pool + cụm chưa đủ ô; cache chung với các mắt xích khác.
 *
 * **Ô TỪ KẾ TIẾP thành cả cụm** (#191 tiếp, [nextParts]): sau dấu cách, ô "mặt" sau "năng lượng" hiện
 * luôn "mặt trời" khi âm tiết kế GẦN NHƯ CHẮC CHẮN trong đúng ngữ cảnh này — một chạm chèn cả cụm. Khác
 * cụm lúc đang gõ: xét THEO từ trước (dòng trigram (từ trước, ô)), vì ô đã là dự đoán theo ngữ cảnh. Chỉ
 * đọc dòng trigram đó ([nextTailId]): γ3 ≤ [NEXT_BACKOFF] (phần lùi về bigram nhỏ — dòng đủ bằng chứng),
 * dòng ≤ [NEXT_MAX_ROW] mục, hạng 1 PMI ≥ [TRI_PMI], s ≥ [TRI_LINK], hơn hạng 2 ≥ [TRI_MARGIN] (cùng
 * ngưỡng "vượt hẳn" của âm tiết thứ ba). Nối thêm MỘT âm tiết nữa theo đúng luật đó ("thành phố" → hồ chí
 * minh). Sai một cụm đắt hơn thiếu một cụm (muốn "mặt đất" phải gõ lại "mặt") ⇒ ngưỡng chọn cho độ chính
 * xác (PhraseSuggestTests.nextTuneDev; số đo ở IOS-SUGGESTIONS.md tầng 7). Thói quen người dùng khác cụm
 * tĩnh ⇒ giữ ô đơn ([nextPersonalOK]).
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
    /** Gõ trọn âm tiết: số cụm đạt ngưỡng thường (đầu = chữ gõ) tối thiểu để cụm lấy hết các ô sau ô chính. */
    const val EXACT_MIN = 2
    /** Gõ trọn âm tiết (đã đủ [EXACT_MIN]): xét [WIDE_PER_HEAD] âm tiết kế đầu, PMI ≥ [WIDE_PMI]. */
    const val WIDE_PER_HEAD = 6
    const val WIDE_PMI = 3.5
    /** Ô lấp ([fill]): xét [FILL_PER_HEAD] âm tiết kế đầu, PMI ≥ [FILL_PMI], s ≥ [FILL_LINK]. */
    const val FILL_PER_HEAD = 12
    const val FILL_PMI = 3.5
    const val FILL_LINK = 10.0
    /**
     * Ô lấp: mắt xích mà hai âm tiết thứ ba hàng đầu đều mạnh tới mức này (và PMI ≥ [TRI_PMI]) là mảnh
     * từ ghép ("người đàn") ⇒ bỏ. Chọn trên 427 đầu cụm tần suất cao: 12,0 còn loại cả "ảnh chụp"
     * (nhánh hai s 12,3), 13,0 lọt "người đàn" (12,7).
     */
    const val FILL_FORK_LINK = 12.5
    /**
     * Ô từ kế tiếp ([nextTailId]): γ3 (nat) tối đa của dòng trigram (từ trước, ô) — phần xác suất lùi về
     * bigram ≤ e^−3 ≈ 5 % (γ = D·số âm tiết kế khác nhau / số lần gặp ngữ cảnh ⇒ dòng một mục cần ≳ 15–20
     * lần gặp: đủ bằng chứng để gọi là "gần như chắc chắn"). Chọn trên tập dev (PhraseSuggestTests.nextTuneDev):
     * −2,0 cho nhiều cụm hơn ~30 % nhưng cụm sai gấp ~6 lần.
     */
    const val NEXT_BACKOFF = -3.0
    /**
     * Ô từ kế tiếp: dòng trigram dài hơn thế này ⇒ không xét — dòng dài không có một âm tiết kế trội hẳn
     * (trên dev: bỏ trần này không thêm được cụm nào), và chặn chi phí mỗi ô ở ≤ 33 mục đọc.
     */
    const val NEXT_MAX_ROW = 32
    /** Ô từ kế tiếp: số âm tiết tối đa của cụm (ô + nối tối đa hai âm tiết). */
    const val NEXT_MAX_PARTS = 3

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
     * Số cụm tối đa khi gõ TRỌN một âm tiết có nhiều cụm mạnh ("hôm"): mọi ô trừ ô ứng viên chính
     * (3 ô ⇒ 2, 5 ô ⇒ 4); không bao giờ ít hơn [limitFor].
     */
    fun wideLimitFor(slots: Int): Int = maxOf(limitFor(slots), slots - 1)

    /**
     * Tối đa [limit] cụm (điểm giảm dần) cho chữ đang gõ [typed] với pool VNSuggest [pool] (đã
     * xếp theo tần suất), sau từ [prev] (và [prev2] — chỉ để lọc). [allowed] (từ, từ trước, từ trước
     * nữa) = lọc nhạy cảm cho TỪNG âm tiết trong cụm theo ngữ cảnh của nó. limit = 0 ⇒ không tra gì.
     * [wide] (> [limit], thường [wideLimitFor]): trần khi [typed] là trọn âm tiết có ≥ [EXACT_MIN] cụm
     * mạnh — xem đầu file; mặc định = [limit] (hành vi cũ).
     */
    fun build(typed: String, pool: List<VNSuggest.Match>, prev: String?, limit: Int,
              prev2: String? = null,
              allowed: (word: String, after: String?, prev2: String?) -> Boolean = { _, _, _ -> true },
              lm: SyllableLM? = SyllableLM.shared, wide: Int = limit): List<Phrase> {
        if (limit <= 0 || lm == null || Cp.count(typed) < MIN_TYPED) return emptyList()
        // đầu cụm: chữ đang gõ (đúng âm tiết) trước, rồi pool; trùng id ⇒ bỏ
        val heads = ArrayList<Int>(HEADS + 1)
        val typedId = VNSuggest.lexiconId(typed)
        if (typedId >= 0) heads.add(typedId)
        for (m in pool) {
            if (heads.size > HEADS) break
            if (m.id >= 0 && m.id !in heads) heads.add(m.id)
        }
        val prevLow = prev?.lowercase()
        val out = ArrayList<Phrase>()
        var exact = false
        for (h in heads) {
            val n = emit(h, links(h, lm), prevLow, prev2, allowed, out)
            // gõ trọn âm tiết (không kém tần suất ứng viên đầu pool — pool xếp tần suất giảm dần) có
            // ≥ EXACT_MIN cụm mạnh ⇒ thêm mắt xích rộng của riêng nó, trần thành [wide]
            if (h == typedId && wide > limit && n >= EXACT_MIN &&
                (pool.isEmpty() || VNSuggest.freq(h) >= pool[0].freq)) {
                exact = true
                emit(h, links(h + WIDE_KEY, lm), prevLow, prev2, allowed, out)
            }
        }
        // điểm giảm dần, hoà giữ thứ tự sinh; trùng chữ ⇒ giữ bản đầu. Ô nới rộng ([wide]) chỉ cho cụm
        // bắt đầu bằng chữ đang gõ ("hổm nay" khi gõ "hôm" vẫn theo [limit]).
        out.sortWith { a, b -> b.score.compareTo(a.score) }
        val tw = if (exact) VNSuggest.display(typedId) else null
        val seen = HashSet<String>()
        val res = ArrayList<Phrase>()
        for (p in out) {
            if (res.size >= maxOf(limit, if (exact) wide else 0)) break
            if (res.size >= (if (p.parts[0] == tw) wide else limit)) continue
            if (seen.add(p.text)) res.add(p)
        }
        return res
    }

    /**
     * Ô LẤP (#191 tiếp): tối đa [limit] cụm (điểm giảm dần) bắt đầu bằng CHÍNH chữ gõ [typed] theo ngưỡng
     * nới ([FILL_PMI] / [FILL_LINK] / [FILL_PER_HEAD]) — để lấp ô còn trống SAU ứng viên đơn + cụm mạnh,
     * trước từ đệm chung chung ([appendFill]). Chỉ khi [typed] là đúng một âm tiết lexicon không kém tần
     * suất ứng viên đầu pool (như ô nới rộng của [build]); lọc nhạy cảm [allowed] y như [build].
     */
    fun fill(typed: String, pool: List<VNSuggest.Match>, prev: String?, limit: Int,
             prev2: String? = null,
             allowed: (word: String, after: String?, prev2: String?) -> Boolean = { _, _, _ -> true },
             lm: SyllableLM? = SyllableLM.shared): List<Phrase> {
        if (limit <= 0 || lm == null || Cp.count(typed) < MIN_TYPED) return emptyList()
        val h = VNSuggest.lexiconId(typed)
        if (h < 0 || (pool.isNotEmpty() && VNSuggest.freq(h) < pool[0].freq)) return emptyList()
        val out = ArrayList<Phrase>()
        emit(h, links(h + FILL_KEY, lm), prev?.lowercase(), prev2, allowed, out)
        // điểm giảm dần, hoà giữ thứ tự sinh (sortWith ổn định)
        out.sortWith { a, b -> b.score.compareTo(a.score) }
        val seen = HashSet<String>()
        val res = ArrayList<Phrase>()
        for (p in out) {
            if (res.size >= limit) break
            if (seen.add(p.text)) res.add(p)
        }
        return res
    }

    /**
     * Lấp [base] (ô đã có: ứng viên đơn + cụm) tới [need] bằng cụm lấp [fill] (đã hoa/thường hiển thị),
     * bỏ cụm trùng (không phân biệt hoa/thường) ô đã có; đủ ô ⇒ trả [base] nguyên vẹn.
     */
    fun appendFill(base: List<String>, fill: List<String>, need: Int): List<String> {
        if (base.size >= need || fill.isEmpty()) return base
        val seen = base.mapTo(HashSet()) { it.lowercase() }
        val out = ArrayList(base)
        for (f in fill) {
            if (out.size >= need) break
            if (seen.add(f.lowercase())) out.add(f)
        }
        return out
    }

    // ---- Ô TỪ KẾ TIẾP thành cả cụm (#191 tiếp) ----

    /** Ngưỡng của [nextTailId] / [nextParts] — mặc định là bản phát hành; giá trị khác chỉ để đo (nextTuneDev). */
    class NextRule(@JvmField val backoff: Double = NEXT_BACKOFF, @JvmField val pmi: Double = TRI_PMI,
                   @JvmField val link: Double = TRI_LINK, @JvmField val margin: Double = TRI_MARGIN,
                   @JvmField val maxRow: Int = NEXT_MAX_ROW, @JvmField val maxParts: Int = NEXT_MAX_PARTS)

    val NEXT_RULE = NextRule()

    /**
     * id âm tiết GẦN NHƯ CHẮC CHẮN theo sau ([prevId], [headId]) — -1 nếu không có. Chỉ đọc dòng trigram
     * (prev, head), dừng ngay khi dòng dài quá [NEXT_MAX_ROW]; không quét dòng bigram nào, không cache.
     * Điểm s = PMI + 10·freq/255 như [SuggestRank.topNext]; hoà điểm ⇒ id nhỏ hơn (thứ tự dòng).
     */
    fun nextTailId(prevId: Int, headId: Int, lm: SyllableLM, r: NextRule = NEXT_RULE): Int {
        val ctx = lm.context(prevId, headId) ?: return -1
        if (!ctx.hasTrigram || ctx.backoff > r.backoff) return -1
        var best = -1; var pmi1 = 0f; var k = 0
        var s1 = Double.NEGATIVE_INFINITY; var s2 = Double.NEGATIVE_INFINITY
        ctx.forEachTrigram { id, pmi ->
            if (++k > r.maxRow) return -1
            val s = pmi + FW * VNSuggest.freq(id)
            if (s > s1) { s2 = s1; s1 = s; best = id; pmi1 = pmi } else if (s > s2) s2 = s
        }
        if (best < 0 || pmi1 < r.pmi || s1 < r.link) return -1
        // dòng một mục ⇒ không có hạng 2 (lề = s1, như [third])
        if (k > 1 && s1 - s2 < r.margin) return -1
        return best
    }

    /**
     * Cụm cho ô từ kế tiếp [head] (chữ đang hiện ở ô) sau từ [prev]: [head thường, x] hoặc [head, x, y] —
     * null ⇒ ô giữ nguyên một từ. x = [nextTailId] (prev, head); y = [nextTailId] (head, x) (nối một lần,
     * tối đa [NEXT_MAX_PARTS] âm tiết). Bỏ khi âm tiết lặp ("viện trưởng viện"), khi [allowed] (từ, từ
     * trước, từ trước nữa — lọc nhạy cảm) chặn MỘT âm tiết nối (cắt bớt có thể thành tên dở), khi sau ba âm
     * tiết vẫn còn nối chắc chắn (mảnh của cụm dài hơn), hay cụm dừng giữa tên riêng ([incompleteName]).
     * [head] / [prev] không phải âm tiết lexicon (tiếng Anh, từ lạ) ⇒ null.
     */
    fun nextParts(head: String, prev: String,
                  allowed: (word: String, after: String?, prev2: String?) -> Boolean = { _, _, _ -> true },
                  lm: SyllableLM? = SyllableLM.shared, r: NextRule = NEXT_RULE): List<String>? {
        if (lm == null) return null
        val pid = VNSuggest.lexiconId(prev); if (pid < 0) return null
        val hid = VNSuggest.lexiconId(head); if (hid < 0) return null
        val x = nextTailId(pid, hid, lm, r)
        if (x < 0 || x == hid || x == pid) return null
        val hw = head.lowercase(); val xw = VNSuggest.display(x)
        if (!allowed(xw, hw, prev.lowercase())) return null
        var parts = listOf(hw, xw)
        val y = if (r.maxParts > 2) nextTailId(hid, x, lm, r) else -1
        if (y >= 0 && y != hid && y != x) {
            val yw = VNSuggest.display(y)
            if (!allowed(yw, xw, hw)) return null
            // sau ba âm tiết vẫn còn nối chắc chắn ⇒ đang cắt giữa cụm dài hơn ("đặc mệnh toàn" quyền)
            if (nextTailId(x, y, lm, r) >= 0) return null
            parts = listOf(hw, xw, yw)
        }
        return if (incompleteName(parts, lm)) null else parts
    }

    /**
     * Thói quen người dùng có để yên cụm tĩnh [parts] của ô từ kế tiếp sau [prev] không. Từng mắt xích
     * (a, b → c): xem những gì NGƯỜI DÙNG đã gõ sau (a, b) (bộ ba; chưa có thì sau b — cặp từ đã trừ seed,
     * [LearnedPhrases.Source]); có từ khác được gõ NHIỀU hơn c ⇒ false (giữ ô đơn — không đè thói quen
     * bằng cụm tĩnh). Chưa gõ gì sau đó, hoặc c đứng đầu / ngang đầu ⇒ true.
     */
    fun nextPersonalOK(parts: List<String>, prev: String, src: LearnedPhrases.Source): Boolean {
        var a = prev.lowercase()
        for (i in 1 until parts.size) {
            val b = parts[i - 1]; val c = parts[i]
            var row = src.after(a, b)
            if (row.isEmpty()) row = src.after(b)
            var own = 0; var other = 0
            for (n in row) if (n.word == c) own = n.count else if (n.count > other) other = n.count
            if (other > own) return false
            a = b
        }
        return true
    }

    /** Thêm cụm của đầu cụm [h] (mắt xích [ls]) qua ngưỡng tổng + lọc nhạy cảm; trả số cụm đã thêm. */
    private fun emit(h: Int, ls: List<Link>, prevLow: String?, prev2: String?,
                     allowed: (String, String?, String?) -> Boolean, out: MutableList<Phrase>): Int {
        if (ls.isEmpty()) return 0
        val hw = ls[0].parts[0]
        if (!allowed(hw, prevLow, prev2)) return 0
        val headTerm = FW * VNSuggest.freq(h)
        var n = 0
        for (l in ls) {
            if (headTerm + l.score < MIN_TOTAL) continue
            if (!allowed(l.parts[1], hw, prevLow)) continue
            // âm tiết thứ ba bị lọc ⇒ bỏ cả cụm (cắt còn hai có thể thành tên dở: "hồ chí")
            if (l.parts.size == 3 && !allowed(l.parts[2], l.parts[1], hw)) continue
            out.add(Phrase(l.parts, headTerm + l.score)); n++
        }
        return n
    }

    private const val FW = SuggestRank.NEXT_FREQ_WEIGHT / 255.0

    /** Mắt xích của một đầu cụm (không phụ thuộc ngữ cảnh): âm tiết + điểm s (đã cộng thưởng trigram). */
    private class Link(val parts: List<String>, val score: Double)

    /** Khoá cache mắt xích RỘNG của đầu cụm h = h + WIDE_KEY (id lexicon < 2^24); mắt xích LẤP = h + FILL_KEY. */
    private const val WIDE_KEY = 1 shl 24
    private const val FILL_KEY = 2 shl 24

    /**
     * Cache theo id đầu cụm — gõ tiếp một chữ, pool đổi nhưng đầu cụm lặp lại ⇒ không tra lại vnlm.
     * Khoá ≥ WIDE_KEY = mắt xích rộng (chỉ tính khi gõ trọn âm tiết có nhiều cụm mạnh); ≥ FILL_KEY = mắt
     * xích lấp (chỉ tính khi bar còn ô trống).
     */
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
        val ls = when {
            h >= FILL_KEY -> computeLinks(h - FILL_KEY, lm, FILL_PER_HEAD, FILL_PMI, FILL_LINK, fill = true)
            h >= WIDE_KEY -> computeLinks(h - WIDE_KEY, lm, WIDE_PER_HEAD, WIDE_PMI)
            else -> computeLinks(h, lm, NEXT_PER_HEAD, MIN_PMI)
        }
        synchronized(cache) { if (cacheLm === lm) cache[h] = ls }
        return ls
    }

    /**
     * [per] âm tiết kế đầu của topNext, giữ khi PMI ≥ [minPmi] và s ≥ [minLink]. [fill] (mắt xích lấp):
     * mắt xích không đạt ngưỡng thường mà là mảnh mở đầu của ≥ 2 cụm ba âm tiết mạnh ([fork]) ⇒ bỏ.
     */
    private fun computeLinks(h: Int, lm: SyllableLM, per: Int, minPmi: Double,
                             minLink: Double = MIN_LINK, fill: Boolean = false): List<Link> {
        val hw = VNSuggest.display(h)
        val top = SuggestRank.topNext(hw, null, per, lm) ?: return emptyList()
        var out: ArrayList<Link>? = null
        for (i in 0 until top.n) {
            val s = top.scores[i]
            val pmi = s - FW * VNSuggest.freq(top.ids[i])
            if (s < minLink || pmi < minPmi) continue
            val nw = VNSuggest.display(top.ids[i])
            val t = SuggestRank.topNext(nw, hw, 2, lm)
            val mw = third(hw, t)
            if (fill && mw == null && !(i < NEXT_PER_HEAD && pmi >= MIN_PMI && s >= MIN_LINK) && fork(t)) continue
            val parts = if (mw != null) listOf(hw, nw, mw) else listOf(hw, nw)
            if (incompleteName(parts, lm)) continue
            if (out == null) out = ArrayList(2)
            out.add(Link(parts, if (mw != null) s + TRI_BONUS else s))
        }
        return out ?: emptyList()
    }

    /**
     * Âm tiết thứ ba sau (đầu [hw], kế) — [t] = topNext(kế, đầu, 2); chỉ khi dòng trigram cho một ứng viên
     * vượt hẳn; null nếu không.
     */
    private fun third(hw: String, t: SuggestRank.Top?): String? {
        if (t == null || !t.trigram || t.n == 0) return null
        val s = t.scores[0]
        val margin = if (t.n > 1) s - t.scores[1] else s
        if (s - FW * VNSuggest.freq(t.ids[0]) < TRI_PMI || s < TRI_LINK || margin < TRI_MARGIN) return null
        val mw = VNSuggest.display(t.ids[0])
        // "viện trưởng viện" (mảnh của chuỗi dài hơn) ⇒ không nối
        return if (mw == hw) null else mw
    }

    /**
     * (đầu, kế) là MẢNH của từ ghép dài hơn rẽ hai nhánh ("người đàn" → ông / bà, "máy khử" → độc / trùng):
     * dòng trigram có hai ứng viên đầu đều mạnh (PMI ≥ [TRI_PMI], s ≥ [FILL_FORK_LINK]) — [third] không chọn
     * được nhánh nào. [t] = topNext(kế, đầu, 2).
     */
    private fun fork(t: SuggestRank.Top?): Boolean {
        if (t == null || !t.trigram || t.n < 2) return false
        for (j in 0 until 2)
            if (t.scores[j] < FILL_FORK_LINK || t.scores[j] - FW * VNSuggest.freq(t.ids[j]) < TRI_PMI) return false
        return true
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
