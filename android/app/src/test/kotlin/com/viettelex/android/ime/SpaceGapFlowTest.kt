package com.viettelex.android.ime

import android.os.Looper
import android.text.InputType
import android.view.MotionEvent
import android.view.View
import android.view.ViewGroup
import android.view.inputmethod.EditorInfo
import com.viettelex.keyboard.Key
import com.viettelex.keyboard.Keys
import com.viettelex.keyboard.PlusGate
import com.viettelex.keyboard.TelexKeyPrior
import org.junit.After
import org.junit.Assert.assertEquals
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

/**
 * Khe trên phím cách ([com.viettelex.keyboard.SpaceGap]) trên KeyboardView + IME thật (MotionEvent): từ đã trọn ⇒
 * dấu cách, mọi trường hợp khác ra chữ như cũ. = iOS SpaceGapTests.
 */
@RunWith(RobolectricTestRunner::class)
@Config(qualifiers = "w411dp-h891dp-port-xxhdpi")
class SpaceGapFlowTest {
    private var ctrl: ServiceController<VietTelexIME>? = null
    private val savedPaywall = PlusGate.paywallEnabled

    @Before fun setUp() { PlusGate.paywallEnabled = false }
    @After fun tearDown() {
        ctrl?.destroy()
        RuntimeEnvironment.getApplication().getSharedPreferences(Keys.PREFS, android.content.Context.MODE_PRIVATE)
            .edit().clear().commit()
        PlusGate.paywallEnabled = savedPaywall
    }

    /** Ghi lại phím rồi chuyển cho IME thật để từ đang gõ có trong engine. */
    private class Forward(private val ime: VietTelexIME) : KeyboardView.Listener by ime {
        val keys = ArrayList<Key>()
        override fun onKey(key: Key) { keys.add(key); ime.onKey(key) }
    }

    private fun keyboard(): Pair<KeyboardView, Forward> {
        val c = Robolectric.buildService(VietTelexIME::class.java).create()
        ctrl = c
        val ime = c.get()
        // Ô chữ giả: không có ô thì IME không đưa phím vào engine.
        ime.testPort = editor
        val v = ime.onCreateInputView()
        ime.setInputView(v)
        val frame = v.parent as ViewGroup
        ime.onStartInputView(EditorInfo().apply { inputType = InputType.TYPE_CLASS_TEXT; packageName = "com.example.chat" }, false)
        val r = frame.getChildAt(0)
        val dm = ime.resources.displayMetrics
        r.measure(View.MeasureSpec.makeMeasureSpec(dm.widthPixels, View.MeasureSpec.EXACTLY),
            View.MeasureSpec.makeMeasureSpec(dm.heightPixels, View.MeasureSpec.AT_MOST))
        r.layout(0, 0, r.measuredWidth, r.measuredHeight)
        val kb = find(r, ImeRootView::class.java)!!.keyboard
        val rec = Forward(ime)
        kb.listener = rec
        kb.swipeTyping = false
        TelexKeyPrior.warmUp()
        // Đồng hồ Robolectric bắt đầu ở ~100 ms: dấu cách đầu tiên sẽ bị tính là lần bấm thứ hai (". ").
        shadowOf(Looper.getMainLooper()).idleFor(java.time.Duration.ofSeconds(1))
        return kb to rec
    }

    private fun <T : View> find(v: View, type: Class<T>): T? {
        if (type.isInstance(v)) return type.cast(v)
        if (v is ViewGroup) for (i in 0 until v.childCount) find(v.getChildAt(i), type)?.let { return it }
        return null
    }

    private val editor = FakeEditor("")
    private val t0 = 1_000L
    private val active = LinkedHashMap<Int, android.graphics.PointF>()

    private fun send(kb: KeyboardView, action: Int, t: Long, index: Int = 0) {
        val ids = active.keys.toList()
        val props = Array(ids.size) { i -> MotionEvent.PointerProperties().apply { id = ids[i]; toolType = MotionEvent.TOOL_TYPE_FINGER } }
        val coords = Array(ids.size) { i -> MotionEvent.PointerCoords().apply { x = active[ids[i]]!!.x; y = active[ids[i]]!!.y; pressure = 1f; size = 1f } }
        val a = if (action == MotionEvent.ACTION_POINTER_DOWN || action == MotionEvent.ACTION_POINTER_UP)
            action or (index shl MotionEvent.ACTION_POINTER_INDEX_SHIFT) else action
        val e = MotionEvent.obtain(t0, t, a, ids.size, props, coords, 0, 0, 1f, 1f, 0, 0, 0, 0)
        kb.dispatchTouchEvent(e)
        e.recycle()
        shadowOf(Looper.getMainLooper()).idle()
    }

    private fun down(kb: KeyboardView, pid: Int, p: android.graphics.PointF, t: Long) {
        active[pid] = p
        send(kb, if (active.size == 1) MotionEvent.ACTION_DOWN else MotionEvent.ACTION_POINTER_DOWN, t, active.keys.indexOf(pid))
    }

    private fun up(kb: KeyboardView, pid: Int, t: Long, cancel: Boolean = false) {
        val idx = active.keys.indexOf(pid)
        send(kb, if (cancel) MotionEvent.ACTION_CANCEL else if (active.size == 1) MotionEvent.ACTION_UP else MotionEvent.ACTION_POINTER_UP, t, idx)
        if (cancel) active.clear() else active.remove(pid)
    }

    private fun tap(kb: KeyboardView, p: android.graphics.PointF, t: Long) { down(kb, 0, p, t); up(kb, 0, t + 40) }

    /** Giữa khe, trên phím chữ [label] (hàng cuối, trong bề ngang phím cách). */
    private fun gapOver(kb: KeyboardView, label: String): android.graphics.PointF {
        val l = kb.keyFace(label)!!; val s = kb.keyFace(null)!!
        assertTrue("$label nằm trên phím cách", l.centerX() > s.left && l.centerX() < s.right && l.bottom < s.top)
        return android.graphics.PointF(l.centerX(), l.bottom + (s.top - l.bottom) * 0.25f)
    }

    /** Gõ [word] rồi chạm [p]; trả phím cuối. */
    private fun last(kb: KeyboardView, rec: Forward, word: String, p: android.graphics.PointF): Key {
        var t = t0
        for (c in word) { tap(kb, kb.keyCenter(c.toString())!!, t); t += 200 }
        assertTrue("từ đang gõ phải vào ô: ${editor.text}", editor.text.lowercase().endsWith(word))
        rec.keys.clear()
        tap(kb, p, t)
        assertEquals("một phím mỗi chạm", 1, rec.keys.size)
        return rec.keys[0]
    }

    private fun letter(k: Key) = (k as? Key.Letter)?.ch?.lowercaseChar()

    @Test fun completeWordGivesSpace() {
        val (kb, rec) = keyboard()
        assertEquals(Key.Space, last(kb, rec, "anh", gapOver(kb, "v")))
        assertEquals("anh ", editor.text.lowercase())
    }

    @Test fun insideLetterFaceIsAlwaysThatLetter() {
        val (kb, rec) = keyboard()
        val f = kb.keyFace("v")!!
        assertEquals('v', letter(last(kb, rec, "anh", android.graphics.PointF(f.centerX(), f.bottom - 1f))))
    }

    @Test fun continuableWordMarkKeyAndEmptyWordStayLetters() {
        val (kb, rec) = keyboard()
        assertEquals("từ rỗng", 'v', letter(last(kb, rec, "", gapOver(kb, "v"))))
        tap(kb, kb.spaceCenter()!!, t0 + 5_000)
        assertEquals("duo + c → được", 'c', letter(last(kb, rec, "duo", gapOver(kb, "c"))))
    }

    @Test fun missingDataOrSwitchOffOrSwipeKeepsLetter() {
        val (kb, rec) = keyboard()
        val on = kb.spaceGapEndsWord!!
        kb.spaceGapEndsWord = null                                     // công tắc tắt
        assertEquals('v', letter(last(kb, rec, "anh", gapOver(kb, "v"))))
        kb.spaceGapEndsWord = on
        tap(kb, kb.spaceCenter()!!, t0 + 5_000)
        kb.swipeTyping = true
        assertEquals("gõ vuốt bật", 'v', letter(last(kb, rec, "anh", gapOver(kb, "v"))))
        kb.swipeTyping = false
        tap(kb, kb.spaceCenter()!!, t0 + 10_000)
        kb.keyCommands = true
        assertEquals("vuốt phím ra lệnh bật", 'v', letter(last(kb, rec, "anh", gapOver(kb, "v"))))
        kb.keyCommands = false
        tap(kb, kb.spaceCenter()!!, t0 + 15_000)
        TelexKeyPrior.release()                                        // trie chưa nạp
        assertEquals('v', letter(last(kb, rec, "anh", gapOver(kb, "v"))))
        TelexKeyPrior.warmUp()
    }

    /** Gõ cuộn: chữ cuối còn đè mà ngón kia chạm khe ⇒ thứ tự chữ rồi dấu cách. */
    @Test fun rolledTypingKeepsOrder() {
        val (kb, rec) = keyboard()
        tap(kb, kb.keyCenter("a")!!, t0); tap(kb, kb.keyCenter("n")!!, t0 + 200)
        rec.keys.clear()
        down(kb, 0, kb.keyCenter("h")!!, t0 + 400)
        down(kb, 1, gapOver(kb, "v"), t0 + 440)
        up(kb, 0, t0 + 470); up(kb, 1, t0 + 500)
        assertEquals(2, rec.keys.size)
        assertEquals('h', letter(rec.keys[0])); assertEquals(Key.Space, rec.keys[1])
        assertEquals("anh ", editor.text.lowercase())
    }
}
