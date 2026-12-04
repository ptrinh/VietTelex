package com.viettelex.android.ui

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertNull
import org.junit.Test

/** #190: vào trang con rồi quay lại không còn bị cuộn về đầu — mỗi trang một vị trí cuộn. */
class PageScrollTest {
    @Test fun eachPageHasItsOwnKey() {
        val home = PageScroll.key("TinhNang", false, null, null)
        val sub = PageScroll.key("TinhNang", false, null, "Phim")
        val fb = PageScroll.key("TinhNang", false, null, PageScroll.featureKey("Phim", true))
        assertEquals(3, setOf(home, sub, fb).size)
        assertNotEquals(PageScroll.key("KieuGo", false, null, null), PageScroll.key("KieuGo", false, "NangCao", null))
        assertEquals("màn Plus là một trang riêng, không theo tab", PageScroll.key("KieuGo", true, null, null),
            PageScroll.key("TinhNang", true, null, "Phim"))
        assertNull(PageScroll.featureKey(null, true))
    }

    @Test fun comingBackRestoresThePosition() {
        PageScroll.clear()
        val home = PageScroll.key("TinhNang", false, null, null)
        val sub = PageScroll.key("TinhNang", false, null, "Phim")
        PageScroll.set(home, 640)
        assertEquals("trang con chưa mở lần nào ⇒ từ đầu", 0, PageScroll.get(sub))
        PageScroll.set(sub, 120)
        assertEquals("quay lại trang chính ⇒ đúng chỗ cũ", 640, PageScroll.get(home))
        assertEquals(120, PageScroll.get(sub))
        PageScroll.set(home, 0)
        assertEquals(0, PageScroll.get(home))
        PageScroll.clear()
        assertEquals(0, PageScroll.get(sub))
    }
}
