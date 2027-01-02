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
 * mở khi đang gõ / trượt / chạm mép dưới / chạm phớt; các nút khác trên dải (☰, con trỏ, 🎤, 😊 / Dịch, ⌄, nhân vật)
 * cùng luật, ô gợi ý thì không lọc; phím ⇧ bỏ chạm phớt mà chữ hoa, Caps Lock vẫn như cũ.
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
        /** Các lệnh của những nút khác trên dải, theo thứ tự nhận (không chuyển cho IME). */
        val fired = ArrayList<String>()
        var holdOpens = true
        override fun onToggleClipboard() { toggles++ }
        override fun onToggleTemplates() { fired += "menu" }
        override fun onToggleEditPanel() { fired += "edit" }
        override fun onToggleOneHand() { fired += "oneHand" }
        override fun onVoiceInput() { fired += "mic" }
        override fun onEmojiButton() { fired += "emoji" }
        override fun onTranslateButton() { fired += "translate" }
        override fun onBuddyTickle() { fired += "buddy" }
        override fun onDismissKeyboard() { fired += "dismiss" }
        override fun onStripGear(manageTemplates: Boolean) { fired += "gear" }
        override fun onStripClear() { fired += "clear" }
        override fun onSuggestion(item: String) { fired += "suggest:$item" }
        override fun onEmojiButtonHold(anchorCx: Float, anchorTop: Float, anchorBottom: Float, x: Float, y: Float): Boolean {
            fired += "emojiHold"; return holdOpens
        }
        override fun onEmojiButtonHoldMove(x: Float, y: Float) { fired += "holdMove" }
        override fun onEmojiButtonHoldEnd(cancel: Boolean) { fired += "holdEnd" }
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
        kb.shiftGateHeldForTest()                                          // hẹn giờ 40 ms tới hạn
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

    /**
     * #233: ngón còn đè ⇧ (cài đặt "Giữ Shift để gõ số và ký hiệu" tắt ⇒ không ra ký tự phụ) thì chữ nào cũng
     * hoa — trước đây chỉ chữ đầu ("Ab"). Nhả ⇒ tắt, chữ kế thường; lần chạm ⇧ ngay sau không thành Caps Lock.
     */
    @Test fun heldShiftCapitalisesEveryLetter() {
        val s = views()
        val kb = s.kb
        val sh = kb.shiftCenter()!!
        warmContact(kb)
        kb.setShiftAlternates(emptyMap())
        kb.setAutoShift(false)

        down(kb, 0, sh, t0)
        kb.shiftGateHeldForTest()                                          // hết 40 ms chờ: ⇧ bật khi ngón còn đè
        assertEquals(KeyboardView.Shift.ON, kb.shift)
        tap1(kb, "a", t0 + 400)
        assertEquals("ngón còn đè ⇧: một-lần không nhả sau chữ", KeyboardView.Shift.ON, kb.shift)
        kb.setAutoShift(false)                                             // IME: giữa từ ⇒ hạ shift — không hạ lúc đang giữ
        assertEquals(KeyboardView.Shift.ON, kb.shift)
        tap1(kb, "b", t0 + 600); tap1(kb, "c", t0 + 800)
        up(kb, 0, t0 + 1_000)
        assertEquals("ABC", s.keys.letters.toString())
        assertEquals("nhả ⇧ sau khi gõ chữ: tắt", KeyboardView.Shift.OFF, kb.shift)
        tap(kb, kb.keyCenter("d")!!, t0 + 1_500)
        assertEquals("ABCd", s.keys.letters.toString())

        // Chạm ⇧ ngay sau lần giữ (< 300 ms): viết hoa một lần, không phải Caps Lock; chạm thì vẫn một lần.
        tap(kb, sh, t0 + 1_600, ms = 80)
        assertEquals(KeyboardView.Shift.ON, kb.shift)
        tap(kb, kb.keyCenter("e")!!, t0 + 2_000); tap(kb, kb.keyCenter("f")!!, t0 + 2_200)
        assertEquals("ABCdEf", s.keys.letters.toString())

        // Đầu câu (viết hoa tự động bật): GIỮ ⇧ gõ vẫn hoa dù cú chạm ⇧ đã tắt viết hoa đầu câu.
        kb.setAutoShift(true)
        down(kb, 0, sh, t0 + 5_000)
        kb.shiftGateHeldForTest()
        assertEquals(KeyboardView.Shift.OFF, kb.shift)
        tap1(kb, "o", t0 + 5_400); tap1(kb, "k", t0 + 5_600)
        up(kb, 0, t0 + 6_000)
        assertEquals("ABCdEfOK", s.keys.letters.toString())
        assertEquals(KeyboardView.Shift.OFF, kb.shift)

        // Giữ ⇧ mà không gõ gì: như chạm — một-lần còn nguyên.
        down(kb, 0, sh, t0 + 9_000); kb.shiftGateHeldForTest(); up(kb, 0, t0 + 9_800)
        assertEquals(KeyboardView.Shift.ON, kb.shift)
    }
    /** Ngón thứ hai (pid 1) chạm + nhấc phím chữ trong lúc pid 0 còn đè. */
    private fun tap1(kb: KeyboardView, label: String, t: Long) { down(kb, 1, kb.keyCenter(label)!!, t); up(kb, 1, t + 60) }

    // MARK: các nút khác trên dải — ☰, con trỏ, 🎤, 😊 / Dịch, ⌄, nhân vật

    /** Dải có đủ sáu nút được lọc (ngoài 📋): ☰, con trỏ, 🎤, 😊, ⌄, ô nhân vật. */
    private fun allButtons(translate: Boolean = false): Views {
        val s = views()
        s.strip.configure(enabled = true, templatesEnabled = true, emojiButton = true, translateButton = translate,
            dismissButton = true)
        s.strip.setVoiceButton(true)
        s.strip.buddyDp = 34f
        s.strip.oneHandAvailable = true
        shadowOf(Looper.getMainLooper()).idle()
        return s
    }
    private val names = listOf("menu", "edit", "mic", "emoji", "dismiss", "buddy")
    private fun center(s: Views, name: String): PointF =
        s.strip.buttonCenterForTest(name) ?: throw AssertionError("nút $name không hiện")

    /** Mỗi nút: gõ xong bấm ngay ⇒ bỏ; còn phím đè ⇒ bỏ; trượt quá 10 dp ⇒ bỏ; chạm phớt ⇒ bỏ; bấm gọn ⇒ làm việc. */
    @Test fun otherStripButtonsActOnlyOnDeliberatePress() {
        val s = allButtons()
        warmContact(s.kb)
        deliberateOnly(s, names)
    }

    /**
     * #239: bảng ☰ mở ⇒ ⚙️ lên dải (trái 🎤), con trỏ / 🎤 hiện lại — nút mới và nút dời chỗ cùng luật với nút bên
     * cạnh. (☰ lúc này là nút đóng bảng, không lọc — [buttonThatClosesAnOpenPanelIsNeverFiltered].)
     */
    @Test fun openMenuStripButtonsActOnlyOnDeliberatePress() {
        val s = allButtons()
        s.strip.menuToolsOnStrip = true
        s.strip.setPlane(Plane.TEMPLATES)
        shadowOf(Looper.getMainLooper()).idle()
        warmContact(s.kb)
        val gear = center(s, "gear")
        assertTrue("⚙️ nằm trái 🎤", gear.x < center(s, "mic").x)
        // 🗑 (xoá sạch ô, không hoàn tác được) lên dải lúc bảng mở: càng phải chỉ nhận cú bấm có chủ đích.
        deliberateOnly(s, listOf("clear", "gear", "mic", "edit", "emoji", "dismiss", "buddy"))
        // 📋 hiện lại cạnh 🎤: vẫn luật riêng của nó (đang gõ thì bỏ, bấm gọn thì mở).
        val z = s.strip.clipZoneForTest()!!
        val p = PointF(z.centerX(), z.centerY())
        val t = t0 + 600_000
        tap(s.kb, s.kb.keyCenter("o")!!, t)
        tap(s.strip, p, t + 160, ms = 120)
        assertEquals(0, s.rec.toggles)
        tap(s.strip, p, t + 5_000, ms = 120)
        assertEquals(1, s.rec.toggles)
    }

    /**
     * #239: "Thanh gợi ý" tắt + "Giữ thanh công cụ" — các nút chia đều bề ngang, thêm ⚙️: nút nào cũng vẫn chỉ nhận
     * cú bấm có chủ đích, 📋 vẫn dừng trước mép dưới dải.
     */
    @Test fun evenlySpreadStripButtonsActOnlyOnDeliberatePress() {
        val s = allButtons()
        s.strip.buttonsOnly = true
        shadowOf(Looper.getMainLooper()).idle()
        assertTrue(s.strip.evenForTest)
        warmContact(s.kb)
        deliberateOnly(s, names + "gear")
        val d = s.strip.resources.displayMetrics.density
        val z = s.strip.clipZoneForTest()!!
        assertTrue("ô 📋 không hẹp hơn 40 dp", z.width() >= 40 * d - 0.5f)
        assertTrue("vùng chạm 📋 dừng trước mép dưới dải", z.bottom < s.strip.stripPx() - 4 * d)
        val p = PointF(z.centerX(), z.centerY())
        val t = t0 + 600_000
        tap(s.kb, s.kb.keyCenter("o")!!, t)
        tap(s.strip, p, t + 160, ms = 120)
        assertEquals("đang gõ: không mở", 0, s.rec.toggles)
        tap(s.strip, PointF(p.x, (z.bottom + s.strip.stripPx()) / 2), t + 5_000, ms = 120)
        assertEquals("mép dưới dải không phải nút", 0, s.rec.toggles)
        tap(s.strip, p, t + 6_000, ms = 120)
        assertEquals(1, s.rec.toggles)
    }

    /** Từng nút trong [names]: đang gõ / còn phím đè / trôi quá 10 dp / chạm phớt / phím gõ giữa chừng ⇒ bỏ; bấm gọn ⇒ làm việc. */
    private fun deliberateOnly(s: Views, names: List<String>) {
        val d = s.strip.resources.displayMetrics.density
        var t = t0
        for (name in names) {
            val p = center(s, name)
            tap(s.kb, s.kb.keyCenter("o")!!, t)                            // phím nhấc lúc t + 60
            tap(s.strip, p, t + 160, ms = 120)                             // 100 ms sau phím
            tap(s.strip, p, t + 460, ms = 600)                             // bắt đầu trong cửa sổ, nhấc sau
            assertEquals("$name: đang gõ thì bỏ", emptyList<String>(), s.rec.fired)

            down(s.kb, 0, s.kb.keyCenter("a")!!, t + 5_000)                // phím còn đè
            val held = active.remove(0)!!
            tap(s.strip, p, t + 9_000, ms = 120)
            assertEquals("$name: phím còn đè thì bỏ", emptyList<String>(), s.rec.fired)
            active[0] = held
            up(s.kb, 0, t + 10_000)
            t += 10_000

            down(s.strip, 0, p, t + 600); move(s.strip, 0, PointF(p.x, p.y - 14 * d), t + 650); move(s.strip, 0, p, t + 700); up(s.strip, 0, t + 750)
            assertEquals("$name: trôi quá 10 dp thì bỏ (trước đây 40 dp)", emptyList<String>(), s.rec.fired)
            tap(s.strip, p, t + 1_500, ms = 20, size = light)
            assertEquals("$name: chạm phớt thì bỏ", emptyList<String>(), s.rec.fired)

            down(s.strip, 0, p, t + 2_000)                                 // phím gõ giữa lúc bấm nút
            val onStrip = active.remove(0)!!
            tap(s.kb, s.kb.keyCenter("o")!!, t + 2_050)
            active[0] = onStrip
            up(s.strip, 0, t + 2_200)
            assertEquals("$name: phím gõ giữa lúc bấm thì bỏ", emptyList<String>(), s.rec.fired)

            tap(s.strip, p, t + 3_000, ms = 120)                           // bấm gọn, đã ngừng gõ
            assertEquals("$name: bấm gọn", listOf(name), s.rec.fired)
            tap(s.strip, p, t + 4_000, ms = 20, size = normal)             // rất ngắn nhưng tiếp xúc bình thường
            assertEquals("$name: 20 ms tiếp xúc bình thường", listOf(name, name), s.rec.fired)
            s.rec.fired.clear()
            t += 20_000
        }
    }

    /** Nút đang là lối ra của bảng đang mở (☰ ở bảng mẫu câu, con trỏ ở bảng sửa văn bản): không lọc gì. */
    @Test fun buttonThatClosesAnOpenPanelIsNeverFiltered() {
        val s = allButtons()
        warmContact(s.kb)
        tap(s.kb, s.kb.keyCenter("o")!!, t0)
        s.strip.setPlane(Plane.TEMPLATES)
        tap(s.strip, center(s, "menu"), t0 + 100, ms = 20, size = light)   // ngay sau phím, chạm phớt
        assertEquals(listOf("menu"), s.rec.fired)
        s.strip.setPlane(Plane.EDIT)
        tap(s.strip, center(s, "edit"), t0 + 200, ms = 20, size = light)
        assertEquals(listOf("menu", "edit"), s.rec.fired)
        s.strip.setPlane(Plane.LETTERS)
        tap(s.strip, center(s, "menu"), t0 + 300, ms = 120)                // bảng đóng: lại lọc
        assertEquals(listOf("menu", "edit"), s.rec.fired)
    }

    /** TalkBack (chạm khám phá) và chạm không phải ngón tay: không nút nào bị lọc. */
    @Test fun otherStripButtonsNeverFilteredForAccessibility() {
        val s = allButtons()
        warmContact(s.kb)
        s.strip.assistiveTouch = true
        var t = t0
        for (name in names) {
            tap(s.kb, s.kb.keyCenter("o")!!, t)
            tap(s.strip, center(s, name), t + 100, ms = 20, size = light)
            t += 1_000
        }
        assertEquals(names, s.rec.fired)
        s.strip.assistiveTouch = false
        s.rec.fired.clear()
        tap(s.kb, s.kb.keyCenter("o")!!, t)
        val p = center(s, "dismiss")                                       // toolType khác FINGER (bút, chuột)
        val dn = MotionEvent.obtain(t, t + 100, MotionEvent.ACTION_DOWN, p.x, p.y, 0)
        s.strip.dispatchTouchEvent(dn); dn.recycle()
        val u = MotionEvent.obtain(t, t + 110, MotionEvent.ACTION_UP, p.x, p.y, 0)
        s.strip.dispatchTouchEvent(u); u.recycle()
        assertEquals(listOf("dismiss"), s.rec.fired)
    }

    /**
     * Giữ lâu (con trỏ = một tay, 😊 = menu): bắt đầu lúc đang gõ ⇒ không có; có phím gõ trong lúc giữ ⇒ bỏ cả
     * giữ lâu lẫn chạm; giữ có chủ đích ⇒ như cũ, và menu 😊 vẫn nhận trượt ngón xa hơn 10 dp sau khi mở.
     */
    @Test fun longPressFollowsTheTypingGuard() {
        val s = allButtons()
        val d = s.strip.resources.displayMetrics.density
        var t = t0
        for ((name, held) in listOf("edit" to "oneHand", "emoji" to "emojiHold")) {
            val p = center(s, name)
            s.rec.fired.clear()
            tap(s.kb, s.kb.keyCenter("o")!!, t)
            down(s.strip, 0, p, t + 200)                                   // đang gõ
            s.strip.longPressForTest()
            up(s.strip, 0, t + 800)
            assertEquals("$name: bắt đầu lúc đang gõ", emptyList<String>(), s.rec.fired)

            down(s.strip, 0, p, t + 2_000)                                 // giữ, rồi một phím gõ giữa chừng
            val onStrip = active.remove(0)!!
            tap(s.kb, s.kb.keyCenter("o")!!, t + 2_100)
            active[0] = onStrip
            s.strip.longPressForTest()
            up(s.strip, 0, t + 2_600)
            assertEquals("$name: phím gõ trong lúc giữ", emptyList<String>(), s.rec.fired)

            down(s.strip, 0, p, t + 4_000)                                 // giữ có chủ đích
            s.strip.longPressForTest()
            assertEquals(listOf(held), s.rec.fired)
            if (name == "emoji") {
                move(s.strip, 0, PointF(p.x - 60 * d, p.y - 40 * d), t + 4_600)
                assertEquals("menu giữ 😊: trượt ngón để chọn", listOf(held, "holdMove"), s.rec.fired)
            }
            up(s.strip, 0, t + 4_700)
            assertEquals("giữ lâu xong thì nhấc không thành chạm",
                if (name == "emoji") listOf(held, "holdMove", "holdEnd") else listOf(held), s.rec.fired)
            t += 20_000
        }
    }

    /** Nút Dịch: tên đích riêng, cùng luật. */
    @Test fun translateButtonIsGuardedToo() {
        val s = allButtons(translate = true)
        val p = center(s, "translate")
        tap(s.kb, s.kb.keyCenter("o")!!, t0)
        tap(s.strip, p, t0 + 200, ms = 120)
        assertEquals(emptyList<String>(), s.rec.fired)
        tap(s.strip, p, t0 + 2_000, ms = 120)
        assertEquals(listOf("translate"), s.rec.fired)
    }

    /** Ô gợi ý KHÔNG lọc: bấm gợi ý ngay sau khi gõ (trong cửa sổ 500 ms), cả chạm rất ngắn và nhẹ, vẫn nhận. */
    @Test fun suggestionTapRightAfterTypingIsStillAccepted() {
        val s = allButtons()
        warmContact(s.kb)
        s.strip.show(com.viettelex.keyboard.SuggestionSet(nextWords = listOf("một", "hai", "ba")))
        shadowOf(Looper.getMainLooper()).idle()
        val i = (0 until 8).first { s.strip.slotCenterForTest(it) != null }
        val p = s.strip.slotCenterForTest(i)!!
        tap(s.kb, s.kb.keyCenter("o")!!, t0)                               // phím nhấc lúc t0 + 60
        tap(s.strip, p, t0 + 100, ms = 60)
        assertEquals(1, s.rec.fired.count { it.startsWith("suggest:") })
        down(s.kb, 0, s.kb.keyCenter("a")!!, t0 + 1_000)                   // còn phím đè, chạm phớt
        val held = active.remove(0)!!
        tap(s.strip, p, t0 + 1_050, ms = 20, size = light)
        active[0] = held
        up(s.kb, 0, t0 + 1_200)
        assertEquals(2, s.rec.fired.count { it.startsWith("suggest:") })
    }
}
