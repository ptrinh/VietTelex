package com.viettelex.keyboard

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * Công tắc "Bấm cách 2 lần ra dấu chấm" (#216, [KeyboardSettings.doubleSpacePeriod]) — mặc định BẬT
 * (người dùng cũ không đổi gì); tắt ⇒ lần chạm phím cách nhanh thứ hai là [Key.Space], không phải
 * [Key.DoubleSpacePeriod] (nên cũng không kết câu).
 */
class DoubleSpacePeriodSwitchTests {
    @Test fun defaultOnAndLoadsFromPrefs() {
        assertTrue(KeyboardSettings().doubleSpacePeriod)
        assertTrue(KeyboardSettings.load { null }.doubleSpacePeriod)
        assertFalse(KeyboardSettings.load { if (it == Keys.DOUBLE_SPACE_PERIOD) false else null }.doubleSpacePeriod)
        assertTrue(KeyboardSettings.load { if (it == Keys.DOUBLE_SPACE_PERIOD) true else null }.doubleSpacePeriod)
    }

    @Test fun onKeepsOldBehaviour() {
        assertEquals(Key.DoubleSpacePeriod, DoubleSpacePeriod.key(true, pad = false, sinceLastMs = 200))
        assertEquals(Key.Space, DoubleSpacePeriod.key(true, pad = false, sinceLastMs = DoubleSpacePeriod.WINDOW_MS))
        assertEquals(Key.Space, DoubleSpacePeriod.key(true, pad = true, sinceLastMs = 200))   // bàn số: luôn cách
        assertEquals(350L, DoubleSpacePeriod.WINDOW_MS)   // cùng 0,35 s iOS
    }

    @Test fun offIsPlainSpace() {
        for (gap in listOf(0L, 100L, 349L, 1_000L)) {
            assertFalse(DoubleSpacePeriod.fires(false, pad = false, sinceLastMs = gap))
            assertEquals(Key.Space, DoubleSpacePeriod.key(false, pad = false, sinceLastMs = gap))
        }
    }

    @Test fun backupKeySharedWithIOS() {
        assertEquals("doubleSpacePeriod", Keys.DOUBLE_SPACE_PERIOD)
        assertEquals(false, BackupCodec.decode("""{"format":"viettelex-backup","version":1,"minReaderVersion":1,"platform":"ios","settings":{"doubleSpacePeriod":false}}""")
            .settings?.get(Keys.DOUBLE_SPACE_PERIOD))
    }
}
