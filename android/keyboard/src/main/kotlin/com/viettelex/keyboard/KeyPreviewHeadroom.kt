package com.viettelex.keyboard

/**
 * Dải trong suốt phía trên bàn phím cho ô phóng to chữ (Android). Ô không vẽ được ra ngoài cửa sổ
 * bàn phím; thanh gợi ý là chỗ trống duy nhất phía trên hàng phím đầu. Thanh gợi ý tắt ⇒ ô đè đúng
 * lên phím dưới ngón tay (thư góp ý 01/12/2026, kiểm lại trên máy ảo cùng ngày). Khi đó bàn phím
 * xin thêm một dải trong suốt phía trên: app bên dưới KHÔNG bị đẩy lên (insets vẫn tính từ mép bàn
 * phím thật) và chạm vào dải rơi xuống app. THUẦN — dp.
 */
object KeyPreviewHeadroom {
    /** Thanh gợi ý từ mức này trở lên đã đủ chỗ cho ô (KeyPreviewFit co ô vừa khít) ⇒ không cần dải. */
    const val ENOUGH_STRIP_DP = 30f
    /** Chỗ ô cần phía trên hàng phím đầu: ô ~58 dp + khe 4 dp. */
    const val NEED_DP = 62f

    /** Chiều cao dải (dp); 0 = không có dải (mặc định của hầu hết người dùng). */
    fun headDp(stripDp: Float, previewOn: Boolean, floating: Boolean): Float =
        if (!previewOn || floating || stripDp >= ENOUGH_STRIP_DP) 0f else NEED_DP - maxOf(stripDp, 0f)
}
