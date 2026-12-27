package com.viettelex.keyboard

/**
 * Giữ phím ⌫: lịch lặp THUẦN — "đã giữ bao lâu, nhịp thứ mấy ⇒ xoá gì". Bàn phím chỉ hẹn giờ và gọi [step].
 *
 * - Chạm: xoá 1 ký tự ngay. Giữ [DELAY_MS] thì bắt đầu lặp, mỗi [INTERVAL_MS] một nhịp.
 * - Thời gian giữ ([step] `heldMs`) tính từ LÚC BẮT ĐẦU LẶP (không phải lúc chạm):
 *   ≤ [DOUBLE_AFTER_MS]: 1 ký tự/nhịp (~11 ký tự/s) · ≤ [WORD_AFTER_MS]: 2 ký tự/nhịp (~22 ký tự/s) ·
 *   sau đó xoá theo TỪ, [WORD_EVERY_TICKS] nhịp một từ (~5,6 từ/s).
 * - Tốc độ KHÔNG BAO GIỜ giảm khi giữ tiếp (#230): trước đây chặng từ là 4 nhịp một từ (~2,8 từ/s ≈ 12 ký
 *   tự/s) — chậm hơn chặng 22 ký tự/s ngay trước nó nên có cảm giác khựng lại. Giờ một từ (ít nhất
 *   [NOMINAL_WORD_CHARS] ký tự kể cả dấu cách — âm tiết tiếng Việt trung bình ~4,3) mỗi 2 nhịp ≥ 2 ký tự/nhịp.
 * - Ô tìm emoji (`wordsAllowed` = false): không bao giờ xoá theo từ — giữ nguyên 2 ký tự/nhịp.
 *
 * [DELAY_MS] 400 ms (trước 500): bằng thời gian chờ lặp phím mặc định của Android; một cú bấm dứt khoát
 * (thường < 250 ms) vẫn không bao giờ lặp.
 *
 * Không cấp phát: chỉ số nguyên. Pinned by BackspaceHoldTests; bản iOS: `BackspaceHold` trong
 * iOS/Keyboard/WordDelete.swift (cùng số) — sửa cả hai.
 */
object BackspaceHold {
    /** Giữ ⌫ bấy lâu thì bắt đầu lặp. */
    const val DELAY_MS = 400L
    /** Khoảng cách giữa hai nhịp lặp. */
    const val INTERVAL_MS = 90L
    /** Lặp quá mốc này (tính từ lúc bắt đầu lặp): 2 ký tự mỗi nhịp. */
    const val DOUBLE_AFTER_MS = 1_600L
    /** Lặp quá mốc này: xoá theo từ. */
    const val WORD_AFTER_MS = 3_000L
    /** Chặng từ: bấy nhiêu nhịp một từ (nhịp đầu của chặng xoá ngay). */
    const val WORD_EVERY_TICKS = 2
    /** Một từ tính tối thiểu bấy nhiêu ký tự (kể cả dấu cách) khi so tốc độ giữa các chặng. */
    const val NOMINAL_WORD_CHARS = 4

    /** [step] trả về: xoá một từ. */
    const val WORD = -1

    /**
     * Nhịp lặp lúc đã lặp được [heldMs]: số ký tự phải xoá (1 hoặc 2), [WORD] = xoá một từ, 0 = nhịp nghỉ.
     * [wordTick] = số nhịp ĐÃ qua trong chặng từ (bàn phím đếm: 0 ở nhịp đầu của chặng, +1 mỗi nhịp sau đó).
     */
    fun step(heldMs: Long, wordTick: Int, wordsAllowed: Boolean): Int = when {
        wordsAllowed && heldMs > WORD_AFTER_MS -> if (wordTick % WORD_EVERY_TICKS == 0) WORD else 0
        heldMs > DOUBLE_AFTER_MS -> 2
        else -> 1
    }

    /** Nhịp này có thuộc chặng xoá theo từ không (bàn phím tăng `wordTick` sau nhịp như vậy). */
    fun inWordStage(heldMs: Long, wordsAllowed: Boolean): Boolean = wordsAllowed && heldMs > WORD_AFTER_MS
}
