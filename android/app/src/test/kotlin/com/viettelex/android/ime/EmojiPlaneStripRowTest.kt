package com.viettelex.android.ime

import android.content.Context
import android.os.SystemClock
import android.text.InputType
import android.view.MotionEvent
import android.view.View
import android.view.ViewGroup
import android.view.inputmethod.EditorInfo
import com.viettelex.keyboard.Keys
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.Robolectric
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.robolectric.android.controller.ServiceController
import org.robolectric.annotation.Config

/**
 * #238 (Android 2.0.5): bật thanh gợi ý (hoặc "Giữ thanh công cụ") rồi mở bảng emoji ⇒ phía trên ô "Tìm emoji" còn
 * nguyên một hàng của dải gợi ý chỉ có ← và 📋 — mất một hàng emoji. Giờ dải đó LÀ hàng ô tìm (ô tìm + 📋), bảng emoji
 * bỏ hàng ô tìm riêng, lưới lấy chỗ; bàn phím KHÔNG đổi chiều cao ở cả ba bảng chữ / emoji / tìm emoji (#237 không
 * quay lại), ô tìm ở nguyên một chỗ khi chạm vào. Về bàn chữ: phím ABC ở hàng category. IME thật.
 */
@RunWith(RobolectricTestRunner::class)
@Config(qualifiers = "w411dp-h891dp-port-xxhdpi")
class EmojiPlaneStripRowTest {
    private var ctrl: ServiceController<VietTelexIME>? = null
    private val prefs get() = RuntimeEnvironment.getApplication().getSharedPreferences(Keys.PREFS, Context.MODE_PRIVATE)

    @After fun tearDown() { ctrl?.destroy(); prefs.edit().clear().commit() }

    private fun <T : View> find(v: View, type: Class<T>): T? {
        if (type.isInstance(v)) return type.cast(v)
        if (v is ViewGroup) for (i in 0 until v.childCount) find(v.getChildAt(i), type)?.let { return it }
        return null
    }

    /** Khung bọc ngoài cùng của input view + view gốc, đã hiện ở một ô chữ thường. */
    private fun show(suggestionBar: Boolean, keepToolStrip: Boolean = false): Pair<View, ImeRootView> {
        prefs.edit().putBoolean(Keys.SHOW_SUGGESTIONS, suggestionBar).putBoolean(Keys.KEEP_TOOL_STRIP, keepToolStrip).commit()
        val c = Robolectric.buildService(VietTelexIME::class.java).create()
        ctrl = c
        val ime = c.get()
        val v = ime.onCreateInputView()
        ime.setInputView(v)
        val frame = v.parent as ViewGroup
        ime.onStartInputView(EditorInfo().apply { inputType = InputType.TYPE_CLASS_TEXT; packageName = "com.example.chat" }, false)
        val outer = frame.getChildAt(0)
        pass(outer)
        return outer to find(outer, ImeRootView::class.java)!!
    }

    private fun pass(outer: View) {
        val dm = outer.resources.displayMetrics
        outer.measure(View.MeasureSpec.makeMeasureSpec(dm.widthPixels, View.MeasureSpec.EXACTLY),
            View.MeasureSpec.makeMeasureSpec(dm.heightPixels, View.MeasureSpec.AT_MOST))
        outer.layout(0, 0, outer.measuredWidth, outer.measuredHeight)
    }

    private fun tap(v: View, x: Float, y: Float) {
        val t = SystemClock.uptimeMillis()
        val d = MotionEvent.obtain(t, t, MotionEvent.ACTION_DOWN, x, y, 0)
        v.dispatchTouchEvent(d); d.recycle()
        val u = MotionEvent.obtain(t, t + 60, MotionEvent.ACTION_UP, x, y, 0)
        v.dispatchTouchEvent(u); u.recycle()
    }

    /** Dải gợi ý đang giữ chỗ: mở bảng emoji, chạm ô tìm trên dải, quay lại, bấm ABC — chiều cao không đổi lần nào. */
    private fun stripHostsTheSearchRow(outer: View, root: ImeRootView) {
        val kb = root.keyboard
        val strip = root.strip
        val d = outer.resources.displayMetrics.density
        val stripH = root.stripHeightPx()
        assertTrue("dải gợi ý đang giữ chỗ", stripH > 0f)
        val lettersKb = kb.height
        val lettersRoot = root.height
        assertFalse(strip.emojiRowForTest)

        kb.setPlane(Plane.EMOJI)
        pass(outer)
        assertEquals("bảng emoji: view phím cao như bàn chữ", lettersKb, kb.height)
        assertEquals("bảng emoji: bàn phím cao như bàn chữ", lettersRoot, root.height)
        assertEquals("dải không co / giãn", stripH, root.stripHeightPx(), 0f)
        assertTrue("dải là hàng ô tìm của bảng emoji", strip.emojiRowForTest)
        assertEquals("bảng emoji không còn hàng ô tìm riêng (không có hàng thừa)", 0f, kb.emojiPane.searchBarHeightPx, 0f)
        assertTrue("lưới lấy chỗ hàng đó: ${kb.emojiPane.gridRows} hàng", kb.emojiPane.gridRows >= 4)

        // Mép trái dải từng là ← (về bàn chữ): giờ cả dải trừ ô 📋 là ô tìm ⇒ sang plane tìm, không về chữ.
        tap(strip, 10 * d, stripH / 2)
        assertEquals(Plane.EMOJI_SEARCH, kb.plane)
        pass(outer)
        assertFalse("plane tìm: dải vẽ ô tìm đang gõ", strip.emojiRowForTest)
        assertEquals(lettersKb, kb.height)
        assertEquals("plane tìm: bàn phím vẫn cao như cũ (#237)", lettersRoot, root.height)

        kb.setPlane(Plane.EMOJI)
        pass(outer)
        assertTrue(strip.emojiRowForTest)
        assertEquals(lettersRoot, root.height)

        // Giữa dải cũng là ô tìm.
        tap(strip, strip.width / 2f, stripH / 2)
        assertEquals(Plane.EMOJI_SEARCH, kb.plane)
        kb.setPlane(Plane.EMOJI)
        pass(outer)

        // Lối về bàn chữ: phím ABC ở góc trái hàng category của bảng emoji.
        tap(kb, 20 * d, kb.height - 12 * d)
        assertEquals(Plane.LETTERS, kb.plane)
        pass(outer)
        assertFalse(strip.emojiRowForTest)
        assertEquals(lettersKb, kb.height)
        assertEquals(lettersRoot, root.height)
    }

    @Test fun withSuggestionBarTheStripIsTheEmojiSearchRow() {
        val (outer, root) = show(suggestionBar = true)
        stripHostsTheSearchRow(outer, root)
    }

    /** Tắt gợi ý nhưng bật "Giữ thanh công cụ" (#201): dải vẫn giữ chỗ ⇒ cũng là hàng ô tìm. */
    @Test fun withKeptToolStripTheStripIsTheEmojiSearchRow() {
        val (outer, root) = show(suggestionBar = false, keepToolStrip = true)
        stripHostsTheSearchRow(outer, root)
    }

    /** Không có dải gợi ý: bảng emoji tự vẽ ô tìm như cũ, bàn phím cao như bàn chữ. */
    @Test fun withoutStripTheEmojiPaneKeepsItsOwnSearchRow() {
        val (outer, root) = show(suggestionBar = false)
        val kb = root.keyboard
        assertEquals(0f, root.stripHeightPx(), 0f)
        val lettersKb = kb.height
        val lettersRoot = root.height

        kb.setPlane(Plane.EMOJI)
        pass(outer)
        assertFalse(root.strip.emojiRowForTest)
        assertTrue("ô tìm là hàng trên của bảng emoji", kb.emojiPane.searchBarHeightPx > 0f)
        assertEquals(lettersKb, kb.height)
        assertEquals(lettersRoot, root.height)

        // Chạm ô tìm của bảng ⇒ plane tìm (cao thêm một hàng — EmojiSearchRootHeightTest); ABC về chữ: cao như cũ.
        val d = outer.resources.displayMetrics.density
        tap(kb, kb.width / 2f, kb.emojiPane.searchBarHeightPx / 2)
        assertEquals(Plane.EMOJI_SEARCH, kb.plane)
        kb.setPlane(Plane.EMOJI)
        pass(outer)
        tap(kb, 20 * d, kb.height - 12 * d)
        assertEquals(Plane.LETTERS, kb.plane)
        pass(outer)
        assertEquals(lettersRoot, root.height)
    }
}
