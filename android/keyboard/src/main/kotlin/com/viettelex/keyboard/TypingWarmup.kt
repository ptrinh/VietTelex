package com.viettelex.keyboard

import com.viettelex.telexcore.TelexEngine
import java.util.concurrent.atomic.AtomicBoolean

/**
 * Làm nóng đường gõ TRƯỚC phím đầu của process: gõ vài từ mẫu vào một [TelexEngine] RIÊNG rồi bỏ đi.
 * Việc duy nhất nó để lại là các lớp / bảng hằng của engine đã khởi tạo (bảng dấu, luật âm tiết, các
 * bảng từ tiếng Anh — vài nghìn chuỗi dựng thành tập băm ở lần chạm đầu), để phím đầu người dùng gõ
 * không phải gánh phần khởi tạo đó trên main thread.
 *
 * An toàn: engine mẫu không dính gì tới engine của phiên gõ (không trạng thái dùng chung — các bảng
 * là hằng, khởi tạo lớp do VM khoá); không đọc / ghi ô nhập, không học, không log. Chạy trên luồng
 * nền; main cần một bảng đang khởi tạo dở thì chỉ chờ đúng phần còn lại (không tệ hơn tự làm).
 * Kết quả gõ không đổi — TypingWarmupTests so từng từ khi làm nóng chạy song song.
 */
object TypingWarmup {
    private val started = AtomicBoolean(false)

    /** Số lần đã chạy trọn (test). */
    @Volatile var runs = 0
        private set

    /** Một lần mỗi process; lần sau trả false ngay (một phép so nguyên tử). */
    fun runOnce(): Boolean {
        if (!started.compareAndSet(false, true)) return false
        run()
        return true
    }

    /**
     * Từ mẫu đi qua các nhánh chính của engine: dấu thanh / mũ / móc / đ, uơ, khôi phục tiếng Anh ở ranh
     * giới, từ trùng Anh–Việt theo ngữ cảnh, sửa ngược, teencode, ⌫ và mở lại từ.
     */
    internal val SAMPLE = listOf(
        "xin", "chafo", "tieesng", "vieejt", "dduwowngf", "nguwowfi", "khoong", "dduwowjc", "nghieeng",
        "the", "windows", "this", "is", "a", "test", "pass", "mays", "of", "with", "google", "user",
        "toois", "nay", "ddi", "hocj", "khooong", "ww", "dd", "aaa", "thuowr", "quas", "gias", "vui",
    )

    internal fun run() {
        for (contextual in booleanArrayOf(false, true)) {
            val e = TelexEngine()
            e.liveSpellCheck = true
            e.eagerEnglishRestore = true
            e.contextualEnglish = contextual
            e.retroactiveEnglish = contextual
            e.englishByFrequency = contextual
            for (w in SAMPLE) {
                for (c in w) e.feed(c)
                e.peekCommitText(true, ' ')
                e.commitBoundary(true, ' ')
                e.takeRetroCorrection()
            }
            for (c in "vieejt") e.feed(c)
            e.backspace(); e.backspace()
            e.commitBoundary(true, '.')
            e.reopenLastCommit()
            e.reset()
        }
        runs++
    }
}
