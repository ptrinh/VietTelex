package com.viettelex.keyboard

import org.junit.Assert.assertEquals
import org.junit.Test

class KeyPreviewFitTests {
    /** Hàng 2 trở xuống: đủ chỗ ⇒ ô nguyên cỡ. */
    @Test fun fullSizeWhenThereIsRoom() {
        assertEquals(57f, KeyPreviewFit.height(desired = 57f, headroom = 120f, min = 36f), 0.001f)
        assertEquals(1f, KeyPreviewFit.textScale(57f, 57f), 0.001f)
    }

    /** Hàng trên cùng, thanh gợi ý 42dp (trừ khe 4dp): ô co lại vừa khít, KHÔNG đè xuống phím. */
    @Test fun shrinksToTheHeadroomAboveTheTopRow() {
        val h = KeyPreviewFit.height(desired = 57f, headroom = 38f, min = 36f)
        assertEquals(38f, h, 0.001f)
        assertEquals(38f / 57f, KeyPreviewFit.textScale(h, 57f), 0.001f)
    }

    /** Thanh gợi ý thu gọn / tắt: không co dưới mức tối thiểu (chữ còn đọc được). */
    @Test fun neverSmallerThanTheMinimum() {
        assertEquals(36f, KeyPreviewFit.height(desired = 57f, headroom = 10f, min = 36f), 0.001f)
        assertEquals(36f, KeyPreviewFit.height(desired = 57f, headroom = -4f, min = 36f), 0.001f)
        // Ô vốn đã nhỏ hơn mức tối thiểu thì giữ nguyên, không phóng to.
        assertEquals(30f, KeyPreviewFit.height(desired = 30f, headroom = 0f, min = 36f), 0.001f)
    }
}
