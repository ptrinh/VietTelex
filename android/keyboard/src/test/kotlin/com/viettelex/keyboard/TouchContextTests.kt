package com.viettelex.keyboard

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import java.io.File

/**
 * Ngữ cảnh câu cho chọn phím ([TouchContext], [SentenceContext]): vector chung với iOS TouchContextTests, luật
 * không cướp phím, vòng đời, chi phí, hồi quy mô phỏng. TOUCHSIM=1: bảng đầy đủ ([experiment]).
 */
class TouchContextTests {
    @Before fun setUp() = TestAssets.install()
    private val prior by lazy { TelexKeyPrior.fromAsset()!! }
    private val lm by lazy { SyllableLM.shared!! }
    private val g = TouchSim.Geo()

    private fun context(prev2: String?, prev: String) =
        TouchContext().let { if (it.prepare(prev, prev2, lm, prior.trie)) it else null }

    private val rows: List<List<String>> by lazy {
        val f = listOf("../../iOS", "../iOS", "iOS").map { File(it, "KeyboardTests/Fixtures/touch-context.txt") }
            .firstOrNull { it.exists() } ?: error("không thấy touch-context.txt")
        f.readLines().filter { it.isNotEmpty() && !it.startsWith("#") }.map { it.split("\t") }
    }
    private fun opt(s: String) = s.takeIf { it != "-" }

    @Test fun sharedVectors() {
        val cache = HashMap<Pair<String, String>, TouchContext?>()
        var flips = 0
        for (r in rows) {
            val c = cache.getOrPut(r[1] to r[2]) { context(opt(r[1]), r[2]) }
            when (r[0]) {
                "n" -> assertEquals("$r", r[3].toInt(), c?.count ?: 0)
                "p" -> {
                    val got = prior.forRaw(opt(r[3]) ?: "", c)?.invoke(r[4][0])
                    val want = opt(r[5])?.toFloat()
                    if (want == null) assertNull("$r", got) else assertEquals("$r", want, got!!, want * 2e-3f + 1e-7f)
                }
                "pick" -> {
                    val a = g.index[r[4][0] - 'a']; val b = g.index[r[5][0] - 'a']; val t = r[6].toFloat()
                    val p = KPoint(g.center(a).x + (g.center(b).x - g.center(a).x) * t, g.center(a).y + (g.center(b).y - g.center(a).y) * t)
                    fun pick(x: TouchContext?) = prior.forRaw(opt(r[3]) ?: "", x)
                        ?.let { g.keys[TouchTarget.choose(p, g.rects, g.keys, a, it)] } ?: r[4][0]
                    assertEquals("$r", r[7][0], pick(null)); assertEquals("$r", r[8][0], pick(c))
                    if (r[7] != r[8]) flips++
                }
                else -> error("$r")
            }
        }
        assertTrue("vector phải có chỗ ngữ cảnh đổi phím: $flips", flips >= 10)
    }

    /** Cách gõ đọc thẳng từ lexicon = [TelexSpell.variants] trên MỌI âm tiết. */
    @Test fun spellingsMatchVariants() {
        for (id in 0 until VNLexicon2Data.count) {
            val want = HashMap<String, Float>(); val got = HashMap<String, Float>()
            for ((k, s) in TelexSpell.variants(VNSuggest.display(id)).orEmpty()) want.merge(k, s, Float::plus)
            TouchContext.spell(id) { p, s ->
                got.merge(String(CharArray((p ushr 60).toInt()) { 'a' + (p ushr (5 * it) and 31).toInt() }), s, Float::plus)
            }
            assertEquals(VNSuggest.display(id), want.keys, got.keys)
            for ((k, s) in want) assertEquals(k, s, got[k]!!, 1e-5f)
        }
    }

    /** Lõi phím luôn thắng dù ngữ cảnh kéo mạnh cỡ nào: mọi phím, nhiều điểm trong lõi, nhiều ngữ cảnh. */
    @Test fun coreAlwaysWins() {
        for ((p2, p1) in listOf(null to "mùa", null to "cảm", "chúc" to "mừng", "thành" to "phố", null to "của")) {
            val c = context(p2, p1)!!
            for (raw in listOf("", "x", "h", "ng", "tr", "ti")) {
                val f = prior.forRaw(raw, c)!!
                for (i in g.rects.indices) for (fx in listOf(0.26f, 0.5f, 0.74f)) for (fy in listOf(0.26f, 0.5f, 0.74f)) {
                    val r = g.rects[i]
                    val p = KPoint(r.left + (r.right - r.left) * fx, r.top + (r.bottom - r.top) * fy)
                    assertEquals("$p1 $raw ${g.keys[i]}", i, TouchTarget.choose(p, g.rects, g.keys, i, f))
                }
            }
        }
    }

    /** Gõ tới chỗ không từ dự đoán nào khớp ⇒ prior ĐÚNG BẰNG lúc không ngữ cảnh (từ lạ, tên, lóng, tiếng Anh). */
    @Test fun contradictedContextIsExactlyTodaysPrior() {
        val c = context(null, "mùa")!!; var compared = 0
        for (raw in listOf("khum", "hel", "wor", "app", "ngh")) {
            var packed = 0L
            raw.forEachIndexed { i, ch -> packed = packed or ((ch - 'a').toLong() shl (5 * i)) }
            if (c.weight(packed, raw.length) > 0f) continue
            val a = prior.forRaw(raw) ?: continue; val b = prior.forRaw(raw, c)!!
            for (k in 'a'..'z') assertEquals("$raw$k", a(k)!!, b(k)!!, 0f)
            compared++
        }
        assertTrue(compared > 0)
        assertNull("chuỗi ngoài trie ⇒ không biết, có ngữ cảnh cũng vậy", prior.forRaw("qqq", c))
        assertNull("VNI như cũ", prior.forTyping("x", vniMode = true, context = c))
        // Vẫn là phân bố: tổng ≤ 1, không phím nào bị đẩy về 0.
        for (raw in listOf("", "x", "h")) {
            val a = prior.forRaw(raw)!!; val b = prior.forRaw(raw, c)!!
            assertTrue(('a'..'z').sumOf { b(it)!!.toDouble() } <= 1.0001)
            for (k in 'a'..'z') if (a(k)!! > 0f) assertTrue("$raw$k", b(k)!! > 0f)
        }
    }

    // MARK: vòng đời

    private class Bench(model: () -> Pair<SyllableLM, KeyTrie>?) {
        val bg = ArrayDeque<() -> Unit>(); val main = ArrayDeque<() -> Unit>()
        val ctx = SentenceContext({ bg.addLast(it) }, { main.addLast(it) }, model)
        fun step() { bg.removeFirstOrNull()?.invoke(); main.removeFirstOrNull()?.invoke() }
    }
    private fun bench() = Bench { lm to prior.trie }

    @Test fun readyOnlyAfterBackgroundAndOnlyForSameWords() {
        val b = bench()
        b.ctx.update("mùa", null)
        assertNull("chưa soạn xong ⇒ như cũ", b.ctx.current("mùa", null))
        b.bg.removeFirst().invoke()
        assertNull("nền xong nhưng main chưa nhận", b.ctx.current("mùa", null))
        b.main.removeFirst().invoke()
        assertNotNull(b.ctx.current("mùa", null))
        assertNull("từ trước đã khác", b.ctx.current("học", null))
        assertNull("từ trước nữa đã khác", b.ctx.current("mùa", "hai"))
        assertNull("đã xoá ngữ cảnh", b.ctx.current(null, null))
        b.ctx.update("mùa", null)
        assertTrue("cùng từ ⇒ không soạn lại", b.bg.isEmpty())
    }

    @Test fun newerWordWhileBusyWinsAndResetDropsInFlight() {
        val b = bench()
        b.ctx.update("mùa", null); b.ctx.update("học", null); b.ctx.update("cảm", null)
        assertEquals("một lượt nền mỗi lúc", 1, b.bg.size)
        b.step()
        assertNull(b.ctx.current("mùa", null)); assertNull(b.ctx.current("cảm", null))
        b.step()
        assertNotNull(b.ctx.current("cảm", null))
        b.ctx.reset()
        assertNull("ô mới", b.ctx.current("cảm", null))
        b.ctx.update("mùa", null); b.ctx.reset(); b.step()
        assertNull("lượt đang chạy lúc đổi ô bị bỏ", b.ctx.current("mùa", null))
        b.ctx.update("mùa", null); b.step()
        assertNotNull("sau đó dùng lại bình thường", b.ctx.current("mùa", null))
    }

    @Test fun missingModelOrUnknownWordDoesNothing() {
        val b = Bench { null }
        b.ctx.update("mùa", null); b.step()
        assertNull(b.ctx.current("mùa", null))
        val k = bench()
        k.ctx.update("check", "mình"); k.step()
        assertNull("từ tiếng Anh ⇒ không ngữ cảnh", k.ctx.current("check", "mình"))
    }

    // MARK: phiên gõ thật

    private object NoClip : ClipboardSource {
        override var changeCount = 0
        override fun hasText() = false
        override fun readText(): String? = null
    }
    private fun session(settings: KeyboardSettings = KeyboardSettings(), traits: FieldTraits = FieldTraits()) =
        KeyboardSession(UserLangModel(), NoClip) { 1_000L }.also {
            it.startInput(settings, traits)
            it.sentenceContext = SentenceContext({ f -> f() }, { f -> f() }) { lm to prior.trie }
        }
    private fun KeyboardSession.type(p: TextProxy, s: String) {
        for (c in s) handle(if (c == ' ') Key.Space else Key.Letter(c), p)
    }

    @Test fun sessionFollowsWordsAndResets() {
        val s = session(); val p = MockProxy()
        assertNull("đầu ô", s.touchContext)
        s.type(p, "muaf ")
        assertNotNull(s.touchContext)
        s.type(p, "x")
        assertNotNull("đang gõ từ kế vẫn còn", s.touchContext)
        s.type(p, "uaan ")
        assertNotNull(s.touchContext)
        for ((name, end) in listOf<Pair<String, () -> Unit>>(
            "hết câu" to { s.handle(Key.Text("."), p) },
            "xuống dòng" to { s.handle(Key.Newline, p) },
            "dời con trỏ" to { s.handle(Key.MoveCursor(-1), p) },
            "con trỏ đổi từ ngoài" to { s.externalSelectionChange() },
            "xoá ô" to { s.handle(Key.ClearField, p) },
            "ô mới" to { s.startInput(KeyboardSettings(), FieldTraits()) },
        )) {
            s.type(p, "muaf ")
            assertNotNull(name, s.touchContext)
            end()
            assertNull(name, s.touchContext)
        }
    }

    @Test fun noContextInVniEnglishLiteralOrWhenOff() {
        val p = MockProxy()
        session(KeyboardSettings(vniMode = true)).let { it.type(p, "em "); assertNull("VNI", it.touchContext) }
        session(traits = FieldTraits(isSecure = true, passthrough = true)).let {
            it.type(MockProxy(true), "em "); assertNull("nguyên văn", it.touchContext)
        }
        session().let {
            it.type(MockProxy(), "em "); assertNotNull(it.touchContext)
            it.sentenceContext = null
            assertNull("tắt", it.touchContext)
        }
    }

    // MARK: chi phí

    @Test fun costPerTouchAndPerWord() {
        val c = context(null, "của")!!; val raws = arrayOf("", "x", "h", "th", "ng")
        var sink = 0f
        fun batch(x: TouchContext?, n: Int) { for (i in 0 until n) { val f = prior.forRaw(raws[i % raws.size], x)!!; sink += f('u')!! + f('i')!! + f('o')!! } }
        batch(c, 200_000); batch(null, 200_000)
        val mx = java.lang.management.ManagementFactory.getThreadMXBean() as com.sun.management.ThreadMXBean
        val id = Thread.currentThread().id
        fun best(n: Int, f: () -> Unit): Pair<Double, Double> {
            var ns = Long.MAX_VALUE; var by = Long.MAX_VALUE
            repeat(5) { val b0 = mx.getThreadAllocatedBytes(id); val t0 = System.nanoTime(); f()
                ns = minOf(ns, System.nanoTime() - t0); by = minOf(by, mx.getThreadAllocatedBytes(id) - b0) }
            return ns / 1e3 / n to by.toDouble() / n
        }
        val old = best(20_000) { batch(null, 20_000) }; val new = best(20_000) { batch(c, 20_000) }
        val reads = best(20_000) { for (i in 0 until 20_000) sink += c.weight((i % 26).toLong(), 1) }
        val t = TouchContext()
        repeat(3_000) { t.prepare("và", null, lm, prior.trie) }
        val word = best(200) { repeat(200) { t.prepare("và", null, lm, prior.trie) } }
        println("TOUCH-CTX chạm %.3f → %.3f µs, %.0f → %.0f byte; tra bộ đệm %.1f byte; soạn dòng dài nhất %.1f µs ($sink)"
            .format(old.first, new.first, old.second, new.second, reads.second, word.first))
        assertTrue("tra bộ đệm không cấp phát: ${reads.second}", reads.second < 1.0)
        assertTrue("cùng số đối tượng như cũ, chỉ thêm trường: ${old.second} → ${new.second}", new.second <= old.second + 48)
        assertTrue("${new.first}", new.first <= 20.0)
        assertTrue("${word.first}", word.first <= 5_000.0)
    }

    // MARK: mô phỏng

    private fun run(s: List<List<String>>, geo: TouchSim.Geo, pr: TouchSim.Profile, seed: Long, on: Boolean, english: Boolean = false): TouchSim.Stats {
        val buf = TouchContext(); var ok = false
        return TouchSim.run(s, geo, pr, seed, TouchSim.bayes(geo, prior, TouchTarget.DEFAULT) { if (ok) buf else null }, english = english,
            onWord = { p1, p2 -> ok = on && p1 != null && buf.prepare(p1, p2, lm, prior.trie) })
    }

    /** 400 câu TEST: từ sai giảm ≥ 8 % ở người gõ vừa, người gõ cẩn thận không tệ hơn. */
    @Test fun fewerWrongWordsWithContext() {
        val sub = TouchSim.heldout().filterIndexed { i, _ -> i % 2 == 1 }.take(400)
        val a = run(sub, g, TouchSim.PROFILES[1], 3L, false); val b = run(sub, g, TouchSim.PROFILES[1], 3L, true)
        val ca = run(sub, g, TouchSim.PROFILES[0], 3L, false); val cb = run(sub, g, TouchSim.PROFILES[0], 3L, true)
        println("TOUCH-CTX vừa: $a\n          → $b\n  cẩn thận: $ca\n          → $cb")
        assertTrue("$a → $b", b.wordErr <= a.wordErr * 0.92)
        assertTrue("$ca → $cb", cb.wordErr <= ca.wordErr + 2)
        assertTrue("đổi nhầm: $a → $b", b.badOverride <= a.badOverride + 5)
    }

    /** Bảng đầy đủ (điểm chạm GIẢ, không phải người dùng thật): 1.911 câu × 3 seed × 3 người gõ × 2 bàn phím. */
    @Test fun experiment() {
        if (System.getenv("TOUCHSIM") == null) return
        val all = TouchSim.heldout()
        val geos = listOf(g, TouchSim.Geo(41f, 36f, 56f, 46f, "Android 411"))
        for (geo in geos) for (pr in TouchSim.PROFILES.take(3)) for (on in listOf(false, true)) {
            val t = TouchSim.Stats(); for (seed in listOf(11L, 22L, 33L)) t.add(run(all, geo, pr, seed, on))
            println("TOUCH-CTX ${geo.name} | ${pr.name} | ${if (on) "có ngữ cảnh   " else "không ngữ cảnh"} | $t")
        }
    }
}
