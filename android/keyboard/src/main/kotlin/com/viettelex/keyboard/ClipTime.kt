package com.viettelex.keyboard

import java.util.Calendar
import java.util.TimeZone

/**
 * Dòng phụ "copy lúc nào" dưới mỗi mục bảng clipboard — THUẦN ([now], [zone] truyền vào để test).
 * Chỉ gọi lúc bảng dựng dòng (bind), không bao giờ trên đường gõ.
 *
 * < 1 phút "Vừa xong"; < 1 giờ "5 phút trước"; cùng ngày "2 giờ trước"; hôm qua "Hôm qua 14:05";
 * cũ hơn "07/12 14:05". Đồng hồ máy lùi (at > now) ⇒ "Vừa xong".
 */
object ClipTime {
    fun label(at: Long, now: Long, zone: TimeZone = TimeZone.getDefault()): String {
        val ago = now - at
        if (ago < 60_000L) return tr("Vừa xong")
        if (ago < 3_600_000L) return tr("%d phút trước", (ago / 60_000L).toInt())
        val c = Calendar.getInstance(zone).apply { timeInMillis = at }
        val n = Calendar.getInstance(zone).apply { timeInMillis = now }
        val hm = String.format(java.util.Locale.ROOT, "%02d:%02d", c.get(Calendar.HOUR_OF_DAY), c.get(Calendar.MINUTE))
        if (sameDay(c, n)) return tr("%d giờ trước", (ago / 3_600_000L).toInt())
        n.add(Calendar.DAY_OF_YEAR, -1)
        if (sameDay(c, n)) return tr("Hôm qua %s", hm)
        return String.format(java.util.Locale.ROOT, "%02d/%02d %s", c.get(Calendar.DAY_OF_MONTH), c.get(Calendar.MONTH) + 1, hm)
    }

    private fun sameDay(a: Calendar, b: Calendar) =
        a.get(Calendar.YEAR) == b.get(Calendar.YEAR) && a.get(Calendar.DAY_OF_YEAR) == b.get(Calendar.DAY_OF_YEAR)
}
