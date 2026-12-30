package com.viettelex.android.ime

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** Góp ý 27/09/2026: emoji bé, sát nhau, khó bấm. */
class EmojiGridLayoutTest {
    /** Vùng lưới thật: keyArea 218 dp − thanh tìm (218/5) − hàng category ≈ 136 dp. */
    @Test fun phonePortraitCellsAtLeast44() {
        val m = EmojiGridLayout.metrics(411f, 136f)
        assertEquals(3, m.rows)
        assertTrue(m.cellW >= 44f && m.cellH >= 44f)
        assertTrue(m.glyph in 30f..32f)                  // ~ glyph iOS gốc
        // n + ½ cột vừa đúng bề ngang (nửa cột báo cuộn được).
        val cols = 411f / m.cellW
        assertEquals(0.5f, cols - cols.toInt(), 0.001f)
    }

    @Test fun everyWidthKeepsMinimumTarget() {
        for (w in 280..1400 step 7) for (h in 44..300 step 11) {
            val m = EmojiGridLayout.metrics(w.toFloat(), h.toFloat())
            assertTrue("w=$w h=$h", m.cellW >= 44f)
            assertTrue("w=$w h=$h", m.cellH >= 44f)
            assertTrue(m.rows in 1..EmojiGridLayout.MAX_ROWS)
            assertTrue(m.glyph <= EmojiGridLayout.MAX_GLYPH && m.glyph < minOf(m.cellW, m.cellH))
        }
    }

    @Test fun tallAreaCapsRows() {
        val m = EmojiGridLayout.metrics(800f, 400f)
        assertEquals(5, m.rows)
        assertEquals(80f, m.cellH, 0.001f)
        assertEquals(32f, m.glyph, 0.001f)
    }

    /**
     * Đo emulator 28/09/2026 (Pixel 6 411 dp + chế độ tablet 800 dp): bàn phím Android gốc vẽ emoji
     * cao ≈ 31 dp, bước 45.7 × 44.8 dp (9 cột). Mình ≈ 35 dp (điện thoại) / 34 dp
     * (tablet) — KHÔNG được bé hơn bàn phím Android gốc: glyph phải chạm trần [MAX_GLYPH] ở mọi lưới thật.
     */
    @Test fun glyphNeverSmallerThanStockKeyboard() {
        for ((w, h) in listOf(411f to 136f, 411f to 170f, 800f to 220f, 915f to 120f, 1280f to 260f)) {
            val m = EmojiGridLayout.metrics(w, h)
            assertEquals("w=$w h=$h", EmojiGridLayout.MAX_GLYPH, m.glyph, 0.001f)
        }
    }

    /**
     * #238: có dải gợi ý ⇒ ô tìm nằm trên dải, bảng emoji không chừa hàng ô tìm riêng — lưới điện thoại dọc
     * (vùng phím 224 dp, hàng category 36 dp) từ 3 lên 4 hàng, ô vẫn ≥ 44 dp.
     */
    @Test fun searchInStripGivesTheGridItsRow() {
        val area = 224f
        assertEquals(area / 5f, EmojiGridLayout.searchRowPx(area, searchInStrip = false), 0.001f)
        assertEquals(0f, EmojiGridLayout.searchRowPx(area, searchInStrip = true), 0f)
        val own = EmojiGridLayout.metrics(411f, area - 36f - 2f - EmojiGridLayout.searchRowPx(area, false))
        val hosted = EmojiGridLayout.metrics(411f, area - 36f - 2f - EmojiGridLayout.searchRowPx(area, true))
        assertEquals(3, own.rows)
        assertEquals(4, hosted.rows)
        assertTrue(hosted.cellH >= EmojiGridLayout.MIN_CELL)
    }

    /** Bảng chọn màu da: phía trên ô; hàng emoji đầu sát mép trên (không còn hàng ô tìm) ⇒ xuống dưới ô. */
    @Test fun tonePopupGoesBelowWhenTheGridStartsAtTheTop() {
        // Hàng thứ hai trở đi: đủ chỗ ⇒ phía trên, như cũ ở cả hai bố cục.
        assertEquals(46f, EmojiGridLayout.tonePopupTop(96f, 46f, popupH = 44f, gap = 6f, minTop = 2f, roomAbove = false), 0.001f)
        assertEquals(46f, EmojiGridLayout.tonePopupTop(96f, 46f, popupH = 44f, gap = 6f, minTop = 2f, roomAbove = true), 0.001f)
        // Hàng đầu, bảng có hàng ô tìm riêng: ghim trên cùng (đè ô tìm) như cũ.
        assertEquals(2f, EmojiGridLayout.tonePopupTop(47f, 46f, popupH = 44f, gap = 6f, minTop = 2f, roomAbove = true), 0.001f)
        // Hàng đầu, ô tìm trên dải: xuống dưới ô, không che emoji đang giữ.
        assertEquals(2f + 46f + 6f, EmojiGridLayout.tonePopupTop(2f, 46f, popupH = 44f, gap = 6f, minTop = 2f, roomAbove = false), 0.001f)
    }
}
