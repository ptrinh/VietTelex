package com.viettelex.keyboard

import java.text.Normalizer

/**
 * "Gợi ý tên riêng" (#191, công tắc [KeyboardSettings.properNameSuggestions], mặc định BẬT): đang gõ dở
 * mà chữ vừa gõ là đầu một tên riêng thì thanh gợi ý đưa luôn tên đó, viết hoa chuẩn — "cầu" → "Cầu
 * Giấy", "hồ chí" → "Hồ Chí Minh". THUẦN; song sinh iOS ProperNames.swift (cùng luật, cùng ca kiểm
 * ProperNamesTests). Dữ liệu: Scripts/proper-names.txt → [ProperNamesData] (sinh bởi
 * Scripts/gen-proper-names.py). Tài liệu: iOS/docs/IOS-SUGGESTIONS.md tầng 7b.
 *
 * So khớp từng âm tiết, không phân biệt hoa/thường và vị trí dấu ("hoà" ≡ "hòa"):
 * - âm tiết gõ CÓ dấu (thanh hay mũ/móc/đ) ⇒ so cả dấu: phần chữ (bỏ dấu thanh) bằng nhau / là tiền tố,
 *   và dấu thanh trùng (gõ dở chưa có dấu thanh thì bỏ qua thanh);
 * - âm tiết gõ KHÔNG dấu ("ho chi") ⇒ so dạng bỏ hết dấu (như pool VNSuggest nhận chữ không dấu) — trừ
 *   khi chỉ có MỘT âm tiết (không từ đã chốt nào thuộc tên): khi đó phải đúng cả dấu ("an" → An Giang,
 *   "cau" không ra Cầu Giấy) để chữ không dấu thường gặp ("la", "ha", "cau") không kéo tên lên.
 *
 * Hạng:
 * - MẠNH ([Match.strong]): ≥ 2 âm tiết trọn vẹn khớp — từ đã chốt trước con trỏ + chữ đang gõ
 *   ("hồ" + "chí" → Hồ Chí Minh), hoặc 2 từ đã chốt + chữ đang gõ dở ("nguyễn thị" + "mi" →
 *   Nguyễn Thị Minh Khai). Đứng ngay sau ứng viên chính (trước cụm của PhraseSuggest). Tối đa [STRONG].
 * - 1 từ đã chốt + chữ đang gõ DỞ: MẠNH khi đã đủ rõ — chỉ MỘT tên khớp tiền tố và đã gõ ≥ [MIN_PREFIX]
 *   chữ ("hồ" + "ch" → Hồ Chí Minh, "cầu" + "giây" → Cầu Giấy: viết hoa ngay, không đợi gõ trọn âm tiết);
 *   nhiều tên cùng khớp ("hà" + "n": Hà Nội / Hà Nam) hoặc mới một chữ ⇒ YẾU.
 * - YẾU: chỉ một âm tiết trọn vẹn ("cầu" → Cầu Giấy) hoặc tiền tố chưa đủ rõ như trên.
 *   Xếp CUỐI danh sách ứng viên — chỉ hiện khi còn ô trống, không đẩy ứng viên thường nào. Tối đa 1.
 * Chạm tên có từ đã chốt ([Match.context]) ⇒ thay cả đuôi "từ đã chốt + chữ đang gõ" (kiểm lại trước khi xoá).
 *
 * Hiệu năng: tắt ⇒ không gọi gì, [ProperNamesData] không nạp. Bật ⇒ lần tra đầu dựng chỉ mục (~1.100
 * tên, một lần, ở luồng nền SuggestJob); mỗi phím = ≤ 3 lần tra HashMap + so vài chuỗi đã tính sẵn.
 */
object ProperNames {
    /** Số tên MẠNH tối đa mỗi lượt. */
    const val STRONG = 2

    /** Chữ đang gõ dở (dạng bỏ dấu) tối thiểu để một tên DUY NHẤT khớp tiền tố thành MẠNH. */
    const val MIN_PREFIX = 2

    /** Một tên khớp: [name] viết hoa chuẩn; [context] = các từ đã chốt trước con trỏ thuộc tên (sẽ bị thay). */
    class Match(val name: String, val context: List<String>, val strong: Boolean)

    /** Một âm tiết đã tính sẵn: dạng bỏ hết dấu, phần chữ (bỏ dấu thanh), dấu thanh (0 = ngang), có dấu không. */
    class Syl(val fold: String, val base: String, val tone: Int) {
        val plain: Boolean get() = fold == base && tone == 0
    }

    internal class Entry(val name: String, val category: String, val syls: Array<Syl>)

    private class Index(val entries: List<Entry>,
                        /** khoá: dạng bỏ dấu của âm tiết đầu. */
                        val byFirst: HashMap<String, ArrayList<Entry>>,
                        /** khoá: dạng bỏ dấu của hai âm tiết đầu (tên ≥ 3 âm tiết). */
                        val byTwo: HashMap<String, ArrayList<Entry>>)

    @Volatile private var index: Index? = null

    /** Đã dựng chỉ mục chưa (test: tắt công tắc ⇒ không nạp). */
    val isLoaded: Boolean get() = index != null

    /** Test: bỏ chỉ mục (kiểm "tắt ⇒ không nạp"). */
    internal fun unloadForTest() { index = null }

    /** Mọi tên theo thứ tự nguồn (test dữ liệu). */
    internal fun entries(): List<Entry> = load().entries

    private fun load(): Index {
        index?.let { return it }
        synchronized(this) {
            index?.let { return it }
            val entries = parse(ProperNamesData.TEXT)
            val first = HashMap<String, ArrayList<Entry>>(entries.size * 2)
            val two = HashMap<String, ArrayList<Entry>>()
            for (e in entries) {
                first.getOrPut(e.syls[0].fold) { ArrayList(2) }.add(e)
                if (e.syls.size >= 3) two.getOrPut(e.syls[0].fold + " " + e.syls[1].fold) { ArrayList(2) }.add(e)
            }
            return Index(entries, first, two).also { index = it }
        }
    }

    /** Đọc văn bản nguồn: "@nhóm" đổi nhóm, "#" chú thích, dòng trống bỏ; còn lại một tên mỗi dòng. */
    internal fun parse(text: String): List<Entry> {
        val out = ArrayList<Entry>(512)
        var cat = ""
        for (line in text.split('\n')) {
            if (line.isEmpty() || line.startsWith("#")) continue
            if (line.startsWith("@")) { cat = line.substring(1); continue }
            val parts = line.split(' ')
            if (parts.size < 2) continue
            out.add(Entry(line, cat, Array(parts.size) { syl(parts[it]) }))
        }
        return out
    }

    /**
     * Tách dấu một âm tiết: NFD, bỏ dấu thanh (huyền/sắc/hỏi/ngã/nặng → 1…5) ⇒ [Syl.base] (dựng lại
     * NFC, chữ thường); bỏ mọi dấu + đ→d ⇒ [Syl.fold].
     */
    fun syl(w: String): Syl {
        val d = Normalizer.normalize(w.lowercase(), Normalizer.Form.NFD)
        val base = StringBuilder(d.length)
        val fold = StringBuilder(d.length)
        var tone = 0
        for (c in d) {
            val t = toneOf(c)
            if (t > 0) { tone = t; continue }
            base.append(c)
            if (Character.getType(c) == Character.NON_SPACING_MARK.toInt()) continue
            fold.append(if (c == 'đ') 'd' else c)
        }
        return Syl(fold.toString(), Normalizer.normalize(base, Normalizer.Form.NFC), tone)
    }

    private fun toneOf(c: Char): Int = when (c) {
        '́' -> 1; '̀' -> 2; '̉' -> 3; '̃' -> 4; '̣' -> 5
        else -> 0
    }

    /** Âm tiết gõ [t] khớp TRỌN âm tiết tên [s]. */
    private fun same(s: Syl, t: Syl): Boolean =
        if (t.plain) s.fold == t.fold else s.base == t.base && s.tone == t.tone

    /** Khớp ĐÚNG cả dấu (kể cả khi gõ không dấu): âm tiết đầu đứng một mình — "cau"/"la" không ra tên có dấu. */
    private fun exact(s: Syl, t: Syl): Boolean = s.base == t.base && s.tone == t.tone

    /** Âm tiết gõ dở [t] là tiền tố âm tiết tên [s] (chưa gõ dấu thanh ⇒ bỏ qua thanh). */
    private fun prefix(s: Syl, t: Syl): Boolean =
        if (t.plain) s.fold.startsWith(t.fold) else s.base.startsWith(t.base) && (t.tone == 0 || s.tone == t.tone)

    /**
     * Tên khớp với chữ đang gõ [typed] sau các từ đã chốt [prev] (ngay trước) và [prev2]: tối đa
     * [STRONG] tên MẠNH (đứng trước) rồi tối đa 1 tên YẾU. Chữ đang gõ rỗng / có dấu cách ⇒ rỗng.
     */
    fun lookup(typed: String, prev: String?, prev2: String?): List<Match> {
        if (typed.isEmpty() || typed.indexOf(' ') >= 0) return emptyList()
        val ix = load()
        val t = syl(typed)
        if (t.fold.isEmpty()) return emptyList()
        val strong = ArrayList<Match>(STRONG)
        var weak: Match? = null
        val p1 = prev?.takeIf { it.isNotEmpty() && it.indexOf(' ') < 0 }?.let { syl(it) }
        val p2 = if (p1 != null) prev2?.takeIf { it.isNotEmpty() && it.indexOf(' ') < 0 }?.let { syl(it) } else null
        fun has(name: String) = strong.any { it.name == name } || weak?.name == name
        // 2 từ đã chốt + chữ đang gõ (dở cũng được): mạnh
        if (p1 != null && p2 != null) {
            ix.byTwo[p2.fold + " " + p1.fold]?.let { list ->
                for (e in list) {
                    if (strong.size >= STRONG) break
                    if (same(e.syls[0], p2) && same(e.syls[1], p1) && prefix(e.syls[2], t) && !has(e.name))
                        strong.add(Match(e.name, listOf(prev2!!, prev!!), true))
                }
            }
        }
        // 1 từ đã chốt + chữ đang gõ: trọn ⇒ mạnh; dở ⇒ mạnh khi chỉ MỘT tên khớp và đã gõ ≥ MIN_PREFIX chữ, không thì yếu
        if (p1 != null) {
            ix.byFirst[p1.fold]?.let { list ->
                var partial: Entry? = null
                var partials = 0
                for (e in list) {
                    if (!same(e.syls[0], p1) || has(e.name)) continue
                    if (same(e.syls[1], t)) {
                        if (strong.size < STRONG) strong.add(Match(e.name, listOf(prev!!), true))
                    } else if (prefix(e.syls[1], t)) {
                        if (partial == null) partial = e
                        partials++
                    }
                }
                partial?.let { e ->
                    if (partials == 1 && t.fold.length >= MIN_PREFIX && strong.size < STRONG)
                        strong.add(Match(e.name, listOf(prev!!), true))
                    else if (weak == null) weak = Match(e.name, listOf(prev!!), false)
                }
            }
        }
        // không ngữ cảnh: chữ đang gõ là trọn âm tiết đầu ⇒ yếu
        if (weak == null && strong.isEmpty()) {
            ix.byFirst[t.fold]?.let { list ->
                for (e in list) if (exact(e.syls[0], t)) { weak = Match(e.name, emptyList(), false); break }
            }
        }
        val w = weak ?: return strong
        return strong + w
    }

    /**
     * Ghép vào danh sách ứng viên đơn [words]: ứng viên chính ([words]\[0]) giữ ô, [front] (tên MẠNH +
     * cụm) ngay sau, ứng viên đơn còn lại, rồi [back] (tên YẾU) ở CUỐI. Trùng (không phân biệt hoa/thường) ⇒ bỏ.
     */
    fun place(words: List<String>, front: List<String>, back: List<String>): List<String> {
        val merged = PhraseSuggest.merge(words, front)
        if (back.isEmpty()) return merged
        val seen = merged.mapTo(HashSet()) { it.lowercase() }
        val add = back.filter { seen.add(it.lowercase()) }
        return if (add.isEmpty()) merged else merged + add
    }
}
