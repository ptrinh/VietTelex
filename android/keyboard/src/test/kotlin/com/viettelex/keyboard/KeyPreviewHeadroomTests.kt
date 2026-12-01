package com.viettelex.keyboard

import org.junit.Assert.assertEquals
import org.junit.Test

class KeyPreviewHeadroomTests {
    /** Thanh gợi ý mặc định (35 / 42 / 51 dp): không có dải — hành vi cũ. */
    @Test fun noBandWhenTheStripGivesEnoughRoom() {
        for (s in listOf(35f, 42f, 51f)) assertEquals(0f, KeyPreviewHeadroom.headDp(s, true, false), 0.001f)
    }

    /** Thanh gợi ý tắt (0 dp): dải đủ cho cả ô + khe. */
    @Test fun bandWhenTheStripIsOff() {
        assertEquals(62f, KeyPreviewHeadroom.headDp(0f, true, false), 0.001f)
        assertEquals(48f, KeyPreviewHeadroom.headDp(14f, true, false), 0.001f)   // thanh thu gọn
    }

    /** Tắt "Phóng to chữ khi bấm" hoặc bàn phím thả nổi (vốn vẽ được phía trên khung): không dải. */
    @Test fun noBandWithoutPreviewOrWhenFloating() {
        assertEquals(0f, KeyPreviewHeadroom.headDp(0f, false, false), 0.001f)
        assertEquals(0f, KeyPreviewHeadroom.headDp(0f, true, true), 0.001f)
    }
}
