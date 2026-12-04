package com.viettelex.keyboard

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** "Vuốt xuống để ẩn bàn phím" (#193): mặc định tắt, chỉ cú kéo xuống đủ xa và đủ thẳng mới ẩn. */
class SwipeDownDismissTests {
    @Test fun offByDefaultAndSharedKey() {
        assertFalse(KeyboardSettings().swipeDownDismiss)
        assertFalse(KeyboardSettings.load { null }.swipeDownDismiss)
        assertTrue(KeyboardSettings.load { if (it == Keys.SWIPE_DOWN_DISMISS) true else null }.swipeDownDismiss)
        assertEquals("swipeDownDismiss", Keys.SWIPE_DOWN_DISMISS)   // cùng khoá iOS
    }

    @Test fun onlyAClearDownwardSwipeFires() {
        assertTrue(SwipeDownDismiss.fires(true, 0f, 40f))
        assertTrue(SwipeDownDismiss.fires(true, 15f, 30f))
        assertFalse("tắt ⇒ không bao giờ", SwipeDownDismiss.fires(false, 0f, 200f))
        assertFalse("chạm lệch nhẹ vẫn là chạm", SwipeDownDismiss.fires(true, 2f, 10f))
        assertFalse("kéo chéo / ngang", SwipeDownDismiss.fires(true, 40f, 30f))
        assertFalse("kéo lên", SwipeDownDismiss.fires(true, 0f, -60f))
    }

    @Test fun backupRoundTrip() {
        val a = mapOf<String, Any?>(Keys.SWIPE_DOWN_DISMISS to true)
        val p = BackupCodec.decode(BackupCodec.encode(BackupPrefs.snapshot({ a[it] }, emptyList(), null)))
        assertEquals(true, p.settings!![Keys.SWIPE_DOWN_DISMISS])
    }
}
