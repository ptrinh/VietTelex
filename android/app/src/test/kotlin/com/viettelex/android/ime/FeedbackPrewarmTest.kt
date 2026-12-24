package com.viettelex.android.ime

import android.view.View
import androidx.test.core.app.ApplicationProvider
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner

/**
 * Làm nóng rung trước phím đầu (12/2026): lấy Vibrator + dựng VibrationEffect từng nằm trong cú chạm ĐẦU
 * của mỗi process (getSystemService + vài binder hỏi khả năng motor) — [Feedback.prewarm] làm sẵn sau khung
 * đầu. Chỉ là cache theo độ mạnh: phím đầu không dựng gì thêm; đổi độ mạnh ⇒ dựng hiệu ứng mới; tắt rung /
 * rung theo hệ thống ⇒ không làm gì (0 chi phí) và bỏ cache.
 */
@RunWith(RobolectricTestRunner::class)
class FeedbackPrewarmTest {
    private val ctx get() = ApplicationProvider.getApplicationContext<android.content.Context>()

    @Test fun offCostsNothing() {
        val f = Feedback(ctx)
        f.prewarm()                                   // rung tắt (mặc định), âm tắt
        assertEquals(0, f.hapticEffectBuilds)
        f.hapticsEnabled = true; f.hapticSystem = true
        f.prewarm()                                   // rung theo hệ thống: không đụng Vibrator
        assertEquals(0, f.hapticEffectBuilds)
    }

    @Test fun firstKeyAfterPrewarmBuildsNothing() {
        val f = Feedback(ctx)
        val v = View(ctx)
        f.hapticsEnabled = true; f.hapticStrength = 60
        f.prewarm()
        val built = f.hapticEffectBuilds
        assertTrue("bấm + nấc dựng sẵn ($built)", built in 1..2)
        f.click(Feedback.LETTER, v); f.tick(v); f.click(Feedback.SPACE, v)
        assertEquals("phím đầu dùng hiệu ứng đã dựng", built, f.hapticEffectBuilds)
        f.prewarm()                                   // lần hiện sau: đã có ⇒ không dựng lại
        assertEquals(built, f.hapticEffectBuilds)
    }

    /** Không prewarm ⇒ phím đầu tự dựng đúng số hiệu ứng đó (cùng kết quả, chỉ muộn hơn). */
    @Test fun withoutPrewarmFirstKeyBuildsTheSame() {
        val a = Feedback(ctx); val b = Feedback(ctx)
        val v = View(ctx)
        for (f in listOf(a, b)) { f.hapticsEnabled = true; f.hapticStrength = 60 }
        a.prewarm()
        b.click(Feedback.LETTER, v); b.tick(v)
        assertEquals(a.hapticEffectBuilds, b.hapticEffectBuilds)
    }

    @Test fun strengthChangeBuildsNewEffectAndOffDropsCache() {
        val f = Feedback(ctx)
        val v = View(ctx)
        f.hapticsEnabled = true; f.hapticStrength = 60
        f.prewarm()
        val built = f.hapticEffectBuilds
        f.hapticStrength = 100                        // độ mạnh mới ⇒ không dùng hiệu ứng cũ
        f.click(Feedback.LETTER, v)
        assertEquals(built + 1, f.hapticEffectBuilds)
        f.hapticsEnabled = false                      // tắt ⇒ bỏ cache; bật lại dựng lại
        f.hapticsEnabled = true
        f.click(Feedback.LETTER, v)
        assertEquals(built + 2, f.hapticEffectBuilds)
    }
}
