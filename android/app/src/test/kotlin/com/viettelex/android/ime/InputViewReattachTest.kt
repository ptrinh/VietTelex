package com.viettelex.android.ime

import android.content.res.Configuration
import android.view.View
import android.view.ViewGroup
import org.junit.After
import org.junit.Assert.assertNotNull
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.Robolectric
import org.robolectric.RobolectricTestRunner
import org.robolectric.android.controller.ServiceController
import org.robolectric.annotation.Config

/**
 * #192 (03/12/2026, từ 1.6.34): bàn phím được gọi nhưng vùng phím trống cho tới khi đổi sang bàn phím
 * khác rồi đổi lại. Máy đổi cấu hình (xoay, sáng/tối, cỡ chữ…) ⇒ hệ thống dựng lại toàn bộ cửa sổ IME
 * (khung mInputFrame MỚI) rồi gọi setInputView(onCreateInputView()); khung bọc [ImeHeadroomHost] vẫn
 * nằm trong khung CŨ nên trước đây bị bỏ qua, khung mới rỗng.
 */
@RunWith(RobolectricTestRunner::class)
@Config(qualifiers = "w411dp-h891dp-port-xxhdpi")
class InputViewReattachTest {
    private var ctrl: ServiceController<VietTelexIME>? = null
    @After fun tearDown() { ctrl?.destroy() }

    private fun <T : View> find(v: View, type: Class<T>): T? {
        if (type.isInstance(v)) return type.cast(v)
        if (v is ViewGroup) for (i in 0 until v.childCount) find(v.getChildAt(i), type)?.let { return it }
        return null
    }

    private fun keyboardInWindow(ime: VietTelexIME) = find(ime.window.window!!.decorView, ImeRootView::class.java)

    @Test fun keyboardIsBackInTheWindowAfterConfigurationChange() {
        val c = Robolectric.buildService(VietTelexIME::class.java).create()
        ctrl = c
        val ime = c.get()
        ime.setInputView(ime.onCreateInputView())
        assertNotNull("lần đầu: bàn phím nằm trong cửa sổ IME", keyboardInWindow(ime))

        val night = Configuration(ime.resources.configuration).apply {
            uiMode = (uiMode and Configuration.UI_MODE_NIGHT_MASK.inv()) or Configuration.UI_MODE_NIGHT_YES
            orientation = Configuration.ORIENTATION_LANDSCAPE
        }
        ime.onConfigurationChanged(night)                 // hệ thống dựng lại cửa sổ (initViews)
        ime.setInputView(ime.onCreateInputView())         // …rồi xin lại input view (updateInputViewShown)
        assertNotNull("sau khi đổi cấu hình: bàn phím phải nằm trong cửa sổ MỚI", keyboardInWindow(ime))
    }

    @Test fun rebuildingTwiceKeepsOneKeyboard() {
        val c = Robolectric.buildService(VietTelexIME::class.java).create()
        ctrl = c
        val ime = c.get()
        ime.setInputView(ime.onCreateInputView())
        val second = ime.onCreateInputView()
        ime.setInputView(second)
        assertNotNull(keyboardInWindow(ime))
        org.junit.Assert.assertSame("dựng lại ⇒ cửa sổ giữ đúng view mới", second, keyboardInWindow(ime))
    }
}
