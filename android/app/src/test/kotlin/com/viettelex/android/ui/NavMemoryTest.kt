package com.viettelex.android.ui

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/** #190: rời app cài đặt rồi quay lại bị nhảy về tab đầu — nhớ chỗ cũ trong [NavMemory.TTL_MS]. */
class NavMemoryTest {
    private val tabs = setOf("KieuGo", "TinhNang", "GioiThieu")
    private val features = setOf("Phim", "GiaoDien")
    private val pages = setOf("TypingAdvanced")
    private val t0 = 1_000_000L

    @Test fun restoresWithinTtlOnly() {
        assertTrue(NavMemory.restorable(t0, t0 + 1))
        assertTrue(NavMemory.restorable(t0, t0 + NavMemory.TTL_MS))
        assertFalse("quá hạn", NavMemory.restorable(t0, t0 + NavMemory.TTL_MS + 1))
        assertFalse("chưa từng rời", NavMemory.restorable(0, t0))
        assertFalse("đồng hồ lùi", NavMemory.restorable(t0, t0 - 1))
    }

    @Test fun comesBackToTabAndSubPage() {
        val saved = NavMemory.State("TinhNang", "Phim", feedback = true, kieuGo = null)
        assertEquals(saved, NavMemory.restore(saved, t0, t0 + 60_000, tabs, features, pages))
        assertNull(NavMemory.restore(saved, t0, t0 + NavMemory.TTL_MS + 1, tabs, features, pages))
        val kieuGo = NavMemory.State("KieuGo", kieuGo = "TypingAdvanced")
        assertEquals(kieuGo, NavMemory.restore(kieuGo, t0, t0 + 1, tabs, features, pages))
    }

    @Test fun dropsNamesThatNoLongerExist() {
        // tab Mẫu Câu đang tắt / tên từ bản khác ⇒ mở bình thường
        assertNull(NavMemory.restore(NavMemory.State("MauCau"), t0, t0 + 1, tabs, features, pages))
        assertNull(NavMemory.restore(NavMemory.State(null, "Phim"), t0, t0 + 1, tabs, features, pages))
        assertEquals(NavMemory.State("TinhNang"),
            NavMemory.restore(NavMemory.State("TinhNang", "Cu", feedback = true, kieuGo = "Cu"), t0, t0 + 1, tabs, features, pages))
    }
}
