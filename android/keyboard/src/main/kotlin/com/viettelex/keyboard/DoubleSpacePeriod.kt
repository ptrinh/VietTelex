package com.viettelex.keyboard

/**
 * "Bấm cách 2 lần ra dấu chấm" (#216, 21/12/2026; setting [Keys.DOUBLE_SPACE_PERIOD], mặc định BẬT;
 * cùng cửa sổ 350 ms với iOS DoubleSpacePeriod): chạm phím cách lần hai trong [WINDOW_MS] ⇒ phím
 * [Key.DoubleSpacePeriod] (". "). Tắt ⇒ dấu cách thường, không kết câu.
 * THUẦN — KeyboardView giữ công tắc trong một biến (đọc lúc startInput), không đọc prefs mỗi phím.
 */
object DoubleSpacePeriod {
    /** Hai lần chạm phím cách cách nhau dưới chừng này (ms) ⇒ ". ". */
    const val WINDOW_MS = 350L

    /** [pad] = bàn số / bàn điện thoại (luôn dấu cách thường); [sinceLastMs] = từ lần chạm cách trước. */
    fun fires(enabled: Boolean, pad: Boolean, sinceLastMs: Long): Boolean =
        enabled && !pad && sinceLastMs < WINDOW_MS

    /** Phím phát ra cho lần chạm phím cách này. */
    fun key(enabled: Boolean, pad: Boolean, sinceLastMs: Long): Key =
        if (fires(enabled, pad, sinceLastMs)) Key.DoubleSpacePeriod else Key.Space
}
