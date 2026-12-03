package com.viettelex.android.ui

import android.content.Context

/**
 * #190: app cài đặt tự finish khi rời đi (RAM-AUDIT #5, [SettingsExit]) ⇒ quay lại là mở mới từ tab đầu,
 * mất chỗ đang chỉnh. Giữ finish (RAM), nhưng nhớ tab + trang con lúc rời; mở lại trong [TTL_MS] thì về
 * đúng chỗ cũ. Deep link (Mẫu câu, chia sẻ chữ) vẫn thắng vì chạy sau khi dựng màn.
 */
object NavMemory {
    const val TTL_MS = 10 * 60_000L

    /** [tab] = AppTab.name; [feature] = FeaturePage.name đang mở ở tab Tính Năng; [kieuGo] = KieuGoPage.name. */
    data class State(val tab: String? = null, val feature: String? = null, val feedback: Boolean = false,
                     val kieuGo: String? = null)

    /** Chỗ đang đứng — composable cập nhật, [persist] ghi lúc rời app. Chỉ main thread. */
    var current = State()
    /** Chỗ cần mở lại ở lần dựng màn đầu (đặt ở onCreate; null = mở bình thường). */
    var pending: State? = null

    /** THUẦN: còn trong hạn nhớ không ([leftAtMs] ≤ 0 = chưa từng rời; đồng hồ lùi ⇒ không). */
    fun restorable(leftAtMs: Long, nowMs: Long): Boolean = leftAtMs > 0 && nowMs >= leftAtMs && nowMs - leftAtMs <= TTL_MS

    /** THUẦN: trạng thái mở lại, bỏ tên không còn tồn tại (bản cũ / tab Mẫu Câu đang tắt). */
    fun restore(saved: State, leftAtMs: Long, nowMs: Long, tabs: Set<String>, features: Set<String>, kieuGoPages: Set<String>): State? {
        if (!restorable(leftAtMs, nowMs)) return null
        val tab = saved.tab?.takeIf { it in tabs } ?: return null
        val feature = saved.feature?.takeIf { it in features }
        return State(tab, feature, saved.feedback && feature != null, saved.kieuGo?.takeIf { it in kieuGoPages })
    }

    private const val FILE = "nav_memory"

    fun persist(ctx: Context, nowMs: Long = System.currentTimeMillis()) {
        val s = current
        ctx.getSharedPreferences(FILE, Context.MODE_PRIVATE).edit()
            .putString("tab", s.tab).putString("feature", s.feature).putBoolean("feedback", s.feedback)
            .putString("kieuGo", s.kieuGo).putLong("leftAt", nowMs).apply()
    }

    fun load(ctx: Context, tabs: Set<String>, nowMs: Long = System.currentTimeMillis()): State? {
        val p = ctx.getSharedPreferences(FILE, Context.MODE_PRIVATE)
        val saved = State(p.getString("tab", null), p.getString("feature", null), p.getBoolean("feedback", false),
            p.getString("kieuGo", null))
        return restore(saved, p.getLong("leftAt", 0L), nowMs, tabs,
            FeaturePage.entries.map { it.name }.toSet(), KieuGoPage.entries.map { it.name }.toSet())
    }
}
