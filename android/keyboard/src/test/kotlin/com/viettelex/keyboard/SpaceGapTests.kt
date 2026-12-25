package com.viettelex.keyboard

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import java.io.File
import java.util.Random

/**
 * Khe giữa hàng chữ cuối và phím cách ([SpaceGap]): vector chung với iOS SpaceGapTests, hồi quy mô phỏng,
 * độ trễ + cấp phát. TOUCHSIM=1: bảng đầy đủ ([experiment]).
 */
class SpaceGapTests {
    @Before fun setUp() = TestAssets.install()
    private val prior by lazy { TelexKeyPrior.fromLexicon() }
    private val all by lazy { TouchSim.heldout() }

    private data class Row(val mode: SpaceGap.Mode, val raw: String, val key: Char, val space: Boolean)

    private val rows: List<Row> by lazy {
        val f = listOf("../../iOS", "../iOS", "iOS").map { File(it, "KeyboardTests/Fixtures/space-gap.txt") }
            .firstOrNull { it.exists() } ?: error("không thấy space-gap.txt")
        f.readLines().filter { it.isNotEmpty() && !it.startsWith("#") }.map {
            val p = it.split("\t")
            Row(SpaceGap.Mode.valueOf(p[0].uppercase()), p[1], p[2][0], p[3] == "space")
        }
    }

    @Test fun sharedVectors() {
        assertTrue("${rows.size}", rows.size >= 60)
        assertTrue(SpaceGap.Mode.entries.all { m -> rows.any { it.mode == m && it.space } && rows.any { it.mode == m && !it.space } })
        for (r in rows) assertEquals("$r", r.space, SpaceGap.endsWord(r.raw, r.key, r.mode, prior.trie))
    }

    /** Telex: x, z (và mọi phím dấu) không bao giờ thành dấu cách, dù từ đã trọn. */
    @Test fun telexMarkKeysAlwaysLetters() {
        for (w in listOf("anh", "em", "khoong", "nhaf", "ddi", "the")) for (k in "sfrxjzwXZ")
            assertFalse("$w + $k", SpaceGap.endsWord(w, k, SpaceGap.Mode.TELEX, prior.trie))
    }

    /** Cắt giữa MỌI từ của câu giữ lại, phím kế là phím đúng ⇒ không bao giờ thành dấu cách. */
    @Test fun neverCutsARealWord() {
        var n = 0
        for (s in all.flatten().toSet()) {
            val forms = TouchSim.validVariants(s).map { it.first to SpaceGap.Mode.TELEX } +
                listOfNotNull(TouchSim.vniKeys(s)?.let { it to SpaceGap.Mode.VNI })
            for ((w, mode) in forms) for (i in 1 until w.length) {
                n++
                assertFalse("$mode ${w.take(i)} + ${w[i]}", SpaceGap.endsWord(w.take(i), w[i], mode, prior.trie))
            }
        }
        assertTrue("$n", n > 5_000)
    }

    @Test fun gapGeometry() {
        fun c(x: Float, y: Float, bottom: Float = 100f, top: Float = 110f) = SpaceGap.contains(x, y, bottom, 50f, top, 150f)
        assertFalse("trong khung chữ", c(100f, 99.9f))
        assertTrue(c(100f, 100f)); assertTrue(c(100f, 109.9f))
        assertFalse("phím cách", c(100f, 110f))
        assertFalse("ngoài bề ngang", c(49f, 105f)); assertFalse(c(150f, 105f))
        for (y in 90..120) assertFalse("hai hàng sát nhau ⇒ không có luật", c(100f, y.toFloat(), 105f, 105f))
    }

    /** 400 câu: mất dấu cách giảm rõ khi khe đủ rộng, dấu cách thừa trong từ gần như không có, sai chữ không tăng. */
    @Test fun fewerMissedSpacesNoFalseOnes() {
        val sub = all.filterIndexed { i, _ -> i % 2 == 1 }.take(400)
        for (g in TouchSim.GAP_GEOS) for (vni in listOf(false, true)) {
            val a = TouchSim.runGap(sub, g, TouchSim.PROFILES[1], 0.45f, 3L, prior, rule = false, vni = vni)
            val b = TouchSim.runGap(sub, g, TouchSim.PROFILES[1], 0.45f, 3L, prior, rule = true, vni = vni)
            println("SPACE-GAP ${g.name} ${if (vni) "VNI" else "Telex"}: $a → $b")
            // Khe 7: phím cách đã nở 5.5 lên trên, chỉ còn 1.5 để luật dùng ⇒ lợi ít.
            assertTrue("$g mất cách: $a → $b", b.missed <= a.missed * (if (g.gap > 8) 0.65 else 0.95))
            assertTrue("cách thừa: $a → $b", (b.falseSpaces - a.falseSpaces) * 10_000 <= b.letters)
            assertTrue("sai chữ: $a → $b", (b.letterErr - a.letterErr) * 10_000 <= b.letters)
        }
    }

    /** Chi phí cú chạm TRONG KHE: không cấp phát, ≤ 20 µs (JVM, lô nhanh nhất). Ngoài khe: không gọi tới. */
    @Test fun costPerGapTouch() {
        val t = prior.trie; val rs = rows.toTypedArray()
        var hits = 0
        fun batch(n: Int) { for (i in 0 until n) { val r = rs[i % rs.size]; if (SpaceGap.endsWord(r.raw, r.key, r.mode, t)) hits++ } }
        batch(200_000)
        val mx = java.lang.management.ManagementFactory.getThreadMXBean() as com.sun.management.ThreadMXBean
        val id = Thread.currentThread().id
        var ns = Long.MAX_VALUE; var bytes = Long.MAX_VALUE
        repeat(5) {
            val b0 = mx.getThreadAllocatedBytes(id); val t0 = System.nanoTime()
            batch(20_000)
            ns = minOf(ns, System.nanoTime() - t0); bytes = minOf(bytes, mx.getThreadAllocatedBytes(id) - b0)
        }
        println("SPACE-GAP chi phí %.3f µs/chạm trong khe, %d byte / 20000 lượt (%d)".format(ns / 20_000 / 1e3, bytes, hits))
        assertTrue("$bytes byte / 20000 lượt", bytes < 20_000)
        assertTrue("$ns", ns / 20_000 <= 20_000)
    }

    /** Bảng đầy đủ: 1.911 câu × 2 seed × 3 bàn phím × 3 người gõ × 3 mức nhắm cao; và từ tiếng Anh. */
    @Test fun experiment() {
        if (System.getenv("TOUCHSIM") == null) return
        val en = TouchSim.englishWords(20_000, Random(5))
        for (g in TouchSim.GAP_GEOS) for (pr in TouchSim.PROFILES.take(3)) {
            for (vni in listOf(false, true)) for (up in listOf(0f, 0.25f, 0.45f)) for (rule in listOf(false, true))
                println("SPACE-GAP ${g.name} | ${pr.name} | ${if (vni) "VNI  " else "Telex"} | cao $up | ${if (rule) "sau  " else "trước"} | " +
                    sum(all, g, pr, up, rule, vni))
            for (rule in listOf(false, true)) println("SPACE-GAP ${g.name} | ${pr.name} | Tiếng Anh | cao 0.25 | $rule | " +
                sum(en, g, pr, 0.25f, rule, vni = false, english = true))
        }
    }

    private fun sum(s: List<List<String>>, g: TouchSim.GapGeo, pr: TouchSim.Profile, up: Float, rule: Boolean, vni: Boolean, english: Boolean = false) =
        TouchSim.GapStats().also { t ->
            for (seed in listOf(1L, 2L)) TouchSim.runGap(s, g, pr, up, seed, prior, rule, vni, english).let {
                t.spaces += it.spaces; t.missed += it.missed; t.letters += it.letters; t.letterErr += it.letterErr; t.falseSpaces += it.falseSpaces }
        }
}
