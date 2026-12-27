package com.viettelex.keyboard

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * #230 "giữ ⌫ xoá chậm": lịch lặp cũ đi 11 → 22 ký tự/s rồi TỤT xuống ~2,8 từ/s (≈ 12 ký tự/s) ở chặng xoá
 * theo từ. Lịch mới ([BackspaceHold]) không bao giờ chậm lại khi giữ tiếp. Cùng bộ ca với iOS
 * BackspaceHoldTests (WordDeleteTests.swift).
 */
class BackspaceHoldTests {
    private val B = BackspaceHold

    /** Giả lập một lần giữ: các nhịp cách nhau INTERVAL_MS, bàn phím đếm wordTick như KeyboardView. */
    private fun simulate(totalMs: Long, wordsAllowed: Boolean = true): List<Int> {
        val out = ArrayList<Int>()
        var wordTick = 0
        var held = B.INTERVAL_MS                     // nhịp đầu: một INTERVAL sau khi bắt đầu lặp
        while (held <= totalMs) {
            out += B.step(held, wordTick, wordsAllowed)
            if (B.inWordStage(held, wordsAllowed)) wordTick++
            held += B.INTERVAL_MS
        }
        return out
    }
    /** Ký tự (quy đổi: một từ = NOMINAL_WORD_CHARS) của một nhịp. */
    private fun chars(step: Int) = if (step == B.WORD) B.NOMINAL_WORD_CHARS else step

    /** Các con số đã chốt. */
    @Test fun constants() {
        assertEquals(400L, B.DELAY_MS)
        assertEquals(90L, B.INTERVAL_MS)
        assertEquals(1_600L, B.DOUBLE_AFTER_MS)
        assertEquals(3_000L, B.WORD_AFTER_MS)
        assertEquals(2, B.WORD_EVERY_TICKS)
        // Một cú bấm dứt khoát không bao giờ lặp: thời gian chờ không dưới 400 ms (mặc định lặp phím của Android).
        assertTrue(B.DELAY_MS >= 400)
    }

    /** Đúng mốc chuyển chặng: mốc thuộc chặng TRƯỚC (so sánh "quá mốc" như lịch cũ). */
    @Test fun exactStageBoundaries() {
        assertEquals(1, B.step(0, 0, true))
        assertEquals(1, B.step(B.DOUBLE_AFTER_MS, 0, true))
        assertEquals(2, B.step(B.DOUBLE_AFTER_MS + 1, 0, true))
        assertEquals(2, B.step(B.WORD_AFTER_MS, 0, true))
        assertFalse(B.inWordStage(B.WORD_AFTER_MS, true))
        assertEquals(B.WORD, B.step(B.WORD_AFTER_MS + 1, 0, true))
        assertTrue(B.inWordStage(B.WORD_AFTER_MS + 1, true))
        // Chặng từ: nhịp đầu xoá ngay, rồi cứ WORD_EVERY_TICKS nhịp một từ.
        assertEquals(listOf(B.WORD, 0, B.WORD, 0, B.WORD), (0..4).map { B.step(5_000, it, true) })
    }

    /** Ô tìm emoji: không bao giờ xoá theo từ — giữ mãi vẫn 2 ký tự/nhịp. */
    @Test fun emojiSearchNeverDeletesByWord() {
        assertEquals(2, B.step(B.WORD_AFTER_MS + 1, 0, false))
        assertEquals(2, B.step(60_000, 7, false))
        assertFalse(B.inWordStage(60_000, false))
        assertTrue(simulate(10_000, wordsAllowed = false).none { it == B.WORD || it == 0 })
    }

    /**
     * Tốc độ xoá không bao giờ giảm khi giữ tiếp, kể cả qua hai mốc chuyển chặng: tốc độ trung bình của mỗi
     * chặng (ký tự/nhịp, một từ quy đổi NOMINAL_WORD_CHARS ký tự, tính trên các chu kỳ trọn vẹn) không thấp
     * hơn chặng trước; và không lúc nào nghỉ lâu hơn một chu kỳ của chặng từ.
     */
    @Test fun rateNeverDecreases() {
        val steps = simulate(8_000)
        // Ba chặng theo thứ tự thời gian: 1 ký tự, 2 ký tự, theo từ (WORD / nghỉ).
        val first = steps.takeWhile { it == 1 }
        val second = steps.drop(first.size).takeWhile { it == 2 }
        val words = steps.drop(first.size + second.size)
        assertTrue(first.isNotEmpty() && second.isNotEmpty() && words.size >= 4 * B.WORD_EVERY_TICKS)
        assertTrue("chặng từ chỉ có xoá từ / nghỉ — không quay lại xoá ký tự", words.all { it == B.WORD || it == 0 })
        assertEquals("chặng từ bắt đầu bằng một từ, không nghỉ trước", B.WORD, words.first())
        val whole = words.take(words.size / B.WORD_EVERY_TICKS * B.WORD_EVERY_TICKS)
        val rates = listOf(first.average(), second.average(), whole.sumOf { chars(it) }.toDouble() / whole.size)
        for (i in 1 until rates.size)
            assertTrue("chặng ${i + 1} (${rates[i]} ký tự/nhịp) chậm hơn chặng $i (${rates[i - 1]})", rates[i] >= rates[i - 1])
        // Không khựng: giữa hai lần xoá không bao giờ quá WORD_EVERY_TICKS − 1 nhịp nghỉ.
        var rest = 0
        for (st in steps) { rest = if (st == 0) rest + 1 else 0; assertTrue(rest < B.WORD_EVERY_TICKS) }
    }

    /** Lịch cũ (4 nhịp một từ) trượt đúng phép thử trên — để chắc phép thử bắt được lỗi được báo. */
    @Test fun oldCadenceWouldFailTheRateCheck() {
        val oldWordsPerSecond = 1000.0 / (B.INTERVAL_MS * 4)
        val doubleCharsPerSecond = 2 * 1000.0 / B.INTERVAL_MS
        assertTrue(oldWordsPerSecond * B.NOMINAL_WORD_CHARS < doubleCharsPerSecond)
        val newWordsPerSecond = 1000.0 / (B.INTERVAL_MS * B.WORD_EVERY_TICKS)
        assertTrue(newWordsPerSecond * B.NOMINAL_WORD_CHARS >= doubleCharsPerSecond)
        assertTrue("chặng từ ~5,6 từ/s (trước ~2,8)", newWordsPerSecond in 5.0..6.5)
        assertTrue(newWordsPerSecond >= 2 * oldWordsPerSecond)
    }

    /** Tổng đã xoá sau các mốc thời gian (từ lúc bắt đầu lặp) — ghim cả lịch. */
    @Test fun totalsOverAHold() {
        fun count(ms: Long) = simulate(ms).let { s -> s.filter { it > 0 }.sum() to s.count { it == B.WORD } }
        assertEquals(17 to 0, count(1_600))          // 17 nhịp × 1 (nhịp ở 1.530 là nhịp cuối ≤ 1.600)
        assertEquals(17 + 16 * 2 to 0, count(3_000)) // nhịp 18…33 × 2
        assertEquals(49 to 6, count(4_000))          // nhịp 34 (3.060) … 44 (3.960): 11 nhịp ⇒ 6 từ
    }
}
