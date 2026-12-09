package com.viettelex.keyboard

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test

/** "Gợi ý chữ gõ thô" (#191, [Keys.RAW_KEYS_SUGGESTION]): tắt ⇒ không ô phím thô, ứng viên lấp ô. */
class RawKeysSuggestionTests {
    @Before fun setUp() = TestAssets.install()

    private fun session(raw: Boolean, count: Int = SuggestionCount.AUTO): Pair<KeyboardSession, MockProxy> {
        val s = KeyboardSession(UserLangModel(), null) { 1_000_000L }
        s.startInput(KeyboardSettings(rawKeysSuggestion = raw, suggestionCount = count), FieldTraits())
        return s to MockProxy()
    }

    private fun type(s: KeyboardSession, p: MockProxy, keys: String) {
        for (c in keys) s.handle(if (c == ' ') Key.Space else Key.Letter(c), p)
    }

    private fun words(set: SuggestionSet) = listOfNotNull(set.word, set.word2) + set.moreWords

    @Test fun settingDefaultAndLoad() {
        assertTrue(KeyboardSettings().rawKeysSuggestion)
        assertFalse(KeyboardSettings.load { if (it == Keys.RAW_KEYS_SUGGESTION) false else null }.rawKeysSuggestion)
        assertTrue(BackupSettings.all.any { it.key == Keys.RAW_KEYS_SUGGESTION })
    }

    /** Bật: ô 1 = phím thô ("nguo"). Tắt: không ô đó, ứng viên dời trái (cùng thứ tự, thêm một ô). */
    @Test fun offDropsRawSlotAndAddsCandidate() {
        for (count in listOf(SuggestionCount.AUTO, 5)) {
            val on = session(true, count).let { (s, p) -> type(s, p, "nguo"); s.suggestionsNow(p)!! }
            val off = session(false, count).let { (s, p) -> type(s, p, "nguo"); s.suggestionsNow(p)!! }
            assertEquals("nguo", on.literal)
            assertNull(off.literal)
            val w = words(off); val v = words(on)
            assertTrue("$v / $w", w.size > v.size)
            assertEquals(v, w.take(v.size))
            // bar: ứng viên chính ở ô 0
            val l = SuggestionSlots.arrange(off, undoAsPill = true, bestInMiddle = true, count = SuggestionCount.resolved(count))
            assertEquals(off.word, (l as BarLayout.Slots).slots[0]?.payload)
        }
    }

    /** Dấu cách sẽ đổi chữ (predicted ≠ composed) ⇒ ô "giữ nguyên chữ đang thấy" còn cả khi tắt. */
    @Test fun keepAsShownSlotStays() {
        var kept = 0
        for (keys in listOf("user", "sorry", "loss", "hocj")) {
            val (s, p) = session(false)
            type(s, p, keys)
            val set = s.suggestionsNow(p)!!
            if (s.bridge.predictedCommit != s.bridge.composedWord) { assertEquals(keys, s.bridge.composedWord, set.literal); kept++ }
            else assertNull(keys, set.literal)
        }
        assertTrue("ít nhất một ca khôi phục tiếng Anh", kept > 0)
    }
}
