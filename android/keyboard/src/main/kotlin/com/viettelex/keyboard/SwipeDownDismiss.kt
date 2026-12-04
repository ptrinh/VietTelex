package com.viettelex.keyboard

/**
 * "Vuốt xuống để ẩn bàn phím" (#193, 04/12/2026; setting [Keys.SWIPE_DOWN_DISMISS], mặc định TẮT; cùng
 * ngưỡng với iOS SwipeDownDismiss): ngón chạm xuống TRONG thanh gợi ý rồi kéo xuống đủ xa và đủ thẳng
 * ⇒ ẩn bàn phím. Cú chạm lệch nhẹ (chạm gợi ý, nút ☰ / 📋) không tới ngưỡng ⇒ vẫn là chạm.
 * THUẦN — chỉ tính một lần lúc nhấc ngón; tắt công tắc ⇒ không gọi.
 */
object SwipeDownDismiss {
    /** Quãng kéo xuống tối thiểu (dp / pt). */
    const val MIN_DY = 24f
    /** Kéo xuống phải dài ít nhất chừng này lần độ lệch ngang (không nhầm với kéo ngang). */
    const val SLOPE = 1.5f

    /** [dx], [dy] = độ dời từ lúc chạm tới lúc nhấc, đơn vị dp (dy > 0 = xuống). */
    fun fires(enabled: Boolean, dx: Float, dy: Float): Boolean =
        enabled && dy >= MIN_DY && dy >= SLOPE * kotlin.math.abs(dx)
}
