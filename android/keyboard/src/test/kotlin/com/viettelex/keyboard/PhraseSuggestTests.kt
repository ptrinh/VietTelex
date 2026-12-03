package com.viettelex.keyboard

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import java.io.File
import java.util.Locale

/**
 * "Gợi ý cả cụm từ" (#191, [PhraseSuggest]) — song sinh iOS PhraseSuggestTests.swift (cùng ca +
 * fixture phrase-parity.txt).
 */
class PhraseSuggestTests {
    @Before fun setUp() = TestAssets.install()

    private val sensitive: (String, String?, String?) -> Boolean =
        { w, a, p2 -> SensitiveWords.filter(listOf(w), true, after = a, prev2 = p2).isNotEmpty() }

    private fun phrases(typed: String, limit: Int = 3, prev: String? = null,
                        allowed: (String, String?, String?) -> Boolean = sensitive): List<String> =
        PhraseSuggest.build(typed, VNSuggest.matches(typed, 24, typed.lowercase()), prev, limit, allowed = allowed).map { it.text }

    @Test fun examples() {
        assertEquals("công ty", phrases("cong").first())
        assertTrue(phrases("cong").toString(), "công nghệ" in phrases("cong"))
        // "ho": hồ chí minh trong danh sách (hạng 4 — hôm nay / hoàn toàn / hoạt động đứng trước), gõ "hồ" thì đứng đầu
        assertTrue(phrases("ho", 5).toString(), "hồ chí minh" in phrases("ho", 5))
        assertEquals("hồ chí minh", phrases("hồ").first())
        assertEquals("việt nam", phrases("vie").first())
        assertEquals("việt nam", phrases("việt").first())   // gõ đủ âm tiết: chính nó làm đầu cụm
        assertEquals(listOf("xin lỗi", "xin chào"), phrases("xin", 2))
        assertEquals("cảm ơn", phrases("cam").first())
    }

    /** Liên kết yếu (ghép tự do, không phải cụm cố định) ⇒ không có cụm bắt đầu bằng từ đó. */
    @Test fun weakAssociationGivesNoPhrase() {
        for (head in listOf("tôi", "là", "không", "có", "của", "và", "được", "họ"))
            assertTrue(head, PhraseSuggest.build(head, emptyList(), null, 5).isEmpty())
        // "công việc" (PMI 3,2 < 4) không lên dù hay gặp
        assertFalse("công việc" in phrases("cong", 10))
        // một chữ cái quá mơ hồ
        assertTrue(phrases("c").isEmpty())
    }

    @Test fun switchOffOrNoRoomDoesNothing() {
        assertTrue(phrases("cong", limit = 0).isEmpty())
        assertEquals(0, PhraseSuggest.limitFor(1))
        assertEquals(1, PhraseSuggest.limitFor(3))
        assertEquals(1, PhraseSuggest.limitFor(4))
        assertEquals(2, PhraseSuggest.limitFor(5))
    }

    @Test fun sensitiveFiltered() {
        // từ cụm bị lọc ⇒ cụm biến mất
        val noTy = phrases("cong", 5) { w, _, _ -> w != "ty" }
        assertFalse(noTy.toString(), noTy.any { it.split(' ').contains("ty") })
        // âm tiết thứ ba bị lọc ⇒ bỏ cả cụm, không còn tên dở "hồ chí"
        val noMinh = phrases("hồ", 5) { w, _, _ -> w != "minh" }
        assertFalse(noMinh.toString(), noMinh.any { it.startsWith("hồ chí") })
        // lọc thật: không cụm nào chứa từ tục / cặp nhạy cảm
        for (t in listOf("bu", "dit", "dj", "lo", "ch", "ki", "di", "cu", "ca", "th", "da"))
            for (p in phrases(t, 10)) {
                val w = p.split(' ')
                for (i in w.indices) {
                    assertFalse(p, w[i] in SensitiveWords.set)
                    if (i > 0) assertFalse(p, SensitiveWords.isPair(w[i - 1], w[i]))
                }
            }
        // ngữ cảnh: từ trước tạo cặp nhạy cảm với đầu cụm ⇒ bỏ ("chơi" + "gái …")
        assertTrue(phrases("gai", 10, prev = "chơi").none { it.startsWith("gái") })
    }

    @Test fun displayCase() {
        assertEquals("Hồ Chí Minh", PhraseSuggest.properCase(listOf("hồ", "chí", "minh"), null))
        assertEquals("Việt Nam", PhraseSuggest.properCase(listOf("việt", "nam"), null))
        assertEquals("công ty", PhraseSuggest.properCase(listOf("công", "ty"), null))
        // Shift / chữ đã gõ áp sau như mọi gợi ý
        assertEquals("Công ty", SuggestionCase.display("công ty", SuggestionCase.Shift.OFF, "Cong"))
        assertEquals("CÔNG TY", SuggestionCase.display("công ty", SuggestionCase.Shift.OFF, "CONG"))
    }

    @Test fun mergeNeverDuplicates() {
        assertEquals(listOf("công", "công ty", "cộng"), PhraseSuggest.merge(listOf("công", "cộng"), listOf("công ty")))
        // cụm trùng ứng viên đơn (từ điển cá nhân có "Công ty") hoặc trùng nhau ⇒ bỏ
        assertEquals(listOf("công", "Công ty"), PhraseSuggest.merge(listOf("công", "Công ty"), listOf("công ty")))
        assertEquals(listOf("a", "a b", "c"), PhraseSuggest.merge(listOf("a", "c"), listOf("a b", "A B")))
        assertEquals(listOf("việt nam"), PhraseSuggest.merge(emptyList(), listOf("việt nam")))
        assertEquals(listOf("x", "y"), PhraseSuggest.merge(listOf("x", "y"), emptyList()))
    }

    private fun typing(on: Boolean, text: String, count: Int = SuggestionCount.AUTO): SuggestionSet {
        val s = KeyboardSession(UserLangModel(), null) { 1_000_000L }
        s.startInput(KeyboardSettings(phraseSuggestions = on, suggestionCount = count), FieldTraits())
        val p = MockProxy()
        for (c in text) s.handle(if (c == ' ') Key.Space else Key.Letter(c), p)
        return s.suggestionsNow(p)!!
    }

    private fun words(set: SuggestionSet) = listOfNotNull(set.word, set.word2) + set.moreWords

    /** Qua session: tắt ⇒ y như cũ (không ô nào có dấu cách); bật ⇒ ứng viên chính giữ ô 1, cụm ô 2. */
    @Test fun sessionSwitch() {
        assertFalse(KeyboardSettings().phraseSuggestions)
        assertTrue(KeyboardSettings.load { if (it == Keys.PHRASE_SUGGESTIONS) true else null }.phraseSuggestions)
        val off = typing(false, "cong")
        assertTrue(words(off).toString(), words(off).none { ' ' in it })
        val on = typing(true, "cong")
        assertEquals(off.literal, on.literal)
        assertEquals(off.word, on.word)                         // ứng viên chính giữ nguyên
        if (on.emojis.isEmpty()) assertEquals("công ty", on.word2)
        // hoa/thường theo chữ đã gõ
        val cap = typing(true, "Cong")
        if (cap.emojis.isEmpty()) assertEquals("Công ty", cap.word2)
        // 5 ô ⇒ 2 cụm, không trùng nhau / trùng ứng viên đơn
        val five = words(typing(true, "cong", 5))
        assertEquals(five.toString(), five.size, five.map { it.lowercase() }.toSet().size)
        assertEquals(five.toString(), 2, five.count { ' ' in it })
        // gõ đủ âm tiết, không ứng viên đơn nào khác: cụm vẫn lên
        assertTrue(words(typing(true, "vieejt")).toString(), "Việt Nam" in words(typing(true, "vieejt")))
    }

    /** Chạm cụm: chèn cả cụm + dấu cách, học từng âm tiết (từ kế tiếp tính sau "ty"). */
    @Test fun acceptPhrase() {
        val s = KeyboardSession(UserLangModel(), null) { 1_000_000L }
        s.startInput(KeyboardSettings(phraseSuggestions = true), FieldTraits())
        val p = MockProxy()
        for (c in "cong") s.handle(Key.Letter(c), p)
        s.suggestionsNow(p)
        s.acceptSuggestion("công ty", p)
        assertEquals("công ty ", p.text)
        assertTrue(s.suggestionsNow(p)!!.nextWords.isNotEmpty())
    }

    /** Fixture song sinh Swift: top-3 cụm (lọc bật) cho từng tiền tố. */
    @Test fun parityFixture() {
        val dir = listOf("../../iOS", "../iOS", "iOS").map { File(it, "KeyboardTests/Fixtures") }.first { it.exists() }
        val out = File(dir, "phrase-parity.txt")
        val lines = arrayListOf("# phrase-parity v1 — PhraseSuggest.build(typed, pool, null, 3, lọc nhạy cảm bật). " +
            "Sinh bởi android PhraseSuggestTests.parityFixture (VT_WRITE_FIXTURE=1); iOS PhraseSuggestTests khớp từng dòng.")
        for (t in PARITY) lines += "$t\t" + phrases(t).joinToString("|")
        if (System.getenv("VT_WRITE_FIXTURE") != null) out.writeText(lines.joinToString("\n") + "\n")
        assertEquals("chạy VT_WRITE_FIXTURE=1 để sinh lại", out.readLines(), lines)
    }

    /** Bảng chọn ngưỡng (VT_TUNE=1): top-5 cụm + điểm cho các tiền tố mẫu. */
    @Test fun table() {
        if (System.getenv("VT_TUNE") == null) return
        for (t in PARITY) println("$t: " + PhraseSuggest.build(t, VNSuggest.matches(t, 24, t), null, 5)
            .joinToString("  ") { String.format(Locale.ROOT, "%s(%.1f)", it.text, it.score) })
    }

    /**
     * Chi phí mỗi phím khi BẬT: gõ từng chữ các câu heldout (tiền tố ≥ 2 chữ không dấu), đo build()
     * sau VNSuggest.matches — lạnh (cache trống mỗi vòng) và thật (cache giữ suốt lượt gõ).
     */
    @Test fun latency() {
        SlowTests.assume()
        val dir = listOf("../../iOS", "../iOS", "iOS").map { File(it, "KeyboardTests/Fixtures") }.first { it.exists() }
        val prefixes = File(dir, "bigram-heldout.txt").readLines().filter { it.isNotBlank() && !it.startsWith("#") }
            .take(300).flatMap { it.split(' ') }.flatMap { w -> val f = SwipeSuggest.fold(w); (2..f.length).map { f.substring(0, it) } }
        val pools = prefixes.map { VNSuggest.matches(it, 24, it) }
        fun run(clearEach: Boolean): Double {
            var best = Double.MAX_VALUE
            repeat(7) {
                PhraseSuggest.clearCache()
                val t0 = System.nanoTime()
                for (i in prefixes.indices) {
                    if (clearEach) PhraseSuggest.clearCache()
                    PhraseSuggest.build(prefixes[i], pools[i], null, 1)
                }
                best = minOf(best, (System.nanoTime() - t0) / 1e3 / prefixes.size)
            }
            return best
        }
        var pool = Double.MAX_VALUE
        repeat(7) {
            val t0 = System.nanoTime()
            for (t in prefixes) VNSuggest.matches(t, 24, t)
            pool = minOf(pool, (System.nanoTime() - t0) / 1e3 / prefixes.size)
        }
        val cold = run(true); val real = run(false)
        println(String.format(Locale.ROOT, "LAT JVM cụm (n=%d phím): lạnh %.1f µs, có cache %.1f µs | VNSuggest.matches %.1f µs",
            prefixes.size, cold, real, pool))
        assertTrue("cụm có cache $real µs", real < 60)
    }

    companion object {
        val PARITY = listOf("cong", "ho", "hồ", "vie", "việt", "xin", "cam", "toi", "kho", "la", "co", "di", "nguo",
            "thanh", "dien", "ngh", "ban", "chu", "tru", "ha", "sai", "da", "chuc", "tie", "mo", "nh", "vi", "an",
            "ca", "ng", "tr", "th", "kh", "du", "bi", "lo", "cho", "bu", "Cong", "hoo", "em")
    }
}
