package com.viettelex.android.ime

import com.viettelex.android.ui.SettingDeps
import com.viettelex.keyboard.EmojiKeyPlacement
import com.viettelex.keyboard.L10nTable
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** #201 phía bàn phím Android: dải giữ chỗ khi "Giữ thanh công cụ", hàng đáy khi "Nút emoji" = Dịch. */
class StripToolsLayoutTest {
    private val d = 1f
    private val W = 390f
    private val H = 218f

    @Test fun keepToolStripReservesStrip() {
        assertTrue(KeyLayout.stripReserved(true))
        assertFalse(KeyLayout.stripReserved(false))                       // như cũ: tắt gợi ý = không có dải
        assertFalse(KeyLayout.stripReserved(false, keepToolStrip = false))
        assertTrue(KeyLayout.stripReserved(false, keepToolStrip = true))   // dải nút giữ đúng chiều cao thường
        assertTrue(KeyLayout.stripReserved(true, keepToolStrip = true))
        assertEquals(KeyLayout.stripDp(KeyLayout.stripReserved(true), false),
            KeyLayout.stripDp(KeyLayout.stripReserved(false, keepToolStrip = true), false), 0.001f)
    }

    @Test fun translatePlacementDropsBottomEmoji() {
        fun hasEmoji(dropped: Boolean) = KeyLayout.build(LayoutConfig(Plane.LETTERS, W, H, d, emojiInStrip = dropped))
            .any { it.kind == KeyKind.EMOJI }
        // Thanh hiện ⇒ 😊 rời hàng đáy (ô nút trên thanh là nút Dịch, hoặc 😊 nếu Dịch không có).
        assertFalse(hasEmoji(EmojiKeyPlacement.dropsBottomKey(EmojiKeyPlacement.TRANSLATE, stripShown = true)))
        // Thanh không hiện ⇒ 😊 ở lại hàng đáy.
        assertTrue(hasEmoji(EmojiKeyPlacement.dropsBottomKey(EmojiKeyPlacement.TRANSLATE, stripShown = false)))
    }

    @Test fun placementLabelsTranslated() {
        assertEquals(listOf("Hàng dưới", "Thanh trên", "Dịch", "Ẩn"), EmojiKeyPlacement.entries.map { SettingDeps.emojiPlacementLabel(it) })
        assertEquals(listOf("Bottom row", "Top bar", "Translate", "Hidden"),
            EmojiKeyPlacement.entries.map { L10nTable.EN[SettingDeps.emojiPlacementLabel(it)] })
    }
}
