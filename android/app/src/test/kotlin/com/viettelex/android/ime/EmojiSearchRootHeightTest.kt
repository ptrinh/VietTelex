package com.viettelex.android.ime

import android.content.Context
import android.text.InputType
import android.view.View
import android.view.ViewGroup
import android.view.inputmethod.EditorInfo
import com.viettelex.keyboard.Keys
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.Robolectric
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.robolectric.android.controller.ServiceController
import org.robolectric.annotation.Config

/**
 * #237 (Android 2.0.4): tắt thanh gợi ý, bấm 😊 rồi 🔍 ⇒ hàng phím đáy nằm đè lên dải nút ⌄/🌐 của hệ thống. Ô tìm
 * emoji không có dải gợi ý làm view phím cao thêm một hàng (#191) nhưng view gốc vẫn cộng vùng phím thường, nên
 * view phím thò ra dưới chỗ được chừa: vào đệm điều hướng (Android 15+), hoặc ra ngoài cửa sổ bàn phím (cũ hơn).
 * IME thật: view gốc phải cao theo, đệm dưới hàng đáy giữ nguyên như bàn chữ.
 */
@RunWith(RobolectricTestRunner::class)
@Config(qualifiers = "w411dp-h891dp-port-xxhdpi")
class EmojiSearchRootHeightTest {
    private var ctrl: ServiceController<VietTelexIME>? = null
    private val prefs get() = RuntimeEnvironment.getApplication().getSharedPreferences(Keys.PREFS, Context.MODE_PRIVATE)

    @After fun tearDown() { ctrl?.destroy(); prefs.edit().clear().commit() }

    private fun <T : View> find(v: View, type: Class<T>): T? {
        if (type.isInstance(v)) return type.cast(v)
        if (v is ViewGroup) for (i in 0 until v.childCount) find(v.getChildAt(i), type)?.let { return it }
        return null
    }

    /** Khung bọc ngoài cùng của input view + view gốc, đã hiện ở một ô chữ thường. */
    private fun show(suggestionBar: Boolean): Pair<View, ImeRootView> {
        prefs.edit().putBoolean(Keys.SHOW_SUGGESTIONS, suggestionBar).commit()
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

    /** Khoảng từ đáy phím thấp nhất tới đáy view gốc (đệm điều hướng + lề hàng đáy). */
    private fun below(root: ImeRootView): Int {
        val kb = root.keyboard
        val lowest = kb.keySpans().maxOf { it[1] }
        return root.height - (kb.top + Math.ceil(lowest).toInt())
    }

    @Test fun withoutSuggestionBarTheRootGrowsWithTheSearchRow() {
        val (outer, root) = show(suggestionBar = false)
        val kb = root.keyboard
        assertEquals("không có dải gợi ý", 0f, root.stripHeightPx(), 0f)
        val lettersKb = kb.height
        val lettersRoot = root.height
        val lettersBelow = below(root)
        assertTrue(lettersBelow >= 0)

        kb.paneSearch()
        pass(outer)
        val row = kb.height - lettersKb
        assertTrue("view phím cao thêm hàng ô tìm (#191)", row > 0)
        assertEquals("view gốc cao thêm đúng hàng đó", lettersRoot + row, root.height)
        assertTrue("view phím nằm trọn trong view gốc", kb.bottom <= root.height)
        // ±1 px: làm tròn chiều cao hai plane.
        assertEquals("đệm dưới hàng đáy như bàn chữ — không tràn vào dải nút hệ thống", lettersBelow.toFloat(), below(root).toFloat(), 1f)

        kb.paneABC()
        pass(outer)
        assertEquals(lettersKb, kb.height)
        assertEquals("về bàn chữ: cao như cũ", lettersRoot, root.height)
    }

    @Test fun withSuggestionBarNothingChangesHeight() {
        val (outer, root) = show(suggestionBar = true)
        val kb = root.keyboard
        assertTrue("ô tìm nằm trên dải gợi ý", root.stripHeightPx() > 0f)
        val lettersKb = kb.height
        val lettersRoot = root.height
        val lettersBelow = below(root)

        kb.paneSearch()
        pass(outer)
        assertEquals(lettersKb, kb.height)
        assertEquals(lettersRoot, root.height)
        assertEquals(lettersBelow, below(root))
    }
}
