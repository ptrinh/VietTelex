package com.viettelex.android.ime

import android.graphics.PointF
import android.os.Looper
import android.text.InputType
import android.view.MotionEvent
import android.view.View
import android.view.ViewGroup
import android.view.inputmethod.EditorInfo
import com.viettelex.keyboard.Key
import com.viettelex.keyboard.Keys
import com.viettelex.keyboard.PlusGate
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.Robolectric
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.robolectric.Shadows.shadowOf
import org.robolectric.android.controller.ServiceController
import org.robolectric.annotation.Config
import java.time.Duration

/**
 * Bấm có chủ đích ([PressGuard]) trên StripView + KeyboardView + IME thật (MotionEvent của NGÓN TAY): nút 📋 không
 * mở khi đang gõ / trượt / chạm mép dưới / chạm phớt; phím ⇧ bỏ chạm phớt mà chữ hoa, Caps Lock vẫn như cũ.
 * = iOS PressGuardTests (phần đường thật). Phần quyết định thuần: keyboard/PressGuardTests ([com.viettelex.keyboard.PressGuard]).
 */
@RunWith(RobolectricTestRunner::class)
@Config(qualifiers = "w411dp-h891dp-port-xxhdpi")
class PressGuardFlowTest {
    private var ctrl: ServiceController<VietTelexIME>? = null
    private val savedPaywall = PlusGate.paywallEnabled
    private val prefs get() = RuntimeEnvironment.getApplication().getSharedPreferences(Keys.PREFS, android.content.Context.MODE_PRIVATE)

    @Before fun setUp() {
        PlusGate.paywallEnabled = false
        prefs.edit().putBoolean(Keys.CLIPBOARD_HISTORY, true).putBoolean(Keys.SHOW_SUGGESTIONS, true).commit()
    }
    @After fun tearDown() {
        ctrl?.destroy()
        prefs.edit().clear().commit()
        PlusGate.paywallEnabled = savedPaywall
    }

    /** Chữ KeyboardView giao (đã theo shift) — không chuyển cho IME: thanh gợi ý trống ⇒ nút 📋 luôn hiện. */
    private class KeyRec(ime: VietTelexIME) : KeyboardView.Listener by ime {
        val letters = StringBuilder()
        override fun onKey(key: Key) { if (key is Key.Letter) letters.append(key.ch) }
    }
    private class StripRec(ime: VietTelexIME) : StripView.Listener by ime {
        var toggles = 0
        override fun onToggleClipboard() { toggles++ }
    }

    private class Views(val kb: KeyboardView, val strip: StripView, val keys: KeyRec, val rec: StripRec)

    private fun views(): Views {
        val c = Robolectric.buildService(VietTelexIME::class.java).create()
        ctrl = c
        val ime = c.get()
        val v = ime.onCreateInputView()
        ime.setInputView(v)
        val frame = v.parent as ViewGroup
        ime.onStartInputView(EditorInfo().apply { inputType = InputType.TYPE_CLASS_TEXT; packageName = "com.example.chat" }, false)
        val r = frame.getChildAt(0)
        val dm = ime.resources.displayMetrics
        r.measure(View.MeasureSpec.makeMeasureSpec(dm.widthPixels, View.MeasureSpec.EXACTLY),
            View.MeasureSpec.makeMeasureSpec(dm.heightPixels, View.MeasureSpec.AT_MOST))
        r.layout(0, 0, r.measuredWidth, r.measuredHeight)
        val root = find(r, ImeRootView::class.java)!!
        val kb = root.keyboard
        val strip = root.strip
        val keys = KeyRec(ime); kb.listener = keys
        val rec = StripRec(ime); strip.listener = rec
        kb.swipeTyping = false
        strip.setExtras(clipButton = true, open = false)
        shadowOf(Looper.getMainLooper()).idleFor(Duration.ofSeconds(1))
        return Views(kb, strip, keys, rec)
    }

    private fun <T : View> find(v: View, type: Class<T>): T? {
        if (type.isInstance(v)) return type.cast(v)
        if (v is ViewGroup) for (i in 0 until v.childCount) find(v.getChildAt(i), type)?.let { return it }
        return null
    }

    private val t0 = 10_000L
    private val normal = 22f
    private val light = 10f
    private class Finger(val p: PointF, var size: Float)
    private val active = LinkedHashMap<Int, Finger>()

    /** Một sự kiện của NGÓN TAY (TOOL_TYPE_FINGER) kèm vùng tiếp xúc (touchMajor) cho mọi ngón đang chạm. */
    private fun send(v: View, action: Int, t: Long, index: Int = 0) {
        val ids = active.keys.toList()
        val props = Array(ids.size) { i -> MotionEvent.PointerProperties().apply { id = ids[i]; toolType = MotionEvent.TOOL_TYPE_FINGER } }
        val coords = Array(ids.size) { i ->
            val f = active[ids[i]]!!
            MotionEvent.PointerCoords().apply { x = f.p.x; y = f.p.y; pressure = 1f; size = f.size; touchMajor = f.size; touchMinor = f.size }   // size = touchMajor: máy nào cũng ra cùng một số
        }
        val a = if (action == MotionEvent.ACTION_POINTER_DOWN || action == MotionEvent.ACTION_POINTER_UP)
            action or (index shl MotionEvent.ACTION_POINTER_INDEX_SHIFT) else action
        val e = MotionEvent.obtain(t0, t, a, ids.size, props, coords, 0, 0, 1f, 1f, 0, 0, 0, 0)
        v.dispatchTouchEvent(e)
        e.recycle()
        shadowOf(Looper.getMainLooper()).idle()
    }
    private fun down(v: View, pid: Int, p: PointF, t: Long, size: Float = normal) {
        active[pid] = Finger(PointF(p.x, p.y), size)
        send(v, if (active.size == 1) MotionEvent.ACTION_DOWN else MotionEvent.ACTION_POINTER_DOWN, t, active.keys.indexOf(pid))
    }
    private fun move(v: View, pid: Int, p: PointF, t: Long) {
        active[pid]!!.p.set(p.x, p.y)
        send(v, MotionEvent.ACTION_MOVE, t)
    }
    private fun up(v: View, pid: Int, t: Long) {
        val idx = active.keys.indexOf(pid)
        send(v, if (active.size == 1) MotionEvent.ACTION_UP else MotionEvent.ACTION_POINTER_UP, t, idx)
        active.remove(pid)
    }
    private fun tap(v: View, p: PointF, t: Long, ms: Long = 60, size: Float = normal) { down(v, 0, p, t, size); up(v, 0, t + ms) }
    /** Ngón còn đè thêm [ms]: đồng hồ chạy, hẹn giờ của cổng ⇧ tới hạn. */
    private fun hold(ms: Long) = shadowOf(Looper.getMainLooper()).idleFor(Duration.ofMillis(ms))

    /** Người dùng đã gõ vài phím: vùng tiếp xúc quen 20–24 ⇒ "nhẹ" là dưới ~15. */
    private fun warmContact(kb: KeyboardView) { repeat(6) { kb.contact.add(20.0); kb.contact.add(24.0) } }

    /** Gõ xong bấm 📋 ngay ⇒ không mở; phím còn đè ⇒ không; quá cửa sổ ⇒ mở; bảng đang mở ⇒ bấm là đóng. */
    @Test fun clipboardButtonOpensOnlyOnDeliberatePress() {
        val s = views()
        assertNotNull("nút 📋 phải hiện", s.strip.clipZoneForTest())
        val z = s.strip.clipZoneForTest()!!
        val d = s.strip.resources.displayMetrics.density
        assertTrue("vùng chạm dừng trước mép dưới dải", z.bottom < s.strip.stripPx() - 4 * d)
        val p = PointF(z.centerX(), z.centerY())

        tap(s.kb, s.kb.keyCenter("o")!!, t0)                               // phím nhấc lúc t0 + 60
        tap(s.strip, p, t0 + 160, ms = 120)                                // 100 ms sau phím
        tap(s.strip, p, t0 + 360, ms = 120)                                // 300 ms
        tap(s.strip, p, t0 + 460, ms = 600)                                // bắt đầu trong cửa sổ, nhấc sau
        assertEquals("đang gõ: không mở", 0, s.rec.toggles)

        down(s.kb, 0, s.kb.keyCenter("a")!!, t0 + 5_000)                   // phím còn đè…
        val held = active.remove(0)!!
        tap(s.strip, p, t0 + 9_000, ms = 120)                              // …dù đã lâu sau lần gõ trước
        assertEquals("phím còn đè: không mở", 0, s.rec.toggles)
        active[0] = held
        up(s.kb, 0, t0 + 10_000)
        val t1 = t0 + 10_000

        down(s.strip, 0, p, t1 + 600); move(s.strip, 0, PointF(p.x, s.strip.stripPx() + 30 * d), t1 + 700); up(s.strip, 0, t1 + 800)
        assertEquals("trượt xuống hàng phím: không mở", 0, s.rec.toggles)
        down(s.strip, 0, p, t1 + 900); move(s.strip, 0, PointF(p.x + 14 * d, p.y), t1 + 950); move(s.strip, 0, p, t1 + 1_000); up(s.strip, 0, t1 + 1_050)
        assertEquals("trôi quá 10dp: không mở", 0, s.rec.toggles)
        tap(s.strip, PointF(p.x, (z.bottom + s.strip.stripPx()) / 2), t1 + 1_200, ms = 120)
        assertEquals("mép dưới dải không phải nút", 0, s.rec.toggles)

        tap(s.strip, p, t1 + 2_000, ms = 120)                              // chạm gọn, đã ngừng gõ
        assertEquals(1, s.rec.toggles)

        // Bảng đang mở: nút là nút đóng — ngay sau một phím, mép dưới, chạm rất ngắn đều được.
        s.strip.setExtras(clipButton = true, open = true)
        tap(s.kb, s.kb.keyCenter("o")!!, t1 + 3_000)
        tap(s.strip, PointF(p.x, s.strip.stripPx() - 2 * d), t1 + 3_100, ms = 20, size = light)
        assertEquals(2, s.rec.toggles)
    }

    /** Chạm phớt nút 📋 (20 ms, nhẹ) ngoài cửa sổ đang gõ ⇒ không mở; 150 ms ⇒ mở; TalkBack ⇒ không lọc. */
    @Test fun clipboardGrazeIgnoredAndTalkBackNeverFiltered() {
        val s = views()
        val z = s.strip.clipZoneForTest()!!
        val p = PointF(z.centerX(), z.centerY())
        warmContact(s.kb)
        tap(s.kb, s.kb.keyCenter("o")!!, t0)
        tap(s.strip, p, t0 + 2_000, ms = 20, size = light)
        assertEquals("chạm phớt", 0, s.rec.toggles)
        tap(s.strip, p, t0 + 3_000, ms = 20, size = normal)
        assertEquals("20 ms nhưng tiếp xúc bình thường", 1, s.rec.toggles)
        tap(s.strip, p, t0 + 4_000, ms = 150, size = light)
        assertEquals("150 ms", 2, s.rec.toggles)

        s.strip.assistiveTouch = true                                      // TalkBack: chạm khám phá
        tap(s.kb, s.kb.keyCenter("p")!!, t0 + 5_000)
        tap(s.strip, p, t0 + 5_100, ms = 20, size = light)
        assertEquals("trợ năng không bị lọc", 3, s.rec.toggles)
    }

    /** ⇧: chạm phớt không đổi gì; bấm thật đổi; lăn ⇧ + chữ ra chữ hoa; chạm đôi ra Caps Lock. */
    @Test fun shiftIgnoresGrazeButKeepsCapitalsAndCapsLock() {
        val s = views()
        val kb = s.kb
        val sh = kb.shiftCenter()!!
        warmContact(kb)
        kb.setAutoShift(false)
        assertEquals(KeyboardView.Shift.OFF, kb.shift)

        tap(kb, sh, t0, ms = 20, size = light)                             // chạm phớt
        assertEquals("chạm phớt: shift nguyên", KeyboardView.Shift.OFF, kb.shift)
        assertEquals("chạm phớt không tính là một phím đã gõ", KeyboardView.NEVER_KEY, kb.lastKeyT)

        tap(kb, sh, t0 + 1_000, ms = 20, size = normal)                    // rất ngắn nhưng tiếp xúc bình thường
        assertEquals(KeyboardView.Shift.ON, kb.shift)

        down(kb, 0, sh, t0 + 3_000, light)                                 // 90 ms: hết 40 ms chờ là bật
        assertEquals("còn chờ: chưa đổi", KeyboardView.Shift.ON, kb.shift)
        hold(45)
        assertEquals("đè đủ lâu: bật khi ngón còn đè", KeyboardView.Shift.OFF, kb.shift)
        up(kb, 0, t0 + 3_090)
        assertEquals(KeyboardView.Shift.OFF, kb.shift)

        // Lăn ngón: ⇧ chạm xuống, chữ chạm 20 ms sau (⇧ còn chờ) ⇒ ⇧ bật TRƯỚC chữ ⇒ chữ hoa.
        down(kb, 0, sh, t0 + 5_000, light)
        down(kb, 1, kb.keyCenter("t")!!, t0 + 5_020)
        up(kb, 1, t0 + 5_080); up(kb, 0, t0 + 5_100)
        assertEquals("T", s.keys.letters.toString())
        tap(kb, kb.keyCenter("h")!!, t0 + 5_600)
        assertEquals("⇧ nhả rồi: chữ thường", "Th", s.keys.letters.toString())
        assertEquals(KeyboardView.Shift.OFF, kb.shift)

        // Chạm đôi (hai lần cách nhau 200 ms) ⇒ Caps Lock; chạm phớt chen giữa không tính.
        tap(kb, sh, t0 + 8_000, ms = 80)
        assertEquals(KeyboardView.Shift.ON, kb.shift)
        tap(kb, sh, t0 + 8_100, ms = 20, size = light)                     // phớt
        assertEquals(KeyboardView.Shift.ON, kb.shift)
        tap(kb, sh, t0 + 8_200, ms = 30)
        assertEquals(KeyboardView.Shift.CAPS, kb.shift)
        tap(kb, sh, t0 + 10_000, ms = 80)
        assertEquals("tắt Caps Lock", KeyboardView.Shift.OFF, kb.shift)

        // Phớt rồi bấm thật: viết hoa một lần, không phải Caps Lock.
        tap(kb, sh, t0 + 12_000, ms = 20, size = light)
        tap(kb, sh, t0 + 12_150, ms = 100)
        assertEquals(KeyboardView.Shift.ON, kb.shift)
    }

    /** Máy báo một hằng số cho mọi chạm ⇒ chỉ xét thời lượng: 20 ms bỏ, 90 ms nhận. */
    @Test fun constantContactSizeFallsBackToDuration() {
        val s = views()
        val kb = s.kb
        repeat(12) { kb.contact.add(1.0) }
        assertTrue(!kb.contact.usable)
        kb.setAutoShift(false)
        tap(kb, kb.shiftCenter()!!, t0, ms = 20, size = 1f)
        assertEquals(KeyboardView.Shift.OFF, kb.shift)
        tap(kb, kb.shiftCenter()!!, t0 + 1_000, ms = 90, size = 1f)
        assertEquals(KeyboardView.Shift.ON, kb.shift)
    }

    /** Chạm không phải ngón tay (TalkBack bấm phím, bút, chuột — toolType khác FINGER): ⇧ ngay lúc chạm như cũ. */
    @Test fun nonFingerShiftActsOnTouchDown() {
        val s = views()
        val kb = s.kb
        val sh = kb.shiftCenter()!!
        kb.setAutoShift(false)
        val d = MotionEvent.obtain(t0, t0, MotionEvent.ACTION_DOWN, sh.x, sh.y, 0)
        kb.dispatchTouchEvent(d); d.recycle()
        assertEquals("ngay lúc chạm", KeyboardView.Shift.ON, kb.shift)
        val u = MotionEvent.obtain(t0, t0 + 10, MotionEvent.ACTION_UP, sh.x, sh.y, 0)
        kb.dispatchTouchEvent(u); u.recycle()
        assertEquals(KeyboardView.Shift.ON, kb.shift)
    }
}
