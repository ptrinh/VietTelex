package com.viettelex.keyboard

import java.util.Calendar
import java.util.TimeZone
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals

/** Dòng thời gian dưới mục clipboard ([ClipTime.label]) — cả hai ngôn ngữ giao diện. */
class ClipTimeTests {
    @AfterTest fun reset() { L10n.lang = L10n.DEFAULT }

    private val tz = TimeZone.getTimeZone("Asia/Ho_Chi_Minh")
    private fun at(y: Int, mo: Int, d: Int, h: Int, mi: Int, s: Int = 0): Long =
        Calendar.getInstance(tz).apply { clear(); set(y, mo - 1, d, h, mi, s) }.timeInMillis
    private val now = at(2026, 12, 8, 15, 30)
    private fun label(t: Long) = ClipTime.label(t, now, tz)

    @Test fun vietnamese() {
        assertEquals("Vừa xong", label(now))
        assertEquals("Vừa xong", label(now - 59_000))
        assertEquals("Vừa xong", label(now + 5_000))            // đồng hồ lùi
        assertEquals("1 phút trước", label(now - 60_000))
        assertEquals("5 phút trước", label(at(2026, 12, 8, 15, 25)))
        assertEquals("59 phút trước", label(now - 59 * 60_000 - 59_000))
        assertEquals("1 giờ trước", label(at(2026, 12, 8, 14, 30)))
        assertEquals("2 giờ trước", label(at(2026, 12, 8, 13, 10)))
        assertEquals("15 giờ trước", label(at(2026, 12, 8, 0, 0)))
        assertEquals("Hôm qua 23:59", label(at(2026, 12, 7, 23, 59)))
        assertEquals("Hôm qua 08:05", label(at(2026, 12, 7, 8, 5)))
        assertEquals("06/12 23:59", label(at(2026, 12, 6, 23, 59)))
        assertEquals("30/11 07:00", label(at(2026, 11, 30, 7, 0)))
    }

    /** Qua nửa đêm: 23:50 hôm qua mà mới 20 phút ⇒ vẫn "phút trước"; hôm qua qua năm mới. */
    @Test fun midnightAndNewYear() {
        val n = at(2027, 1, 1, 0, 10)
        assertEquals("20 phút trước", ClipTime.label(at(2026, 12, 31, 23, 50), n, tz))
        assertEquals("Hôm qua 22:00", ClipTime.label(at(2026, 12, 31, 22, 0), n, tz))
        assertEquals("30/12 22:00", ClipTime.label(at(2026, 12, 30, 22, 0), n, tz))
    }

    @Test fun english() {
        L10n.lang = L10n.EN
        assertEquals("Just now", label(now - 1_000))
        assertEquals("5 min ago", label(now - 5 * 60_000))
        assertEquals("2 h ago", label(at(2026, 12, 8, 13, 10)))
        assertEquals("Yesterday 08:05", label(at(2026, 12, 7, 8, 5)))
        assertEquals("06/12 23:59", label(at(2026, 12, 6, 23, 59)))
    }
}
