package com.viettelex.keyboard

import com.viettelex.telexcore.TelexEngine
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.util.concurrent.CountDownLatch
import kotlin.concurrent.thread

/**
 * [TypingWarmup]: làm nóng engine trên luồng nền KHÔNG được đổi kết quả gõ của engine thật — kể cả khi
 * chạy song song với lúc đang gõ (phím đầu tới trước khi làm nóng xong).
 */
class TypingWarmupTests {
    /** Gõ [raw] + dấu cách như bàn phím: chữ còn lại trên màn hình sau từng từ. */
    private fun type(words: List<String>, contextual: Boolean): List<String> {
        val e = TelexEngine()
        e.liveSpellCheck = true; e.eagerEnglishRestore = true
        e.contextualEnglish = contextual; e.retroactiveEnglish = contextual
        return words.map { w ->
            for (c in w) e.feed(c)
            val shown = e.peekCommitText(true, ' ')
            e.commitBoundary(true, ' ')
            shown + "|" + (e.takeRetroCorrection()?.insert ?: "")
        }
    }

    private val words = TypingWarmup.SAMPLE + listOf("truwowngf", "hocj", "sinh", "vieen", "report", "meeting",
        "anh", "ddang", "lafm", "gif", "ddaay", "status", "ok", "nhes")

    @Test fun typingIsIdenticalWhileWarmupRunsConcurrently() {
        val expected = listOf(false, true).map { type(words, it) }
        val go = CountDownLatch(1)
        val stop = java.util.concurrent.atomic.AtomicBoolean(false)
        var warmRuns = 0
        val warm = thread { go.await(); while (!stop.get()) { TypingWarmup.run(); warmRuns++ } }
        go.countDown()
        try {
            repeat(200) { round ->
                listOf(false, true).forEachIndexed { i, ctx ->
                    assertEquals("vòng $round contextual=$ctx", expected[i], type(words, ctx))
                }
            }
        } finally { stop.set(true); warm.join() }
        assertTrue("làm nóng có chạy song song ($warmRuns)", warmRuns > 0)
    }

    @Test fun sampleTypesRealVietnamese() {
        // Bộ mẫu phải đi qua đường bỏ dấu thật (không phải chuỗi vô nghĩa bị engine bỏ qua).
        val shown = type(listOf("tieesng", "vieejt", "dduwowngf", "windows"), contextual = false).map { it.substringBefore('|') }
        assertEquals(listOf("tiếng", "việt", "đường", "windows"), shown)
    }

    @Test fun runOnceRunsOncePerProcess() {
        val before = TypingWarmup.runs
        val first = TypingWarmup.runOnce()
        val after = TypingWarmup.runs
        assertFalse("lần hai không chạy lại", TypingWarmup.runOnce())
        assertEquals(after, TypingWarmup.runs)
        // Lần đầu trong JVM test này có thể đã do test khác gọi: chỉ đòi tổng không quá một lần qua runOnce.
        assertEquals(if (first) before + 1 else before, after)
    }
    /**
     * SỐ ĐO (JVM, không phải ngưỡng): từ đầu tiên của một process — nạp lớp + dựng bảng hằng của engine —
     * khi CHƯA làm nóng và khi ĐÃ làm nóng, mỗi lần trong một classloader mới (như process mới). In
     * `WARMUP …` ra stdout; chỉ kiểm là chạy được (thời gian dao động theo máy ⇒ không đặt ngưỡng).
     */
    @Test fun measureColdFirstWord() {
        val urls = System.getProperty("java.class.path").split(java.io.File.pathSeparator)
            .map { java.io.File(it).toURI().toURL() }.toTypedArray()
        fun fresh() = java.net.URLClassLoader(urls, ClassLoader.getPlatformClassLoader())
        fun firstWordMs(loader: ClassLoader): Double {
            val t0 = System.nanoTime()
            val cls = loader.loadClass("com.viettelex.telexcore.TelexEngine")
            val feed = cls.getMethod("feed", Char::class.javaPrimitiveType)
            val commit = cls.getMethod("commitBoundary", Boolean::class.javaPrimitiveType, Char::class.javaPrimitiveType)
            val e = cls.getDeclaredConstructor().newInstance()
            for (c in "vieejt") feed.invoke(e, c)
            commit.invoke(e, true, ' ')
            return (System.nanoTime() - t0) / 1e6
        }
        val cold = DoubleArray(5) { fresh().use { firstWordMs(it) } }
        val warmupMs = DoubleArray(5)
        val warmed = DoubleArray(5) { i ->
            fresh().use { l ->
                val w = l.loadClass("com.viettelex.keyboard.TypingWarmup")
                val t0 = System.nanoTime()
                w.getMethod("runOnce").invoke(w.getField("INSTANCE").get(null))
                warmupMs[i] = (System.nanoTime() - t0) / 1e6
                firstWordMs(l)
            }
        }
        fun med(a: DoubleArray) = a.sorted()[a.size / 2]
        println(String.format(java.util.Locale.ROOT,
            "WARMUP first word (fresh classloader, JVM): cold median %.2f ms (min %.2f, max %.2f) | after warm-up median %.2f ms (min %.2f, max %.2f) | warm-up itself median %.2f ms (off main thread)",
            med(cold), cold.min(), cold.max(), med(warmed), warmed.min(), warmed.max(), med(warmupMs)))
        assertTrue(cold.all { it > 0 } && warmed.all { it > 0 })
    }
}
