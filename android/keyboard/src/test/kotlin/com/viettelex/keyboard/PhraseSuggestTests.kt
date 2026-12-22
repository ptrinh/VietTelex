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

    private fun phrases(typed: String, limit: Int = 3, prev: String? = null, wide: Int = limit,
                        allowed: (String, String?, String?) -> Boolean = sensitive): List<String> =
        PhraseSuggest.build(typed, VNSuggest.matches(typed, 24, typed.lowercase()), prev, limit, allowed = allowed,
            wide = wide).map { it.text }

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
        for (head in listOf("tôi", "là", "không", "có", "của", "và", "được", "họ")) {
            assertTrue(head, PhraseSuggest.build(head, emptyList(), null, 5).isEmpty())
            // gõ trọn âm tiết nhưng không có cụm mạnh ⇒ ô nới rộng không mở
            assertTrue(head, PhraseSuggest.build(head, emptyList(), null, 1, wide = 4).isEmpty())
        }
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
        assertEquals(0, PhraseSuggest.wideLimitFor(1))
        assertEquals(1, PhraseSuggest.wideLimitFor(2))
        assertEquals(2, PhraseSuggest.wideLimitFor(3))
        assertEquals(4, PhraseSuggest.wideLimitFor(5))
    }

    /**
     * Gõ TRỌN âm tiết có nhiều cụm mạnh (#191 tiếp): "hôm" → hôm nay (PMI 6,4) / hôm qua (4,8) lấy mọi
     * ô sau ứng viên chính. "hôm trước" KHÔNG lên: PMI 2,9 < [PhraseSuggest.WIDE_PMI] và chỉ hạng 6 theo
     * P(kế | hôm) (sau nay, qua, đó, sau, ấy) — dữ liệu vnlm.bin, không ép. "hổm nay" (đầu cụm khác chữ
     * gõ) vẫn theo trần thường.
     */
    @Test fun exactSyllableTakesWideSlots() {
        assertEquals(listOf("hôm nay"), phrases("hôm", 1))                    // không nới ⇒ như cũ
        assertEquals(listOf("hôm nay", "hôm qua"), phrases("hôm", 1, wide = 2))
        val four = phrases("hôm", 1, wide = 4)
        assertEquals(four.toString(), listOf("hôm nay", "hôm qua"), four)     // không "hổm nay", không "hôm trước"
        // mắt xích rộng (hạng 4–6, PMI ≥ 3,5): "cảm xúc" (PMI 6,1, hạng 4), "cảm hứng", "cảm nhận" chỉ lên
        // khi gõ trọn "cảm" (top-3 thường: ơn, thấy, giác)
        val cam = phrases("cảm", 1, wide = 4)
        assertEquals(cam.toString(), 4, cam.size)
        assertTrue(cam.toString(), cam.all { it.startsWith("cảm ") })
        assertTrue(cam.toString(), cam.any { it.split(' ')[1] in setOf("xúc", "hứng", "nhận") })
        assertFalse(phrases("cảm", 3).toString(), phrases("cảm", 3).any { it.startsWith("cảm xúc") })
        // lọc nhạy cảm vẫn áp cho mắt xích rộng
        assertFalse(phrases("cảm", 1, wide = 4) { w, _, _ -> w != "xúc" }.any { "xúc" in it.split(' ') })
    }

    /** Gõ TIỀN TỐ / thiếu dấu (không phải âm tiết đúng ý) ⇒ không nới, như cũ. */
    @Test fun prefixKeepsNormalLimit() {
        for (t in listOf("ho", "hô", "vie", "ng", "cam")) assertEquals(t, phrases(t, 1), phrases(t, 1, wide = 4))
        // "cong" là âm tiết nhưng kém tần suất "công" (ứng viên đầu pool) ⇒ không nới
        assertEquals(phrases("cong", 1), phrases("cong", 1, wide = 4))
        // "việt": một cụm mạnh (< EXACT_MIN) ⇒ như cũ
        assertEquals(listOf("việt nam"), phrases("việt", 1, wide = 4))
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

    /**
     * Qua session (ô nguyên văn "hoom" bật mặc định): 4 ô ⇒ [hoom][ứng viên chính][hôm nay][hôm qua]
     * thay ứng viên đơn yếu / từ đệm; tiền tố "ho" ⇒ vẫn một cụm.
     */
    @Test fun sessionExactSyllable() {
        val off = typing(false, "hoom", 4)
        val on = typing(true, "hoom", 4)
        assertEquals(off.literal, on.literal)
        assertEquals(off.word, on.word)                         // ứng viên chính giữ nguyên
        assertEquals(words(on).toString(), listOf("hôm nay", "hôm qua"), words(on).drop(1).map { it.lowercase() })
        // không ô nguyên văn (Gợi ý chữ gõ thô tắt), 3 ô: [hổm][hôm nay][hôm qua] — hết ô cho từ đệm
        val s = KeyboardSession(UserLangModel(), null) { 1_000_000L }
        s.startInput(KeyboardSettings(phraseSuggestions = true, rawKeysSuggestion = false, suggestionCount = 3), FieldTraits())
        val p = MockProxy()
        for (c in "hoom") s.handle(Key.Letter(c), p)
        val bare = s.suggestionsNow(p)!!
        assertEquals(null, bare.literal)
        assertEquals(words(bare).toString(), listOf("hôm nay", "hôm qua"), words(bare).drop(1).map { it.lowercase() })
        assertEquals(1, words(typing(true, "ho", 4)).count { ' ' in it })
    }

    private fun fill(typed: String, limit: Int = 6, prev: String? = null,
                     allowed: (String, String?, String?) -> Boolean = sensitive): List<String> =
        PhraseSuggest.fill(typed, VNSuggest.matches(typed, 24, typed.lowercase()), prev, limit, allowed = allowed).map { it.text }

    /**
     * Ô LẤP (#191 tiếp): cụm bắt đầu bằng CHÍNH chữ gõ, ngưỡng nới (PMI ≥ 3,5, s ≥ 10, 12 âm tiết kế đầu).
     * Số liệu vnlm.bin — = iOS testFillTypedHead.
     */
    @Test fun fillTypedHead() {
        assertEquals(listOf("ảnh hưởng", "ảnh chụp"), fill("ảnh"))                  // "ảnh và" (PMI 2,9) không
        assertEquals(listOf("vài phút", "vài tuần", "vài câu", "vài giây"), fill("vài", 4))
        // thứ tự cụm mạnh giữ nguyên: hôm nay, hôm qua trước; "hôm trước" (PMI 2,9) không
        assertEquals(listOf("hôm nay", "hôm qua", "hôm nọ"), fill("hôm"))
        assertEquals(listOf("quan trọng", "quan tâm", "quan hệ", "quan sát"), fill("quan"))   // không "quan đến"
        // nhiễu: mảnh từ ghép rẽ hai nhánh ("người đàn" → ông / bà) bị loại
        assertTrue(fill("người").toString(), fill("người").isEmpty())
        assertFalse(fill("máy", 12).toString(), fill("máy", 12).any { it == "máy khử" || it == "máy rửa" })
        // liên kết yếu vẫn không có cụm
        for (head in listOf("tôi", "là", "của", "được")) assertTrue(head, fill(head).isEmpty())
        // gõ tiền tố / thiếu dấu ("cong" kém "công"), một chữ, tắt ⇒ không lấp
        assertTrue(fill("cong").isEmpty())
        assertTrue(fill("c").isEmpty())
        assertTrue(fill("ảnh", 0).isEmpty())
        // lọc nhạy cảm áp cho cụm lấp
        assertEquals(listOf("ảnh hưởng"), fill("ảnh") { w, _, _ -> w != "chụp" })
    }

    @Test fun appendFillOnlyTakesEmptySlots() {
        // "Vài" (#191): [Vài triệu][Vài phút] + ô trống ⇒ "Vài tuần" trước từ đệm; trùng (hoa/thường) bỏ
        assertEquals(listOf("Vài triệu", "Vài phút", "Vài tuần"),
            PhraseSuggest.appendFill(listOf("Vài triệu", "Vài phút"), listOf("Vài phút", "Vài tuần", "Vài câu"), 3))
        assertEquals(listOf("a", "b"), PhraseSuggest.appendFill(listOf("a", "b"), listOf("a c"), 2))   // đủ ô
        assertEquals(listOf("a"), PhraseSuggest.appendFill(listOf("a"), emptyList(), 3))
        assertEquals(listOf("x", "a b"), PhraseSuggest.appendFill(listOf("x"), listOf("A B", "a b"), 3).map { it.lowercase() })
    }

    /** Session không ô nguyên văn, emoji tắt, [count] ô: gõ [text]. */
    private fun bare(on: Boolean, text: String, count: Int = 3): List<String> {
        val s = KeyboardSession(UserLangModel(), null) { 1_000_000L }
        s.startInput(KeyboardSettings(phraseSuggestions = on, rawKeysSuggestion = false, emojiSuggest = false,
            suggestionCount = count), FieldTraits())
        val p = MockProxy()
        for (c in text) s.handle(Key.Letter(c), p)
        return words(s.suggestionsNow(p)!!)
    }

    /**
     * Qua session (#191, 3 ô, không ô nguyên văn): "ảnh" / "vài" không còn từ đệm chung chung lẫn vào —
     * ô trống lấp bằng cụm của chính chữ gõ; hết cụm đạt ngưỡng ⇒ vẫn đệm từ hay gõ như cũ; tắt ⇒ như cũ.
     */
    @Test fun sessionFillsBeforeGenericPad() {
        // trước: [Ảnh hưởng][Mua][Không] — giờ ảnh hưởng, ảnh chụp trước; từ đệm (nếu còn ô) chỉ ở cuối
        val anh = bare(true, "anhr")
        assertEquals(anh.toString(), 3, anh.size)
        assertTrue(anh.toString(), anh.take(2).all { it.lowercase().startsWith("ảnh ") })
        assertTrue(anh.toString(), "ảnh chụp" in anh.map { it.lowercase() })
        val vai = bare(true, "vaif")
        assertEquals(vai.toString(), 3, vai.size)
        assertTrue(vai.toString(), vai.all { it.lowercase().startsWith("vài ") })
        // 5 ô: "giới" chỉ có hai, ba cụm đạt ngưỡng (thiệu, hạn) ⇒ ô còn lại vẫn là từ đệm (không dấu cách), đứng sau
        val gioi = bare(true, "gioiws", 5)
        assertEquals(gioi.toString(), 5, gioi.size)
        val cut = gioi.indexOfFirst { ' ' !in it }
        assertTrue(gioi.toString(), cut in 2..3)
        assertTrue(gioi.toString(), gioi.take(cut).all { it.lowercase().startsWith("giới ") })
        assertTrue(gioi.toString(), gioi.drop(cut).none { ' ' in it })
        // nhiễu "người đàn" không lấp
        val nguoi = bare(true, "nguwowif")
        assertTrue(nguoi.toString(), nguoi.none { it.lowercase() == "người đàn" })
        // tắt ⇒ y như cũ: không cụm, đệm từ hay gõ
        for (t in listOf("anhr", "vaif")) assertTrue(t, bare(false, t).none { ' ' in it })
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
