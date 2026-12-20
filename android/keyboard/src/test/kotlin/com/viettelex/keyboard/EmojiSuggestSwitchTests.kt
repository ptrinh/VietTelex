package com.viettelex.keyboard

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test

/**
 * Công tắc "Gợi ý emoji" (#191, [KeyboardSettings.emojiSuggest]) — mặc định BẬT như iOS; tắt ⇒ thanh gợi ý
 * không có emoji khi gõ (cả bảng biên soạn lẫn từ khoá tiếng Anh), ô đó nhường cho từ.
 */
class EmojiSuggestSwitchTests {
    @Before fun setUp() = TestAssets.install()

    private fun typing(on: Boolean?, text: String): SuggestionSet {
        val s = KeyboardSession(UserLangModel(), null) { 1_000_000L }
        val settings = if (on == null) KeyboardSettings() else KeyboardSettings(emojiSuggest = on)
        s.startInput(settings, FieldTraits())
        val p = MockProxy()
        for (c in text) s.handle(if (c == ' ') Key.Space else Key.Letter(c), p)
        return s.suggestionsNow(p)!!
    }

    @Test fun defaultOnAndLoadsFromPrefs() {
        assertTrue(KeyboardSettings().emojiSuggest)
        assertFalse(KeyboardSettings.load { if (it == Keys.EMOJI_SUGGEST) false else null }.emojiSuggest)
        assertTrue(KeyboardSettings.load { null }.emojiSuggest)
    }

    @Test fun offHidesEmojisWhileTyping() {
        for (word in listOf("yeeu", "pizza")) {
            assertTrue(word, typing(null, word).emojis.isNotEmpty())   // mặc định: có emoji
            assertTrue(word, typing(true, word).emojis.isNotEmpty())
            val off = typing(false, word)
            assertTrue(word, off.emojis.isEmpty())
            assertTrue(word, off.word != null)                          // ô vẫn có từ
        }
    }

    @Test fun backupKeySharedWithIOS() {
        assertEquals("emojiSuggest", Keys.EMOJI_SUGGEST)
        assertEquals(false, BackupCodec.decode("""{"format":"viettelex-backup","version":1,"minReaderVersion":1,"platform":"ios","settings":{"emojiSuggest":false}}""")
            .settings?.get(Keys.EMOJI_SUGGEST))
    }
}
