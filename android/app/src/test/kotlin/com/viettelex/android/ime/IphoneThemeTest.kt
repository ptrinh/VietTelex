package com.viettelex.android.ime

import android.graphics.Bitmap
import android.graphics.Canvas
import android.text.InputType
import android.view.View
import android.view.ViewGroup
import android.view.inputmethod.EditorInfo
import com.viettelex.keyboard.KeyboardTheme
import com.viettelex.keyboard.Keys
import com.viettelex.keyboard.PlusGate
import com.viettelex.keyboard.ThemeSettings
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.Robolectric
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode
import org.robolectric.android.controller.ServiceController
import java.io.File

/**
 * Theme "Kiểu iPhone" (issue #193) trên IME thật (Robolectric, đồ hoạ native): chưa mua Plus vẫn vẽ đúng màu phím chữ
 * theo sáng/tối hệ thống, không mang gì của theme đặc biệt; ảnh chụp sáng / tối cho chủ repo xem
 * (/Users/ptrinh/Downloads/Temp/issue193/ — chỉ khi thư mục có sẵn).
 */
@RunWith(RobolectricTestRunner::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(qualifiers = "w411dp-h891dp-port-xxhdpi")
class IphoneThemeTest {
    private var ctrl: ServiceController<VietTelexIME>? = null
    private val savedPaywall = PlusGate.paywallEnabled

    @Before fun setUp() { PlusGate.paywallEnabled = true }   // theme miễn phí: vẽ đúng cả khi chưa mua Plus
    @After fun tearDown() {
        ctrl?.destroy()
        RuntimeEnvironment.getApplication().getSharedPreferences(Keys.PREFS, android.content.Context.MODE_PRIVATE)
            .edit().clear().commit()
        RuntimeEnvironment.setQualifiers("+notnight")
        PlusGate.paywallEnabled = savedPaywall
    }

    private fun start(): VietTelexIME {
        ctrl?.destroy()
        val ctx = RuntimeEnvironment.getApplication()
        ctx.getSharedPreferences(Keys.PREFS, android.content.Context.MODE_PRIVATE).edit()
            .putString(Keys.KEYBOARD_THEME, KeyboardTheme.IPHONE.id).commit()
        val c = Robolectric.buildService(VietTelexIME::class.java).create()
        ctrl = c
        return c.get()
    }

    private fun show(ime: VietTelexIME): View {
        val v = ime.onCreateInputView()
        ime.setInputView(v)
        val frame = v.parent as ViewGroup
        ime.onStartInputView(EditorInfo().apply { inputType = InputType.TYPE_CLASS_TEXT; packageName = "com.example.chat" }, false)
        val r = frame.getChildAt(0)
        val dm = ime.resources.displayMetrics
        r.measure(View.MeasureSpec.makeMeasureSpec(dm.widthPixels, View.MeasureSpec.EXACTLY),
            View.MeasureSpec.makeMeasureSpec(dm.heightPixels, View.MeasureSpec.AT_MOST))
        r.layout(0, 0, r.measuredWidth, r.measuredHeight)
        return r
    }

    private fun <T : View> find(v: View, type: Class<T>): T? {
        if (type.isInstance(v)) return type.cast(v)
        if (v is ViewGroup) for (i in 0 until v.childCount) find(v.getChildAt(i), type)?.let { return it }
        return null
    }

    @Test fun drawsIphonePaletteInLightAndDark() {
        val dir = File("/Users/ptrinh/Downloads/Temp/issue193")
        for (night in listOf(false, true)) {
            RuntimeEnvironment.setQualifiers(if (night) "+night" else "+notnight")
            val ime = start()
            val r = show(ime)
            val kb = find(r, KeyboardView::class.java)!!
            val theme = ImeTheme(ime, ThemeSettings.load { ime.getSharedPreferences(Keys.PREFS, 0).all[it] })
            val want = KeyboardTheme.IPHONE.palette(night)!!
            assertEquals("night=$night", want.keyFill, theme.keyFill)
            assertFalse(theme.pixelKeys)
            val bmp = Bitmap.createBitmap(kb.width, kb.height, Bitmap.Config.ARGB_8888)
            kb.draw(Canvas(bmp))
            // Cạnh chữ "q" (lệch trái 10 dp khỏi tâm) = màu phím chữ của theme.
            val q = kb.keyCenter("q")!!
            val x = q.x.toInt() - (10 * ime.resources.displayMetrics.density).toInt()
            assertEquals("night=$night", want.keyFill, bmp.getPixel(x, q.y.toInt()))
            if (dir.isDirectory) {
                // Ảnh xem trước: chạm giữ "g" để thấy cả bong bóng phím.
                kb.keyCenter("g")?.let { p ->
                    val t = android.os.SystemClock.uptimeMillis()
                    kb.dispatchTouchEvent(android.view.MotionEvent.obtain(t, t, android.view.MotionEvent.ACTION_DOWN, p.x, p.y, 0))
                }
                val shot = Bitmap.createBitmap(r.width, r.height, Bitmap.Config.ARGB_8888)
                r.draw(Canvas(shot))
                File(dir, if (night) "iphone-theme-dark.png" else "iphone-theme-light.png").outputStream()
                    .use { shot.compress(Bitmap.CompressFormat.PNG, 100, it) }
            }
        }
    }
}
