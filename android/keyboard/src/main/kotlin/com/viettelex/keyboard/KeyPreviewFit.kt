package com.viettelex.keyboard

/**
 * Ô phóng to chữ khi bấm (Android) không vẽ được ra ngoài cửa sổ bàn phím: chỗ trống phía trên
 * hàng phím đầu chỉ là thanh gợi ý. Thiếu chỗ ⇒ THU NHỎ ô cho vừa thay vì ép nó đè xuống phím
 * (nằm dưới ngón tay — phản hồi 30/11/2026: "hàng trên cùng không nổi popup"). THUẦN — mọi số
 * cùng đơn vị (px).
 */
object KeyPreviewFit {
    /** Ô không bao giờ thấp hơn mức này (dp) — dưới đó chữ không còn đọc được. */
    const val MIN_DP = 36f

    /**
     * Chiều cao ô: [desired] khi đủ [headroom] (khoảng từ mép trên cửa sổ tới mép trên của ô,
     * đã trừ khe hở với phím); thiếu ⇒ đúng bằng chỗ còn, nhưng không dưới [min].
     */
    fun height(desired: Float, headroom: Float, min: Float): Float =
        if (headroom >= desired) desired else maxOf(headroom, minOf(min, desired))

    /** Tỉ lệ cỡ chữ theo ô đã thu nhỏ (1 = nguyên cỡ). */
    fun textScale(height: Float, desired: Float): Float =
        if (desired <= 0f || height >= desired) 1f else height / desired
}
