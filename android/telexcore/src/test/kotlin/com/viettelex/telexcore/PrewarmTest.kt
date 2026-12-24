package com.viettelex.telexcore

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * `TelexEngine.prewarm()` chỉ được dựng sẵn bảng tra: không đụng trạng thái engine, không đổi
 * kết quả gõ. Mọi cấu hình cờ: engine có gọi prewarm (trước khi gõ, GIỮA từ, giữa các từ) phải
 * ra đúng chuỗi hành động của engine không gọi. (Twin của TelexCore PrewarmTests.)
 */
class PrewarmTest {
    private val words = listOf(
        "tieengs", "vieejt", "dduowcj", "nguwowif", "his", "the", "google", "pass", "office",
        "hoongggg", "PhuwowngTH", "NAS", "was", "been", "wow", "toans", "quaan", "aaa", "w",
    )

    private fun engine(bits: Int) = TelexEngine().apply {
        teencode = bits and 1 != 0
        contextualEnglish = bits and 2 != 0
        retroactiveEnglish = bits and 4 != 0
        englishWordRestore = bits and 8 != 0
        liveSpellCheck = bits and 16 != 0
        freeMarking = bits and 32 != 0
    }

    @Test fun prewarmNeverChangesTypingOutput() {
        for (bits in 0 until 64) {
            val plain = engine(bits)
            val warmed = engine(bits)
            assertTrue(warmed.prewarm() >= 3)                      // trước phím đầu
            for (w in words) {
                for ((i, ch) in w.withIndex()) {
                    assertEquals("$w phím $i", plain.feed(ch), warmed.feed(ch))
                    if (i == w.length / 2) warmed.prewarm()        // giữa từ
                    assertEquals(w, plain.composed, warmed.composed)
                    assertEquals(w, plain.rawKeystrokes, warmed.rawKeystrokes)
                }
                assertEquals(w, plain.peekCommitText(true), warmed.peekCommitText(true))
                assertEquals(w, plain.commitBoundary(true, ' '), warmed.commitBoundary(true, ' '))
                plain.noteBoundaryCharacter(' '); warmed.noteBoundaryCharacter(' ')
                warmed.prewarm()                                   // giữa hai từ
                assertEquals(w, plain.takeRetroCorrection(), warmed.takeRetroCorrection())
                assertEquals(w, plain.previousWordEnglish, warmed.previousWordEnglish)
            }
        }
    }

    @Test fun prewarmLeavesWordInProgressUntouched() {
        val e = TelexEngine().apply { contextualEnglish = true }
        for (ch in "nguwow") e.feed(ch)
        val composed = e.composed
        val raw = e.rawKeystrokes
        e.prewarm(); e.prewarm()
        assertEquals(composed, e.composed)
        assertEquals(raw, e.rawKeystrokes)
        for (ch in "if") e.feed(ch)
        assertEquals("người", e.commitText(true))
    }

    /** "Tắt = không tải": số bảng chạm theo đúng cờ. */
    @Test fun prewarmFollowsFlags() {
        val base = TelexEngine().apply { englishWordRestore = false }
        assertEquals(3, base.prewarm())
        assertEquals(4, TelexEngine().prewarm())                   // englishWordRestore mặc định bật
        assertEquals(5, TelexEngine().apply { contextualEnglish = true }.prewarm())
    }
}
