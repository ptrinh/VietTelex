package com.viettelex.android.ime

import android.content.Context
import android.os.Looper
import android.text.InputType
import android.view.inputmethod.EditorInfo
import com.viettelex.keyboard.Key
import com.viettelex.keyboard.KeyboardSession
import com.viettelex.keyboard.Keys
import com.viettelex.keyboard.SyllableLM
import com.viettelex.keyboard.TelexKeyPrior
import org.junit.After
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.Robolectric
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.robolectric.Shadows.shadowOf
import org.robolectric.android.controller.ServiceController

/** Ngữ cảnh câu cho chọn phím trên IME thật: công tắc, ô mật khẩu, đổi ô, ẩn bàn phím. = iOS TouchContextTests. */
@RunWith(RobolectricTestRunner::class)
class TouchContextFlowTest {
    private var ctrl: ServiceController<VietTelexIME>? = null
    private val prefs get() = RuntimeEnvironment.getApplication().getSharedPreferences(Keys.PREFS, Context.MODE_PRIVATE)

    @After fun tearDown() { ctrl?.destroy(); prefs.edit().clear().commit() }

    private fun start(): VietTelexIME {
        val c = Robolectric.buildService(VietTelexIME::class.java).create()
        ctrl = c
        val ime = c.get()
        ime.testPort = FakeEditor("")
        ime.setInputView(ime.onCreateInputView())
        TelexKeyPrior.warmUp()
        SyllableLM.shared                      // như khi thanh gợi ý đã chạy
        return ime
    }
    private fun field(ime: VietTelexIME, type: Int) {
        ime.onStartInputView(EditorInfo().apply { inputType = type; packageName = "com.example.chat" }, false)
        shadowOf(Looper.getMainLooper()).idleFor(java.time.Duration.ofSeconds(1))
    }
    private fun session(ime: VietTelexIME) = VietTelexIME::class.java.getDeclaredField("session")
        .apply { isAccessible = true }.get(ime) as KeyboardSession
    private fun type(ime: VietTelexIME, s: String) { for (c in s) ime.onKey(if (c == ' ') Key.Space else Key.Letter(c)) }
    /** Chờ lượt soạn nền (luồng vt-suggest thật) rồi về main. */
    private fun ready(ime: VietTelexIME): Boolean {
        repeat(200) {
            shadowOf(Looper.getMainLooper()).idle()
            if (session(ime).touchContext != null) return true
            Thread.sleep(10)
        }
        return false
    }

    private val text = InputType.TYPE_CLASS_TEXT
    private val password = text or InputType.TYPE_TEXT_VARIATION_PASSWORD

    @Test fun preparedAfterSpaceAndGoneInNextField() {
        val ime = start()
        field(ime, text)
        assertNull(session(ime).touchContext)
        type(ime, "muaf ")
        org.junit.Assert.assertTrue("soạn xong ở nền", ready(ime))
        field(ime, text)
        assertNull("ô mới", session(ime).touchContext)
    }

    @Test fun passwordFieldAndSwitchOffHaveNone() {
        val ime = start()
        field(ime, password)
        assertNull("ô mật khẩu: không cả đối tượng", session(ime).sentenceContext)
        field(ime, text)
        assertNotNull(session(ime).sentenceContext)
        ctrl?.destroy(); ctrl = null
        prefs.edit().putBoolean("smartTouch", false).commit()
        val off = start()
        field(off, text)
        assertNull("tắt ⇒ 0 việc, 0 RAM", session(off).sentenceContext)
        type(off, "muaf ")
        assertNull(session(off).touchContext)
    }
}
