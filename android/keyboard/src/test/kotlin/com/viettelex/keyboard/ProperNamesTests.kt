package com.viettelex.keyboard

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import java.io.File
import java.util.Locale

/** "Gợi ý tên riêng" (#191, [ProperNames]) — song sinh iOS ProperNamesTests.swift (cùng ca). */
class ProperNamesTests {
    @Before fun setUp() = TestAssets.install()

    private fun names(typed: String, prev: String? = null, prev2: String? = null) =
        ProperNames.lookup(typed, prev, prev2).map { it.name }

    private fun strong(typed: String, prev: String? = null, prev2: String? = null) =
        ProperNames.lookup(typed, prev, prev2).filter { it.strong }.map { it.name }

    @Test fun examples() {
        // một âm tiết trọn ⇒ YẾU (xếp cuối)
        assertTrue(names("cầu").toString(), "Cầu Giấy" in names("cầu"))
        assertTrue(strong("cầu").isEmpty())
        // ≥ 2 âm tiết ⇒ MẠNH, đứng đầu
        assertEquals("Hồ Chí Minh", strong("chí", "hồ").first())
        assertEquals("Nguyễn Thị Minh Khai", strong("mi", "thị", "nguyễn").first())
        // chữ thường / hoa lộn xộn vẫn ra dạng chuẩn
        assertEquals("Hồ Chí Minh", strong("CHÍ", "Hồ").first())
        assertEquals("Cầu Giấy", strong("giấy", "cầu").first())
        // gõ không dấu cả hai âm tiết: so dạng bỏ dấu
        assertEquals("Hồ Chí Minh", strong("chi", "ho").first())
        // vị trí dấu kiểu mới ("hoà") ≡ kiểu cũ trong dữ liệu ("Hòa")
        assertTrue(names("hoà").toString(), "Hòa Bình" in names("hoà"))
        assertEquals("Hòa Bình", strong("bình", "hoà").first())
        // 1 từ đã chốt + chữ đang gõ dở ⇒ YẾU, giữ ngữ cảnh để thay cả đuôi
        val m = ProperNames.lookup("ch", "hồ", null).single()
        assertEquals("Hồ Chí Minh", m.name); assertFalse(m.strong); assertEquals(listOf("hồ"), m.context)
    }

    @Test fun noFalseMatches() {
        // có dấu thì so cả dấu: "câu" ≠ "cầu"
        assertFalse("Cầu Giấy" in names("câu"))
        // âm tiết đầu gõ không dấu không khớp tên có dấu (tránh "cau", "la", "ha"… ra tên)
        assertFalse("Cầu Giấy" in names("cau"))
        assertTrue(names("ha").isEmpty())
        assertEquals(listOf("An Giang"), names("an"))   // tên không dấu thì gõ không dấu vẫn khớp
        // gõ dở âm tiết đầu (chưa trọn) ⇒ không
        assertTrue(names("cầ").isEmpty())
        // từ trước không thuộc tên
        assertTrue(strong("chí", "ý").isEmpty())
        assertTrue(names("").isEmpty())
    }

    @Test fun placement() {
        assertEquals(listOf("chí", "Hồ Chí Minh", "chỉ"), ProperNames.place(listOf("chí", "chỉ"), listOf("Hồ Chí Minh"), emptyList()))
        // YẾU ở cuối, không đẩy ứng viên thường
        assertEquals(listOf("cầu", "cẩu", "Cầu Giấy"), ProperNames.place(listOf("cầu", "cẩu"), emptyList(), listOf("Cầu Giấy")))
        // trùng (không phân biệt hoa/thường) ⇒ bỏ
        assertEquals(listOf("a", "Cầu Giấy"), ProperNames.place(listOf("a", "Cầu Giấy"), emptyList(), listOf("cầu giấy")))
    }

    /** Tách dấu ≡ Swift (bảng nhỏ — hai bên cùng giá trị). */
    @Test fun syllableKeys() {
        val a = ProperNames.syl("Hòa"); val b = ProperNames.syl("hoà")
        assertEquals(listOf(a.fold, a.base, a.tone), listOf(b.fold, b.base, b.tone))
        assertEquals("dak", ProperNames.syl("Đắk").fold)
        assertEquals("nôi", ProperNames.syl("Nội").base)
        assertEquals(5, ProperNames.syl("Nội").tone)
        assertTrue(ProperNames.syl("an").plain)
        assertFalse(ProperNames.syl("ân").plain)
    }

    /** Dữ liệu: chuỗi nhúng = file nguồn; không trùng; ≥ 2 âm tiết; mỗi âm tiết viết hoa chữ đầu. */
    @Test fun dataSanity() {
        val src = listOf("../..", "..", ".").map { File(it, "Scripts/proper-names.txt") }.first { it.exists() }
        assertEquals("chạy python3 Scripts/gen-proper-names.py", src.readText().trimEnd('\n'), ProperNamesData.TEXT.trim('\n'))
        val all = ProperNames.entries()
        assertTrue(all.size.toString(), all.size >= 300)
        assertEquals(all.size, all.map { it.name.lowercase() }.toSet().size)
        // ngoại lệ chữ thường: chưa có (thêm vào đây kèm lý do nếu cần)
        val lowerOk = emptySet<String>()
        for (e in all) {
            val parts = e.name.split(' ')
            assertTrue(e.name, parts.size >= 2 && parts.all { it.isNotEmpty() })
            for (p in parts) assertTrue(e.name, p in lowerOk || Character.isUpperCase(p.codePointAt(0)))
        }
        assertEquals(setOf("tinh-thanh", "dia-danh", "nhan-vat", "duong-pho"), all.map { it.category }.toSet())
    }

    private fun session(on: Boolean, count: Int = SuggestionCount.AUTO): Pair<KeyboardSession, MockProxy> {
        val s = KeyboardSession(UserLangModel(), null) { 1_000_000L }
        s.startInput(KeyboardSettings(properNameSuggestions = on, suggestionCount = count), FieldTraits())
        return s to MockProxy()
    }

    private fun type(s: KeyboardSession, p: MockProxy, keys: String) {
        for (c in keys) s.handle(if (c == ' ') Key.Space else Key.Letter(c), p)
    }

    private fun words(set: SuggestionSet) = listOfNotNull(set.word, set.word2) + set.moreWords

    /** Qua session: "hồ chí" ⇒ "Hồ Chí Minh" ngay sau ứng viên chính; chạm ⇒ thay cả "hồ chí". */
    @Test fun sessionStrongAndAccept() {
        assertTrue(KeyboardSettings().properNameSuggestions)
        assertFalse(KeyboardSettings.load { if (it == Keys.PROPER_NAME_SUGGESTIONS) false else null }.properNameSuggestions)
        val (s, p) = session(true)
        type(s, p, "hoof chis")
        val set = s.suggestionsNow(p)!!
        assertEquals(words(set).toString(), "Hồ Chí Minh", set.word2)
        s.acceptSuggestion("Hồ Chí Minh", p)
        assertEquals("Hồ Chí Minh ", p.text)
    }

    /** Đuôi trên màn hình lệch (app tự sửa chữ trước) ⇒ không xoá mù: chỉ thay chữ đang gõ bằng phần còn lại. */
    @Test fun sessionAcceptTailMismatch() {
        val (s, p) = session(true)
        type(s, p, "hoof chis")
        s.suggestionsNow(p)
        p.sb.replace(0, 2, "xx")     // "hồ chí" → "xx chí"
        s.acceptSuggestion("Hồ Chí Minh", p)
        assertEquals("xx Chí Minh ", p.text)
    }

    /** "cầu" (5 ô): có "Cầu Giấy", ứng viên chính giữ nguyên như khi tắt. */
    @Test fun sessionWeak() {
        val off = session(false, 5).let { (s, p) -> type(s, p, "caauf"); s.suggestionsNow(p)!! }
        val on = session(true, 5).let { (s, p) -> type(s, p, "caauf"); s.suggestionsNow(p)!! }
        assertTrue(words(on).toString(), "Cầu Giấy" in words(on))
        assertEquals(off.literal, on.literal)
        // không có ứng viên thường nào ("cầu" đã trọn, pool rỗng) thì tên YẾU lấp ô trống; có thì giữ nguyên
        if (off.word != null) assertEquals(off.word, on.word)
        assertEquals(words(off).filter { ' ' !in it }.take(2), words(on).filter { ' ' !in it }.take(2))
    }

    /** Tắt ⇒ không tên nào, dữ liệu tên không nạp. */
    @Test fun switchOffLoadsNothing() {
        ProperNames.unloadForTest()
        val (s, p) = session(false, 5)
        type(s, p, "hoof chis")
        val set = s.suggestionsNow(p)!!
        assertTrue(words(set).toString(), words(set).none { ' ' in it })
        type(s, p, " caauf")
        assertTrue(words(s.suggestionsNow(p)!!).none { ' ' in it })
        assertFalse(ProperNames.isLoaded)
    }

    /** Chi phí (VT_SLOW_TESTS=1): dựng chỉ mục một lần + mỗi phím (gõ từng chữ các câu heldout). */
    @Test fun latency() {
        SlowTests.assume()
        val dir = listOf("../../iOS", "../iOS", "iOS").map { File(it, "KeyboardTests/Fixtures") }.first { it.exists() }
        val words = File(dir, "bigram-heldout.txt").readLines().filter { it.isNotBlank() && !it.startsWith("#") }
            .take(300).flatMap { it.split(' ') }
        // (chữ đang gõ, từ trước, từ trước nữa) cho từng phím
        val cases = ArrayList<Triple<String, String?, String?>>()
        for (i in words.indices) for (k in 1..words[i].length)
            cases += Triple(words[i].substring(0, k), words.getOrNull(i - 1), words.getOrNull(i - 2))
        ProperNames.unloadForTest()
        val t0 = System.nanoTime(); ProperNames.lookup("a", null, null)
        val build = (System.nanoTime() - t0) / 1e6
        var best = Double.MAX_VALUE
        repeat(7) {
            val t = System.nanoTime()
            for (c in cases) ProperNames.lookup(c.first, c.second, c.third)
            best = minOf(best, (System.nanoTime() - t) / 1e3 / cases.size)
        }
        println(String.format(Locale.ROOT, "LAT JVM tên riêng: dựng chỉ mục %.1f ms (lần đầu, gồm nạp lớp), %.2f µs/phím (n=%d)",
            build, best, cases.size))
        assertTrue("$best µs/phím", best < 20)
    }
}
