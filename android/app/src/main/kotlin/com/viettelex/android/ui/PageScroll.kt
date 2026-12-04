package com.viettelex.android.ui

import androidx.compose.runtime.mutableStateOf

/**
 * #190 (04/12/2026): vào trang con rồi quay lại, trang cài đặt tự cuộn về đầu — mỗi lần đổi trang là một
 * ScrollState mới từ 0. Nhớ vị trí cuộn theo từng trang (tab + trang con) trong bộ nhớ của process: quay
 * lại trang nào thì về đúng chỗ đã cuộn ở trang đó; trang chưa từng mở bắt đầu từ đầu. Mở app mới hẳn
 * (không phải mở lại chỗ cũ theo [NavMemory]) ⇒ [clear]. Chỉ main thread.
 */
object PageScroll {
    /** Trang con đang mở ở tab Tính Năng (kèm "/feedback") — TinhNangTab cập nhật, RootScreen đọc làm khoá. */
    val feature = mutableStateOf<String?>(null)

    private val saved = HashMap<String, Int>()

    /** THUẦN: khoá của một trang. */
    fun key(tab: String, plus: Boolean, kieuGo: String?, feature: String?): String =
        if (plus) "plus" else "$tab|${kieuGo.orEmpty()}|${feature.orEmpty()}"

    /** THUẦN: trang con đang mở ⇒ phần khoá ([feedback] chỉ có nghĩa khi có [open]). */
    fun featureKey(open: String?, feedback: Boolean): String? = if (open == null) null else if (feedback) "$open/feedback" else open

    fun get(key: String): Int = saved[key] ?: 0
    fun set(key: String, value: Int) { if (value <= 0) saved.remove(key) else saved[key] = value }
    fun clear() { saved.clear() }
}
