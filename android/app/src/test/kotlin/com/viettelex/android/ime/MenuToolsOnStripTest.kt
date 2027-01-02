package com.viettelex.android.ime

import android.content.Context
import android.os.Looper
import android.os.SystemClock
import android.text.InputType
import android.view.MotionEvent
import android.view.View
import android.view.ViewGroup
import android.view.inputmethod.EditorInfo
import com.viettelex.keyboard.EmojiKeyPlacement
import com.viettelex.keyboard.Keys
import com.viettelex.keyboard.PlusGate
import com.viettelex.keyboard.SuggestionSet
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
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
 * #239 (Android), IME thật:
 *  A. Bảng ☰ (mẫu câu theo dòng) có hàng [Clipboard | Giọng nói | ⚙️] trùng với 🎤 / 📋 đã có trên dải gợi ý và ăn mất
 *     một dòng mẫu câu. Dải đang vẽ ⇒ lúc bảng mở dải chỉ còn công cụ (☰ + con trỏ bên trái; ⚙️ 🎤 📋 bên phải, không
 *     chữ gợi ý), bảng bỏ hàng đó, danh sách thêm ít nhất một dòng trọn; bàn phím không đổi chiều cao. Không có dải ⇒
 *     bảng giữ hàng đó như cũ.
 *  B. "Thanh gợi ý" tắt + "Giữ thanh công cụ": hai nút dồn mép trái, hai nút dồn mép phải, giữa trống ⇒ giờ mọi nút
 *     chia đều bề ngang, thêm ⚙️. Bật gợi ý ⇒ dải y như cũ.
 * Phần thuần: [StripGeometryTest], [TemplatesMenuTest]; luật bấm có chủ đích của các nút: [PressGuardFlowTest].
 */
@RunWith(RobolectricTestRunner::class)
@Config(qualifiers = "w411dp-h891dp-port-xxhdpi")
class MenuToolsOnStripTest {
    private var ctrl: ServiceController<VietTelexIME>? = null
    private val savedPaywall = PlusGate.paywallEnabled
    private val app get() = RuntimeEnvironment.getApplication()
    private val prefs get() = app.getSharedPreferences(Keys.PREFS, Context.MODE_PRIVATE)

    @After fun tearDown() {
        ctrl?.destroy(); ctrl = null
        prefs.edit().clear().commit()
        PlusGate.paywallEnabled = savedPaywall
    }

    private fun <T : View> find(v: View, type: Class<T>): T? {
        if (type.isInstance(v)) return type.cast(v)
        if (v is ViewGroup) for (i in 0 until v.childCount) find(v.getChildAt(i), type)?.let { return it }
        return null
    }

    private class Shown(val ime: VietTelexIME, val outer: View, val root: ImeRootView, val voice: Boolean) {
        val kb: KeyboardView get() = root.keyboard
        val strip: StripView get() = root.strip
        val pane: TemplatesPane get() = root.keyboard.templatesPaneForTest
        val d: Float get() = outer.resources.displayMetrics.density
    }

    /**
     * Bàn phím đã hiện ở một ô chữ thường (hoặc ô mật khẩu). Lịch sử clipboard bật, máy coi như có bộ nhận giọng nói
     * ⇒ đủ 📋 và 🎤. [tools] = Công cụ văn bản (Plus mở khoá trong test).
     */
    private fun show(suggestionBar: Boolean, keepToolStrip: Boolean = false, tools: Boolean = false, templates: Boolean = true,
                     password: Boolean = false, more: (android.content.SharedPreferences.Editor) -> Unit = {}): Shown {
        ctrl?.destroy()
        PlusGate.paywallEnabled = false
        prefs.edit().clear().putBoolean(Keys.SHOW_SUGGESTIONS, suggestionBar).putBoolean(Keys.KEEP_TOOL_STRIP, keepToolStrip)
            .putBoolean(Keys.CLIPBOARD_HISTORY, true).putBoolean(Keys.TEXT_TOOLS_ENABLED, tools)
            .putBoolean(Keys.TEMPLATES_ENABLED, templates).putBoolean(Keys.TEMPLATES_AS_LIST, true).also(more).commit()
        val c = Robolectric.buildService(VietTelexIME::class.java).create()
        ctrl = c
        val ime = c.get()
        val v = ime.onCreateInputView()
        ime.setInputView(v)
        val frame = v.parent as ViewGroup
        ime.onStartInputView(EditorInfo().apply {
            inputType = InputType.TYPE_CLASS_TEXT or (if (password) InputType.TYPE_TEXT_VARIATION_PASSWORD else 0)
            packageName = "com.example.chat"
        }, false)
        val outer = frame.getChildAt(0)
        pass(outer)
        val root = find(outer, ImeRootView::class.java)!!
        idle()
        val s = Shown(ime, outer, root, voice = !password)
        voiceOn(s)
        pass(outer)
        return s
    }

    /**
     * Máy thử không có bộ nhận giọng nói: đặt 🎤 như IME đặt khi máy có. IME dò lại trên luồng nền sau khung đầu rồi
     * báo kết quả ("không có") về main ở một lượt idle bất kỳ ⇒ đặt lại ngay trước mỗi bước cần 🎤 (đồng bộ, không
     * idle xen giữa) thì kết quả không phụ thuộc lúc luồng nền xong.
     */
    private fun voiceOn(s: Shown) {
        if (!s.voice) return
        s.kb.setVoiceAvailable(true)
        s.strip.setVoiceButton(true)
    }

    private fun idle() = shadowOf(Looper.getMainLooper()).idleFor(Duration.ofSeconds(1))

    private fun pass(outer: View) {
        val dm = outer.resources.displayMetrics
        outer.measure(View.MeasureSpec.makeMeasureSpec(dm.widthPixels, View.MeasureSpec.EXACTLY),
            View.MeasureSpec.makeMeasureSpec(dm.heightPixels, View.MeasureSpec.AT_MOST))
        outer.layout(0, 0, outer.measuredWidth, outer.measuredHeight)
    }

    /** Chạm không phải của ngón tay (toolType mặc định) ⇒ PressGuard không lọc: test này xét bố cục, không xét luật bấm. */
    private fun tap(v: View, x: Float, y: Float) {
        val t = SystemClock.uptimeMillis()
        val d = MotionEvent.obtain(t, t, MotionEvent.ACTION_DOWN, x, y, 0)
        v.dispatchTouchEvent(d); d.recycle()
        val u = MotionEvent.obtain(t, t + 60, MotionEvent.ACTION_UP, x, y, 0)
        v.dispatchTouchEvent(u); u.recycle()
        shadowOf(Looper.getMainLooper()).idle()
    }
    private fun tap(s: Shown, name: String) {
        voiceOn(s)
        val p = s.strip.buttonCenterForTest(name) ?: throw AssertionError("nút $name không hiện")
        tap(s.strip, p.x, p.y)
    }

    private fun open(s: Shown) {
        voiceOn(s)
        s.kb.setPlane(Plane.TEMPLATES)
        assertEquals(Plane.TEMPLATES, s.kb.plane)
        pass(s.outer)
    }

    /** Các nút được lọc đang hiện, trái → phải (tâm ngang, px). */
    private fun centers(s: Shown, vararg names: String): List<Float> =
        names.also { voiceOn(s) }.map { s.strip.buttonCenterForTest(it)?.x ?: throw AssertionError("nút $it không hiện") }

    private class Run(val name: String?, val l: Float, var r: Float)
    /** Quét cả bề ngang dải ở dòng icon, từng px: các đoạn liền nhau cùng một nút (null = không phải nút). */
    private fun runs(s: Shown): List<Run> {
        voiceOn(s)
        val y = s.strip.buttonCenterForTest("edit")?.y ?: (s.root.stripHeightPx() / 2)
        val out = ArrayList<Run>()
        var x = 0f
        while (x < s.strip.width) {
            val n = s.strip.buttonAtForTest(x + 0.5f, y)
            val last = out.lastOrNull()
            if (last != null && last.name == n) last.r = x + 1 else out += Run(n, x, x + 1)
            x += 1f
        }
        return out
    }

    private val quickIds = listOf(TemplatesMenu.QUICK_CLIPBOARD, TemplatesMenu.QUICK_VOICE)

    // MARK: A — bảng ☰

    /** Trường hợp của người báo lỗi: chỉ Mẫu câu (theo dòng), bật gợi ý, có 📋 và 🎤. */
    @Test fun openPhrasePanelMovesItsToolRowToTheStrip() {
        // Trước đây (và nay khi không có dải): bảng có hàng [Clipboard | Giọng nói | ⚙️] phía trên danh sách.
        val bare = show(suggestionBar = false)
        assertEquals(0f, bare.root.stripHeightPx(), 0f)
        open(bare)
        assertTrue("không có dải: bảng giữ hàng nút nhanh", bare.pane.headerHeightPx > 0f)
        assertEquals((quickIds + "gear").toSet(), bare.pane.extraIdsForTest().filter { it in quickIds || it == "gear" }.toSet())
        val rowsWithHead = bare.pane.fullRows

        val s = show(suggestionBar = true)
        val d = s.d
        val stripH = s.root.stripHeightPx()
        assertTrue("dải gợi ý đang giữ chỗ", stripH > 0f)
        val lettersKb = s.kb.height
        val lettersRoot = s.root.height
        assertFalse(s.strip.menuBarForTest)
        assertNull("bàn chữ: dải không có ⚙️", s.strip.buttonCenterForTest("gear"))

        tap(s, "menu")                                        // chạm ☰ thật trên dải
        assertEquals(Plane.TEMPLATES, s.kb.plane)
        pass(s.outer)
        assertTrue(s.strip.menuBarForTest)
        assertEquals("bàn phím không đổi chiều cao", lettersRoot, s.root.height)
        assertEquals(lettersKb, s.kb.height)
        assertEquals(stripH, s.root.stripHeightPx(), 0f)

        // Bảng: không còn hàng nút nhanh, không ⚙️ nào trong bảng; ô "+" vẫn còn; danh sách thêm ≥ 1 dòng trọn.
        assertEquals(0f, s.pane.headerHeightPx, 0f)
        val ids = s.pane.extraIdsForTest()
        assertTrue("$ids", ids.none { it in quickIds || it == "gear" })
        assertTrue(TemplatesMenu.ADD_TEMPLATE in ids)
        assertTrue("dòng trọn: $rowsWithHead → ${s.pane.fullRows}", s.pane.fullRows >= rowsWithHead + 1)

        // Dải: ☰, con trỏ, 🗑, ⚙️, 🎤, 📋 chia đều cả bề ngang — không còn hai cụm dồn hai mép với khoảng trống ở giữa.
        val w = s.strip.width.toFloat()
        assertTrue(s.strip.evenForTest)
        val xs = centers(s, "menu", "edit", "clear", "gear", "mic", "clip")
        for (i in xs.indices) assertEquals("tâm nút cách đều", w / 6 * (i + 0.5f), xs[i], 0.5f)
        val seen = runs(s)
        assertEquals("trái → phải, liền nhau", listOf("menu", "edit", "clear", "gear", "mic", "clip"), seen.map { it.name })
        for (run in seen) assertTrue("${run.name}: vùng chạm ≥ 40 dp", run.r - run.l >= 40 * d)

        // ⚙️ làm đúng việc ⚙️ đầu bảng vẫn làm: mở trang quản lý mẫu câu; bảng không tự đóng.
        while (shadowOf(app).nextStartedActivity != null) { /* bỏ các intent cũ */ }
        tap(s, "gear")
        assertEquals("viettelex://maucau", shadowOf(app).nextStartedActivity?.dataString)
        assertEquals(Plane.TEMPLATES, s.kb.plane)

        // 🎤 như nút "Giọng nói" đầu bảng: về bàn chữ rồi gõ giọng nói.
        tap(s, "mic")
        assertEquals(Plane.LETTERS, s.kb.plane)

        // 📋 như nút "Clipboard" đầu bảng: đóng bảng ☰, mở bảng lịch sử.
        open(s)
        tap(s, "clip")
        assertEquals(Plane.LETTERS, s.kb.plane)
        assertEquals(View.VISIBLE, find(s.outer, ClipboardPane::class.java)?.visibility)
        // ☰ đóng bảng như cũ.
        tap(s, "clip")                                        // đóng bảng clipboard
        open(s)
        tap(s, "menu")
        assertEquals(Plane.LETTERS, s.kb.plane)
        assertFalse(s.strip.menuBarForTest)
        assertNull(s.strip.buttonCenterForTest("gear"))
    }

    /** Bảng mở: không chữ gợi ý nào trên dải (kể cả khi đang có gợi ý); đóng bảng ⇒ gợi ý về lại. */
    @Test fun openPanelShowsNoSuggestionWords() {
        val s = show(suggestionBar = true)
        val picked = ArrayList<String>()
        s.strip.listener = object : StripView.Listener by s.ime { override fun onSuggestion(item: String) { picked += item } }
        // Không idle giữa show và chạm: lượt gợi ý của chính IME (về từ luồng nền) không kịp thay bộ này.
        s.strip.show(SuggestionSet(nextWords = listOf("một", "hai", "ba")))
        val slot = (0 until 8).firstNotNullOf { s.strip.slotCenterForTest(it) }
        tap(s.strip, slot.x, slot.y)
        assertEquals("bàn chữ: chạm ô gợi ý là chọn từ", 1, picked.size)

        open(s)
        assertTrue(s.strip.menuBarForTest)
        s.strip.show(SuggestionSet(nextWords = listOf("một", "hai", "ba")))    // bảng đang mở mà gợi ý vẫn về
        // Có chữ gợi ý thì bình thường con trỏ / 🎤 / 📋 ẩn (#113) — bảng mở là hiện hết, bất kể.
        centers(s, "menu", "edit", "gear", "mic", "clip")
        // Cả bề ngang dải là nút (chia đều): không điểm nào còn là ô gợi ý để chọn.
        assertEquals("bảng mở: dải không còn ô gợi ý", listOf("menu", "edit", "clear", "gear", "mic", "clip"), runs(s).map { it.name })
        assertEquals(1, picked.size)
        assertEquals(Plane.TEMPLATES, s.kb.plane)

        s.kb.setPlane(Plane.LETTERS)
        pass(s.outer)
        s.strip.show(SuggestionSet(nextWords = listOf("bốn", "năm", "sáu")))
        val again = (0 until 8).firstNotNullOf { s.strip.slotCenterForTest(it) }
        tap(s.strip, again.x, again.y)
        assertEquals("đóng bảng: gợi ý chọn được như cũ", 2, picked.size)
    }

    /**
     * Bật gợi ý, bảng ☰ mở (đề xuất thêm ở #239): công cụ chia đều phần dải bên trái ô nhân vật và ⌄ — hai ô đó đứng
     * yên ở mép phải như lúc bảng đóng; bảng không có ⚙️ thì chia cho số nút còn lại; đóng bảng ⇒ bố cục thường.
     */
    @Test fun openPanelSpreadsTheToolsEvenly() {
        val s = show(suggestionBar = true) { it.putBoolean(Keys.KEYBOARD_DISMISS_BUTTON, true) }
        s.strip.show(SuggestionSet())
        val d = s.d
        val w = s.strip.width.toFloat()
        val dz = KeyLayout.STRIP_ZONE_W * d
        val dismissBefore = centers(s, "dismiss")[0]
        assertFalse(s.strip.evenForTest)

        open(s)
        assertTrue(s.strip.menuBarForTest)
        assertTrue(s.strip.evenForTest)
        assertEquals("⌄ giữ ô riêng sát mép phải", dz, s.strip.dismissPx(), 0.5f)
        assertEquals("⌄ không dời chỗ", dismissBefore, centers(s, "dismiss")[0], 0.5f)
        var r = runs(s)
        assertEquals(listOf("menu", "edit", "clear", "gear", "mic", "clip", "dismiss"), r.map { it.name })
        for (run in r.dropLast(1)) {
            assertEquals("${run.name}: một phần sáu phần dải bên trái ⌄", (w - dz) / 6, run.r - run.l, 1.5f)
            assertTrue("${run.name}: vùng chạm ≥ 40 dp", run.r - run.l >= 40 * d)
        }
        val xs = centers(s, "menu", "edit", "clear", "gear", "mic", "clip")
        for (i in xs.indices) assertEquals("tâm nút cách đều", (w - dz) / 6 * (i + 0.5f), xs[i], 0.5f)

        // Ô nhân vật: giữ chỗ thường (trái ⌄); các nút chia đều phần còn lại.
        s.strip.buddyDp = StripGeometry.BUDDY_W
        val bw = StripGeometry.BUDDY_W * d
        r = runs(s)
        assertEquals(listOf("menu", "edit", "clear", "gear", "mic", "clip", "buddy", "dismiss"), r.map { it.name })
        for (run in r.dropLast(2)) assertEquals(run.name, (w - dz - bw) / 6, run.r - run.l, 1.5f)
        assertEquals("ô nhân vật sát trái ⌄", w - dz, r[6].r, 1.5f)
        s.strip.buddyDp = 0f

        // Đóng bảng: về bố cục thường (hai cụm, giữa là chỗ của gợi ý).
        s.kb.setPlane(Plane.LETTERS)
        pass(s.outer)
        s.strip.show(SuggestionSet())
        assertFalse(s.strip.evenForTest)
        assertEquals(listOf("menu", "edit", null, "mic", "clip", "dismiss"), runs(s).map { it.name })

        // Bảng không có ⚙️ (chỉ Công cụ): năm nút chia đều.
        val t = show(suggestionBar = true, tools = true, templates = false)
        open(t)
        assertTrue(t.strip.evenForTest)
        val rest = runs(t)
        assertEquals(listOf("menu", "edit", "clear", "mic", "clip"), rest.map { it.name })
        for (run in rest) assertEquals(run.name, t.strip.width / 5f, run.r - run.l, 1.5f)
    }

    /**
     * Đề xuất thêm ở #239: ☰ trên dải đóng được bảng và chọn mẫu xong bàn phím tự về bàn chữ ⇒ bảng mở không cần hàng
     * phím đáy [ABC … ↵]; bảng lấy cả vùng phím (thêm dòng mẫu câu), bàn phím không đổi chiều cao. Không có dải / dải
     * không vẽ (ô mật khẩu) ⇒ ABC là lối ra duy nhất ⇒ giữ hàng đáy.
     */
    @Test fun openPanelHasNoBottomKeyRowWhenTheStripCanCloseIt() {
        for (kept in listOf(false, true)) {
            val s = show(suggestionBar = !kept, keepToolStrip = kept)
            val lettersKb = s.kb.height
            val spaceY = (s.kb.spaceCenter() ?: throw AssertionError("bàn chữ phải có phím cách")).y
            open(s)
            assertEquals("kept=$kept: bàn phím không đổi chiều cao", lettersKb, s.kb.height)
            assertNull("kept=$kept: không phím cách", s.kb.spaceCenter())
            assertNull("kept=$kept: không phím ABC", s.kb.keyCenter("ABC"))
            // 🗑 (xoá sạch ô) chỉ có ở hàng đáy đó ⇒ lên dải, bấm là xoá sạch ô, bảng vẫn mở.
            var stripClears = 0
            s.strip.listener = object : StripView.Listener by s.ime { override fun onStripClear() { stripClears++ } }
            tap(s, "clear")
            assertEquals("kept=$kept: 🗑 trên dải", 1, stripClears)
            assertEquals("kept=$kept: bảng vẫn mở", Plane.TEMPLATES, s.kb.plane)
            s.strip.listener = s.ime
            tap(s, "clear")                                       // qua IME thật (ô thử không có gì để xoá): không đóng bảng
            assertEquals("kept=$kept: bảng vẫn mở", Plane.TEMPLATES, s.kb.plane)
            assertTrue("kept=$kept: bảng lấy cả chỗ của hàng đáy", s.pane.bottomPx > spaceY && s.pane.bottomPx <= s.kb.height)
            // Chọn một mẫu: chèn rồi về bàn chữ (có lại phím cách / Enter) — như trước.
            s.kb.paneTemplate(com.viettelex.keyboard.TemplateItem("", "xin chào"))
            assertEquals(Plane.LETTERS, s.kb.plane)
            pass(s.outer)
            assertNotNull("kept=$kept: về bàn chữ có phím cách", s.kb.spaceCenter())
            // Không chọn gì: ☰ trên dải đóng bảng.
            open(s)
            tap(s, "menu")
            assertEquals(Plane.LETTERS, s.kb.plane)
        }
        // Dải không vẽ (ô mật khẩu) và không có dải: hàng đáy ở lại, bảng dừng trên nó.
        for (s in listOf(show(suggestionBar = true, password = true), show(suggestionBar = false))) {
            open(s)
            val abc = s.kb.keyCenter("ABC") ?: throw AssertionError("phải giữ phím ABC")
            assertNotNull(s.kb.spaceCenter())
            assertNull("hàng đáy còn 🗑 ⇒ dải không có", s.strip.buttonCenterForTest("clear"))
            assertTrue("bảng dừng trên hàng đáy", s.pane.bottomPx < abc.y)
        }
    }

    /**
     * Ô "+" của bảng báo kết quả ("Đã lưu…" / "Chưa có gì để lưu") trên dải trong lúc bảng vẫn mở: dải chia đều không
     * còn khe trống ⇒ dòng báo thay các ô công cụ trong lúc báo (☰ ở lại để đóng bảng), hết báo thì công cụ hiện lại.
     * Cả dải bật gợi ý lẫn dải chỉ có nút ("Giữ thanh công cụ" — lỗi có từ 2.0.7: dòng báo không hiện).
     */
    @Test fun statusMessageShowsWhileThePanelIsOpen() {
        for (kept in listOf(false, true)) {
            val s = show(suggestionBar = !kept, keepToolStrip = kept)
            open(s)
            assertTrue(s.strip.evenForTest)
            s.kb.paneExtra(TemplatesMenu.ADD_TEMPLATE)           // ô "+" thật: IME lưu / từ chối rồi báo trên dải
            assertEquals("kept=$kept: bảng vẫn mở", Plane.TEMPLATES, s.kb.plane)
            val (l, r) = s.strip.pillSpanForTest() ?: throw AssertionError("kept=$kept: dòng báo không có chỗ")
            assertTrue("kept=$kept: đủ rộng cho dòng báo", r - l >= StripGeometry.MIN_PILL_SPAN * s.d)
            assertEquals("kept=$kept: nằm giữa cả dải", s.strip.width - r, l, 1f)
            assertEquals("kept=$kept: lúc báo chỉ còn ☰", listOf("menu", null), runs(s).map { it.name })
            tap(s, "menu")                                        // ☰ vẫn đóng được bảng
            assertEquals(Plane.LETTERS, s.kb.plane)

            open(s)
            s.strip.showStatus(null)                              // hết báo: công cụ hiện lại đủ
            assertEquals("kept=$kept", listOf("menu", "edit", "clear", "gear", "mic", "clip"), runs(s).map { it.name })
            // Pill "Khôi phục" không đẩy công cụ của bảng đi (chúng thay hàng nút đầu bảng).
            s.strip.showRestore(true)
            assertEquals("kept=$kept", listOf("menu", "edit", "clear", "gear", "mic", "clip"), runs(s).map { it.name })
            s.strip.showRestore(false)
        }
    }

    /** Mẫu câu + Công cụ: đầu bảng chỉ còn thanh chọn [Mẫu câu | Công cụ]; 📋 🎤 ⚙️ trên dải ở cả hai thẻ. */
    @Test fun segmentedPanelKeepsOnlyItsTabSelector() {
        val s = show(suggestionBar = true, tools = true)
        open(s)
        for (tab in listOf(TemplatesMenu.TOOLS_BACK, TemplatesMenu.TOOLS_ENTRY)) {
            s.kb.paneExtra(tab)
            pass(s.outer)
            val ids = s.pane.extraIdsForTest()
            assertTrue("$tab: $ids", ids.containsAll(listOf(TemplatesMenu.TOOLS_BACK, TemplatesMenu.TOOLS_ENTRY)))
            assertTrue("$tab: $ids", ids.none { it in quickIds || it == "gear" })
            assertTrue(s.pane.headerHeightPx > 0f)
            centers(s, "menu", "edit", "gear", "mic", "clip")
            assertEquals(Plane.TEMPLATES, s.kb.plane)
        }
        assertTrue("thẻ Công cụ có ô công cụ", s.pane.cellCount > 0)
    }

    /** Mẫu câu tắt, chỉ Công cụ: bảng vốn không có ⚙️ ⇒ dải cũng không; 📋 và 🎤 vẫn có trên dải, bảng không còn đầu bảng. */
    @Test fun toolsOnlyPanelHasNoGearButKeepsClipboardAndVoice() {
        val s = show(suggestionBar = true, tools = true, templates = false)
        open(s)
        assertEquals(0f, s.pane.headerHeightPx, 0f)
        assertTrue(s.pane.extraIdsForTest().none { it in quickIds || it == "gear" })
        assertTrue(s.pane.cellCount > 0)
        assertNull(s.strip.buttonCenterForTest("gear"))
        centers(s, "menu", "edit", "mic", "clip")
    }

    /** Dải giữ chỗ nhưng không vẽ gì (ô mật khẩu): không có gì trên dải nhận nút ⇒ bảng giữ hàng nút nhanh như cũ. */
    @Test fun blankStripLeavesTheToolRowInThePanel() {
        val s = show(suggestionBar = true, password = true)
        assertTrue(s.root.stripHeightPx() > 0f)
        open(s)
        assertFalse(s.strip.menuBarForTest)
        assertTrue(s.pane.headerHeightPx > 0f)
        val ids = s.pane.extraIdsForTest()
        assertTrue("$ids", TemplatesMenu.QUICK_CLIPBOARD in ids && "gear" in ids)
        assertNull(s.strip.buttonCenterForTest("gear"))
    }

    // MARK: B — "Thanh gợi ý" tắt + "Giữ thanh công cụ"

    /** Mọi nút chia đều bề ngang, thêm ⚙️; bật thêm 😊 / ⌄ / nhân vật thì cùng chia; không ô nào đè ô nào. */
    @Test fun keptToolStripSpreadsItsButtonsEvenly() {
        val s = show(suggestionBar = false, keepToolStrip = true)
        val d = s.d
        val w = s.strip.width.toFloat()
        assertTrue(s.strip.evenForTest)
        var r = runs(s)
        assertEquals(listOf("menu", "edit", "gear", "mic", "clip"), r.map { it.name })
        assertEquals(0f, r.first().l, 0f); assertEquals(w, r.last().r, 0f)
        for (run in r) {
            assertEquals("${run.name}: một phần năm bề ngang", w / 5, run.r - run.l, 1.5f)
            assertTrue("${run.name}: vùng chạm ≥ 40 dp", run.r - run.l >= 40 * d)
        }
        val xs = centers(s, "menu", "edit", "gear", "mic", "clip")
        for (i in xs.indices) assertEquals("tâm nút cách đều", w / 5 * (i + 0.5f), xs[i], 0.5f)

        // Thêm 😊 (Nút emoji = Thanh trên) và ⌄ (Nút ẩn bàn phím) qua cài đặt thật, rồi ô nhân vật.
        val t = show(suggestionBar = false, keepToolStrip = true) {
            it.putString(Keys.EMOJI_KEY_PLACEMENT, EmojiKeyPlacement.TOP.id).putBoolean(Keys.KEYBOARD_DISMISS_BUTTON, true)
        }
        assertTrue(t.strip.evenForTest)
        r = runs(t)
        assertEquals(listOf("menu", "edit", "gear", "mic", "clip", "emoji", "dismiss"), r.map { it.name })
        for (run in r) assertEquals(run.name, w / 7, run.r - run.l, 1.5f)
        assertEquals("⌄ là một ô của hàng nút: root không chừa ô ⌄ sát mép phải nữa", 0f, t.strip.dismissPx(), 0f)
        t.strip.buddyDp = StripGeometry.BUDDY_W
        r = runs(t)
        assertEquals(listOf("menu", "edit", "gear", "mic", "clip", "emoji", "dismiss", "buddy"), r.map { it.name })
        for (run in r.dropLast(1)) {
            assertEquals(run.name, (w - StripGeometry.BUDDY_W * d) / 7, run.r - run.l, 1.5f)
            assertTrue("${run.name}: vùng chạm ≥ 40 dp", run.r - run.l >= 40 * d)
        }
        assertEquals("ô nhân vật giữ góc phải", w, r.last().r, 0f)
        assertEquals(StripGeometry.BUDDY_W * d, r.last().r - r.last().l, 1.5f)
    }

    /** Bảng ☰ mở trên dải chia đều: nút đứng yên, bảng bỏ hàng nút nhanh; ⚙️ = quản lý mẫu câu lúc bảng mở, cài đặt lúc đóng. */
    @Test fun keptToolStripStaysPutWhenThePanelOpens() {
        val s = show(suggestionBar = false, keepToolStrip = true)
        val gear = ArrayList<Boolean>()
        s.strip.listener = object : StripView.Listener by s.ime { override fun onStripGear(manageTemplates: Boolean) { gear += manageTemplates } }
        val before = centers(s, "menu", "edit", "gear", "mic", "clip")
        val lettersRoot = s.root.height
        tap(s, "gear")
        assertEquals("bảng đóng: ⚙️ mở cài đặt", listOf(false), gear)

        tap(s, "menu")
        assertEquals(Plane.TEMPLATES, s.kb.plane)
        pass(s.outer)
        assertEquals(lettersRoot, s.root.height)
        assertTrue(s.strip.evenForTest)
        // Mở bảng: thêm đúng một nút — 🗑 của hàng phím đáy đã bỏ — sau con trỏ; ☰ không dời chỗ nào đáng kể (vẫn ô đầu),
        // sáu nút chia đều. Đóng bảng: về đúng năm chỗ cũ.
        val w = s.strip.width.toFloat()
        val opened = centers(s, "menu", "edit", "clear", "gear", "mic", "clip")
        for (i in opened.indices) assertEquals("tâm nút cách đều", w / 6 * (i + 0.5f), opened[i], 0.5f)
        assertEquals(0f, s.pane.headerHeightPx, 0f)
        assertTrue(s.pane.extraIdsForTest().none { it in quickIds || it == "gear" })
        tap(s, "gear")
        assertEquals("bảng mở: ⚙️ làm việc của ⚙️ đầu bảng", listOf(false, true), gear)
        tap(s, "mic")
        assertEquals(Plane.LETTERS, s.kb.plane)
        pass(s.outer)
        assertNull("bảng đóng: không còn 🗑 trên dải", s.strip.buttonCenterForTest("clear"))
        assertEquals("bảng đóng: nút về chỗ cũ", before, centers(s, "menu", "edit", "gear", "mic", "clip"))
    }

    /** Pill đè dải ("↩︎ Khôi phục") thay cụm công cụ như trước, các nút còn lại đứng yên; bảng ☰ mở thì công cụ ở lại. */
    @Test fun keptToolStripGivesTheToolCellsToAnOverlayPill() {
        val s = show(suggestionBar = false, keepToolStrip = true)
        var restored = 0
        s.strip.listener = object : StripView.Listener by s.ime { override fun onRestoreDeleted() { restored++ } }
        val menu = centers(s, "menu")[0]
        s.strip.showRestore(true)
        assertEquals(listOf("menu", null), runs(s).map { it.name })
        assertEquals(menu, centers(s, "menu")[0], 0f)
        tap(s.strip, s.strip.width * 0.6f, s.strip.buttonCenterForTest("menu")!!.y)
        assertEquals(1, restored)

        open(s)                                               // bảng ☰ mở: 📋 / 🎤 / ⚙️ phải bấm được ⇒ pill nhường
        assertEquals(listOf("menu", "edit", "clear", "gear", "mic", "clip"), runs(s).map { it.name })
        s.kb.setPlane(Plane.LETTERS)
        s.strip.showRestore(false)
        assertEquals(listOf("menu", "edit", "gear", "mic", "clip"), runs(s).map { it.name })
    }

    /**
     * Báo ở 2.0.7 (#239): trên dải chia đều, nút "Khôi phục" căn giữa khe bên phải ☰ nên lệch phải nửa ô. Pill phải
     * nằm giữa CẢ dải, lề hai bên bằng nhau (= ô ☰), và phần dải bên phải pill không còn là vùng chạm của nó.
     */
    @Test fun keptToolStripCentersTheRestorePillOnTheWholeStrip() {
        val s = show(suggestionBar = false, keepToolStrip = true)
        var restored = 0
        s.strip.listener = object : StripView.Listener by s.ime { override fun onRestoreDeleted() { restored++ } }
        val cell = centers(s, "menu")[0] * 2                 // ☰ là ô đầu: tâm = nửa ô
        s.strip.showRestore(true)
        val (l, r) = s.strip.pillSpanForTest() ?: throw AssertionError("pill không có chỗ")
        val w = s.strip.width.toFloat()
        assertEquals("pill giữa cả dải", w / 2, (l + r) / 2, 0.5f)
        assertEquals("lề trái = ô ☰", cell, l, 0.5f)
        assertEquals("lề phải = lề trái", cell, w - r, 0.5f)
        val y = s.strip.buttonCenterForTest("menu")!!.y
        tap(s.strip, w - 2f, y)                               // mép phải dải: ngoài pill
        assertEquals(0, restored)
        tap(s.strip, w / 2, y)
        assertEquals(1, restored)
    }

    /** Bảng sửa văn bản mở trên dải chia đều: bốn lệnh clipboard thay ⚙️ 🎤 📋, mỗi lệnh một ô; con trỏ đóng bảng. */
    @Test fun keptToolStripHostsTheEditCommandsInEqualCells() {
        val s = show(suggestionBar = false, keepToolStrip = true)
        val acts = ArrayList<EditAction>()
        s.strip.listener = object : StripView.Listener by s.ime { override fun onStripEdit(action: EditAction) { acts += action } }
        s.kb.setPlane(Plane.EDIT)
        pass(s.outer)
        s.strip.editHasSelection = true
        val w = s.strip.width.toFloat()
        val r = runs(s)
        assertEquals(listOf("menu", "edit", null), r.map { it.name })
        assertEquals(w / 6, r[0].r - r[0].l, 1.5f)
        assertEquals(w / 6, r[1].r - r[1].l, 1.5f)
        val y = s.strip.buttonCenterForTest("edit")!!.y
        for (i in 0 until 4) tap(s.strip, w / 6 * (2.5f + i), y)
        assertEquals(EditPanel.STRIP_ACTIONS, acts)
        tap(s, "edit")
        assertEquals(Plane.LETTERS, s.kb.plane)
    }

    /** Bật gợi ý: dải y như cũ — ☰ / con trỏ sát trái, 🎤 📋 sát phải, không ⚙️, ⌄ vẫn giữ ô 52 dp sát mép phải. */
    @Test fun withSuggestionsOnTheStripIsUnchanged() {
        val s = show(suggestionBar = true) { it.putBoolean(Keys.KEYBOARD_DISMISS_BUTTON, true) }
        s.strip.show(SuggestionSet())                         // không có chữ gợi ý ⇒ con trỏ / 🎤 / 📋 hiện (#113)
        val d = s.d
        val w = s.strip.width.toFloat()
        assertFalse(s.strip.evenForTest)
        assertEquals(KeyLayout.STRIP_ZONE_W * d, s.strip.dismissPx(), 0.5f)
        assertNull(s.strip.buttonCenterForTest("gear"))
        val xs = centers(s, "menu", "edit", "mic", "clip", "dismiss")
        assertEquals(26 * d, xs[0], 0.5f)
        assertEquals(74 * d, xs[1], 0.5f)
        assertEquals(w - (52 + 40 + 20) * d, xs[2], 0.5f)
        assertEquals(w - (52 + 20) * d, xs[3], 0.5f)
        assertEquals(w - 26 * d, xs[4], 0.5f)
        assertNotNull(s.strip.clipZoneForTest())
        assertEquals(listOf("menu", "edit", null, "mic", "clip", "dismiss"), runs(s).map { it.name })
    }
}
