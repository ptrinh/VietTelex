package com.viettelex.keyboard

import com.viettelex.keyboard.PressGuard.Source
import com.viettelex.keyboard.PressGuard.Verdict
import com.viettelex.keyboard.SuggestionCase.Shift
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * Bấm có chủ đích ([PressGuard]): nút 📋 trên thanh gợi ý không mở khi đang gõ / trượt / chạm mép dưới / chạm phớt;
 * phím ⇧ bỏ chạm phớt mà vẫn bật kịp cho người gõ nhanh. CÙNG bộ ca với iOS PressGuardTests.swift — sửa cả hai.
 */
class PressGuardTests {
    // Ô nút 📋 (dp): x 300…340, dải cao 42; icon tâm y = 20, cao 21 ⇒ vùng chạm tới 32,5.
    private val l = 300f; private val t = 0f; private val r = 340f; private val strip = 42f
    private val bottom = PressGuard.clipboardBottom(strip, iconCenterY = 20f, iconHalfHeight = 10.5f)
    private val px = 320f; private val py = 18f
    private val key = 10_000L          // phím gần nhất chạm / nhấc lúc này (ms)
    private val normal = 22.0; private val light = 10.0

    /** Người dùng đã gõ 12 phím, vùng tiếp xúc 20–24 ⇒ quen ≈ 22, "nhẹ" là dưới ~15,4. */
    private fun usual() = PressGuard.Contact().apply { repeat(6) { add(20.0); add(24.0) } }
    /** Máy báo một hằng số cho mọi chạm ⇒ không dùng được. */
    private fun constant() = PressGuard.Contact().apply { repeat(12) { add(1.0) } }

    private fun down(at: Long, x: Float = px, y: Float = py, panelOpen: Boolean = false, lastKey: Long? = key,
                     keyDown: Boolean = false, source: Source = Source.FINGER) =
        PressGuard.clipboardDown(x, y, at, l, t, r, strip, bottom, panelOpen, lastKey, keyDown, source)

    private fun up(downAt: Long, at: Long, x: Float = px, y: Float = py, travel: Float = 0f, size: Double = normal,
                   panelOpen: Boolean = false, lastKey: Long? = key, baseline: PressGuard.Contact = usual(),
                   source: Source = Source.FINGER) =
        PressGuard.clipboardUp(downAt, x, y, at, travel, size, l, t, r, strip, bottom, panelOpen, lastKey, baseline, source)

    /** Cả cú bấm: chạm xuống [downAt], nhấc [upAt] — kết quả của bước đầu tiên từ chối. */
    private fun press(downAt: Long, upAt: Long, size: Double = normal, baseline: PressGuard.Contact = usual(),
                      lastKey: Long? = key): Verdict {
        val d = down(downAt, lastKey = lastKey)
        return if (d.accepted) up(downAt, upAt, size = size, baseline = baseline, lastKey = lastKey) else d
    }

    // MARK: hằng số — hai nền tảng phải giống nhau

    @Test fun constantsMatchIos() {
        assertEquals(500L, PressGuard.TYPING_WINDOW_MS)
        assertEquals(10f, PressGuard.MAX_SLIDE)
        assertEquals(2f, PressGuard.KEY_SIDE_MARGIN)
        assertEquals(40L, PressGuard.GRAZE_MS)
        assertEquals(0.7, PressGuard.LIGHT_RATIO, 0.0)
        assertEquals(8, PressGuard.BASELINE_MIN_SAMPLES)
    }

    // MARK: nút 📋 — đang gõ

    @Test fun clipboardIgnoredWhileTyping() {
        assertEquals(Verdict.TYPING, press(key + 100, key + 220))
        assertEquals(Verdict.TYPING, press(key + 300, key + 420))
        assertEquals(Verdict.TYPING, press(key + 499, key + 620))
    }

    @Test fun clipboardOpensAfterTypingWindow() {
        assertEquals(Verdict.ACCEPTED, press(key + 500, key + 620))
        assertEquals(Verdict.ACCEPTED, press(key + 600, key + 750))
        assertEquals("chưa gõ phím nào", Verdict.ACCEPTED, press(100, 250, lastKey = null))
    }

    @Test fun clipboardIgnoredWhileAKeyIsDown() {
        assertEquals(Verdict.KEY_DOWN, down(key + 5_000, keyDown = true))
    }

    /** Bắt đầu trong cửa sổ, nhấc sau khi cửa sổ đã hết: vẫn bỏ (quyết ở lúc chạm xuống). */
    @Test fun pressBegunInsideWindowStaysIgnored() {
        assertEquals(Verdict.TYPING, press(key + 400, key + 700))
        assertEquals(Verdict.TYPING, press(key + 400, key + 2_000))
    }

    /** Có phím chạm xuống GIỮA lúc bấm (ngón kia vẫn đang gõ) ⇒ bỏ. */
    @Test fun keyPressedDuringClipboardPressCancelsIt() {
        assertEquals(Verdict.ACCEPTED, down(key + 600))
        assertEquals(Verdict.TYPING, up(key + 600, key + 800, lastKey = key + 700))
    }

    // MARK: nút 📋 — chạm gọn, vùng chạm

    @Test fun slideOffAndSlideOnNeverOpen() {
        val d = key + 600
        assertEquals("nhấc dưới hàng phím", Verdict.OUTSIDE, up(d, d + 200, y = 60f, travel = 42f))
        assertEquals("nhấc ở nút bên cạnh", Verdict.OUTSIDE, up(d, d + 200, x = 350f, travel = 30f))
        assertEquals("trôi trong ô quá 10", Verdict.SLID, up(d, d + 200, x = 334f, travel = 14f))
        assertEquals("đi ra rồi quay lại", Verdict.SLID, up(d, d + 200, travel = 25f))
        assertEquals("trôi nhẹ vẫn là bấm", Verdict.ACCEPTED, up(d, d + 200, x = 326f, travel = 6f))
        assertEquals("bắt đầu trên phím rồi trượt lên nút", Verdict.OUTSIDE, down(d, y = 60f))
    }

    /** Mép dưới thanh sát hàng phím không thuộc nút: vùng chạm dừng ở đáy icon + 2. */
    @Test fun lowerEdgeIsNotTheButton() {
        assertEquals(32.5f, bottom, 0.001f)
        val d = key + 600
        assertEquals(Verdict.ACCEPTED, down(d, y = 32f))
        assertEquals(Verdict.OUTSIDE, down(d, y = 33f))
        assertEquals(Verdict.OUTSIDE, down(d, y = 41f))
        assertEquals("đỉnh thanh vẫn là nút", Verdict.ACCEPTED, down(d, y = 0f))
        assertEquals(Verdict.OUTSIDE, down(d, x = 299f))
        assertEquals(Verdict.OUTSIDE, down(d, x = 340f))
        // Icon thấp sát mép dưới ô: vùng chạm không vượt quá ô.
        assertEquals(30f, PressGuard.clipboardBottom(30f, iconCenterY = 20f, iconHalfHeight = 10f), 0f)
    }

    /** Bảng đang mở: nút là nút đóng — cả ô, không cửa sổ đang gõ, không lọc trượt / chạm phớt. */
    @Test fun panelOpenAlwaysCloses() {
        assertEquals(Verdict.ACCEPTED, down(key + 100, panelOpen = true))
        assertEquals(Verdict.ACCEPTED, down(key + 100, y = 40f, panelOpen = true, keyDown = true))
        assertEquals(Verdict.ACCEPTED, up(key + 100, key + 120, y = 40f, travel = 14f, size = light, panelOpen = true))
        assertEquals("nhấc ngoài ô thì không", Verdict.OUTSIDE, up(key + 100, key + 300, y = 60f, panelOpen = true))
    }

    /** Trợ năng kích hoạt: không bao giờ bị lọc. */
    @Test fun accessibilityActivationOpens() {
        assertEquals(Verdict.ACCEPTED, down(key + 100, keyDown = true, source = Source.ASSISTIVE))
        assertEquals(Verdict.ACCEPTED, up(key + 100, key + 110, size = 0.0, lastKey = key + 105, source = Source.ASSISTIVE))
    }

    // MARK: chạm phớt

    @Test fun clipboardGraze() {
        val d = key + 600
        assertEquals("20 ms + nhẹ", Verdict.GRAZE, press(d, d + 20, size = light))
        assertEquals("150 ms", Verdict.ACCEPTED, press(d, d + 150, size = light))
        assertEquals("20 ms + tiếp xúc bình thường", Verdict.ACCEPTED, press(d, d + 20, size = normal))
        assertEquals("20 ms, máy không báo vùng tiếp xúc", Verdict.GRAZE, press(d, d + 20, size = 1.0, baseline = constant()))
        assertEquals("0 ms = chạm do máy bơm vào", Verdict.ACCEPTED, press(d, d, size = light))
    }

    @Test fun shiftGraze() {
        assertEquals("20 ms + nhẹ", Verdict.GRAZE, PressGuard.shift(20, light, usual()))
        assertEquals("20 ms + tiếp xúc bình thường", Verdict.ACCEPTED, PressGuard.shift(20, normal, usual()))
        assertEquals("90 ms", Verdict.ACCEPTED, PressGuard.shift(90, light, usual()))
        assertEquals(Verdict.GRAZE, PressGuard.shift(39, light, usual()))
        assertEquals(Verdict.ACCEPTED, PressGuard.shift(40, light, usual()))
        assertEquals("sát ngưỡng nhẹ (0,7 × 22 = 15,4)", Verdict.GRAZE, PressGuard.shift(20, 15.3, usual()))
        assertEquals(Verdict.ACCEPTED, PressGuard.shift(20, 15.5, usual()))
        assertEquals("trợ năng", Verdict.ACCEPTED, PressGuard.shift(20, light, usual(), Source.ASSISTIVE))
        assertEquals("0 ms = chạm do máy bơm vào", Verdict.ACCEPTED, PressGuard.shift(0, light, usual()))
    }

    /** Không có số đo vùng tiếp xúc dùng được ⇒ chỉ xét thời lượng. */
    @Test fun noUsableContactSizeFallsBackToDuration() {
        val few = PressGuard.Contact().apply { repeat(3) { add(20.0); add(24.0) } }      // 6 mẫu < 8
        for (b in listOf(constant(), PressGuard.Contact(), few)) {
            assertFalse(b.usable)
            assertEquals(Verdict.GRAZE, PressGuard.shift(20, normal, b))
            assertEquals(Verdict.ACCEPTED, PressGuard.shift(90, normal, b))
        }
        assertEquals("cú bấm không có số đo", Verdict.GRAZE, PressGuard.shift(20, 0.0, usual()))
    }

    @Test fun contactBaseline() {
        val c = PressGuard.Contact()
        assertNull(c.isLight(5.0))
        repeat(7) { c.add(20.0 + it % 2) }
        assertFalse("7 mẫu", c.usable)
        c.add(21.0)
        assertTrue(c.usable)
        c.add(0.0); c.add(-3.0)
        assertEquals("mẫu ≤ 0 bị bỏ", 8, c.count)
        assertEquals(20.5, c.mean, 0.6)
        assertEquals(true, c.isLight(10.0))
        assertEquals(false, c.isLight(20.0))
        repeat(64) { c.add(40.0) }                    // thói quen đổi ⇒ trung bình trượt theo
        assertEquals(40.0, c.mean, 0.5)
        assertEquals(true, c.isLight(25.0))
    }

    // MARK: cổng ⇧ + ShiftHold

    /** Đè đủ lâu ⇒ bật đúng một lần; nhấc sau đó không còn gì để quyết. */
    @Test fun gateActivatesOnceWhenHeld() {
        val g = PressGuard.Gate()
        assertFalse(g.activate())
        g.begin(1_000, light)
        assertTrue(g.pending)
        assertTrue(g.activate())
        assertFalse(g.pending)
        assertFalse(g.activate())
        assertEquals(1_000L, g.downAt)
    }

    /** Giữ ⇧, phím chữ chạm xuống 20 ms sau (lăn ngón nhanh): ⇧ bật TRƯỚC phím chữ ⇒ chữ hoa. */
    @Test fun shiftHeldWithLetterTappedMeanwhileCapitalises() {
        val g = PressGuard.Gate(); val hold = ShiftHold()
        var s = Shift.OFF
        g.begin(1_000, light)
        // phím chữ chạm xuống lúc 1 020: view gọi activate() trước khi xử lý phím chữ
        if (g.activate()) s = hold.down(s, g.downAt)
        assertEquals(Shift.ONCE, s)
        assertTrue(hold.held)
        assertNull("lăn ngón < 150 ms: chữ hoa, không phải ký tự phụ", hold.symbol('q', mapOf('q' to "1"), 1_020))
        assertEquals("giữ tiếp: ký tự phụ như cũ", "1", hold.symbol('q', mapOf('q' to "1"), 1_300))
    }

    /** Chạm đôi ⇧ vẫn ra Caps Lock: ShiftHold nhận giờ chạm THẬT, không phải lúc cổng mở. */
    @Test fun doubleTapStillGivesCapsLock() {
        val g = PressGuard.Gate(); val hold = ShiftHold()
        var s = Shift.OFF
        g.begin(1_000, normal)                                  // chạm 1: đè 80 ms ⇒ bật lúc hẹn giờ (1 040)
        if (g.activate()) s = hold.down(s, g.downAt)
        s = hold.up(s)
        assertEquals(Shift.ONCE, s)
        g.begin(1_250, normal)                                  // chạm 2: nhấc lúc 1 280 (30 ms, tiếp xúc bình thường)
        assertEquals(Verdict.ACCEPTED, g.release(1_280, usual()))
        s = hold.down(s, g.downAt)
        assertEquals(Shift.CAPS_LOCK, s)
    }

    /** Chạm phớt không tính là một lần chạm: phớt rồi bấm thật ⇒ viết hoa một lần, không phải Caps Lock. */
    @Test fun grazeDoesNotCountTowardsDoubleTap() {
        val g = PressGuard.Gate(); val hold = ShiftHold()
        var s = Shift.OFF
        g.begin(1_000, light)
        assertEquals(Verdict.GRAZE, g.release(1_020, usual()))
        assertFalse(g.pending)
        assertEquals("shift nguyên", Shift.OFF, s)
        g.begin(1_150, normal)
        assertEquals(Verdict.ACCEPTED, g.release(1_230, usual()))
        s = hold.down(s, g.downAt)
        assertEquals(Shift.ONCE, s)
    }

    /** Vùng tiếp xúc lớn dần lúc đè: cổng giữ số lớn nhất ⇒ ngón áp xuống trọn thì không còn là "nhẹ". */
    @Test fun gateKeepsLargestContact() {
        val g = PressGuard.Gate()
        g.begin(1_000, light)
        g.grow(normal); g.grow(light)
        assertEquals(normal, g.size, 0.0)
        assertEquals(Verdict.ACCEPTED, g.release(1_020, usual()))
        g.begin(2_000, light); g.cancel()
        assertFalse(g.pending)
    }

    // MARK: các nút khác trên thanh gợi ý (☰, con trỏ, 🎤, 😊 / Dịch, ⌄, nhân vật) — stripDown / stripUp / stripHold

    private fun sDown(at: Long, inside: Boolean = true, exit: Boolean = false, lastKey: Long? = key,
                      keyDown: Boolean = false, source: Source = Source.FINGER) =
        PressGuard.stripDown(inside, at, exit, lastKey, keyDown, source)

    private fun sUp(downAt: Long, at: Long, inside: Boolean = true, travel: Float = 0f, size: Double = normal,
                    exit: Boolean = false, lastKey: Long? = key, baseline: PressGuard.Contact = usual(),
                    source: Source = Source.FINGER) =
        PressGuard.stripUp(downAt, inside, at, travel, size, exit, lastKey, baseline, source)

    /** Cùng luật "đang gõ" như nút 📋: quyết ở lúc chạm xuống, cửa sổ 500 ms, không khi còn phím đè. */
    @Test fun stripButtonTypingGuard() {
        assertEquals(Verdict.TYPING, sDown(key + 100))
        assertEquals(Verdict.TYPING, sDown(key + 499))
        assertEquals(Verdict.ACCEPTED, sDown(key + 500))
        assertEquals("chưa gõ phím nào", Verdict.ACCEPTED, sDown(100, lastKey = null))
        assertEquals(Verdict.KEY_DOWN, sDown(key + 5000, keyDown = true))
        assertEquals(Verdict.OUTSIDE, sDown(key + 5000, inside = false))
    }

    /** Chạm gọn, phím gõ giữa chừng, chạm phớt — như nút 📋. */
    @Test fun stripButtonCleanTapAndGraze() {
        val d = key + 600
        assertEquals(Verdict.ACCEPTED, sUp(d, d + 120))
        assertEquals("trôi nhẹ vẫn là bấm", Verdict.ACCEPTED, sUp(d, d + 120, travel = 6f))
        assertEquals(Verdict.SLID, sUp(d, d + 120, travel = 14f))
        assertEquals("nhấc ngoài nút", Verdict.OUTSIDE, sUp(d, d + 120, inside = false, travel = 30f))
        assertEquals("có phím chạm xuống giữa lúc bấm", Verdict.TYPING, sUp(d, d + 200, lastKey = key + 700))
        assertEquals(Verdict.GRAZE, sUp(d, d + 20, size = light))
        assertEquals("ngắn nhưng tiếp xúc bình thường", Verdict.ACCEPTED, sUp(d, d + 20, size = normal))
        assertEquals("150 ms", Verdict.ACCEPTED, sUp(d, d + 150, size = light))
        assertEquals("không có số đo ⇒ chỉ thời lượng", Verdict.GRAZE, sUp(d, d + 20, size = normal, baseline = constant()))
        assertEquals(Verdict.ACCEPTED, sUp(d, d + 90, size = 0.0, baseline = PressGuard.Contact()))
    }

    /** Nút đang là LỐI RA của thứ đang mở (đóng bảng): không luật nào — trừ nhấc ngoài nút. */
    @Test fun stripButtonExitIsNeverFiltered() {
        assertEquals(Verdict.ACCEPTED, sDown(key + 100, exit = true))
        assertEquals(Verdict.ACCEPTED, sDown(key + 100, exit = true, keyDown = true))
        assertEquals(Verdict.ACCEPTED, sUp(key + 100, key + 120, travel = 14f, size = light, exit = true))
        assertEquals(Verdict.ACCEPTED, sUp(key + 100, key + 300, exit = true, lastKey = key + 200))
        assertEquals(Verdict.OUTSIDE, sUp(key + 100, key + 300, inside = false, exit = true))
        assertEquals(Verdict.ACCEPTED, PressGuard.stripHold(key + 100, exit = true, lastKey = key + 200))
    }

    /** Trợ năng / chạm không phải ngón tay: không bao giờ bị lọc. */
    @Test fun stripButtonAssistiveIsNeverFiltered() {
        assertEquals(Verdict.ACCEPTED, sDown(key + 100, keyDown = true, source = Source.ASSISTIVE))
        assertEquals(Verdict.ACCEPTED,
            sUp(key + 100, key + 110, travel = 14f, size = light, lastKey = key + 105, source = Source.ASSISTIVE))
        assertEquals(Verdict.ACCEPTED, PressGuard.stripHold(key + 100, exit = false, lastKey = key + 200, source = Source.ASSISTIVE))
    }

    /**
     * Giữ lâu (☰ = một tay trên iOS, con trỏ = một tay, 😊 / Dịch = menu): cú chạm phải qua luật "đang gõ" lúc chạm
     * xuống; có phím gõ trong lúc giữ ⇒ bỏ. Chạm phớt không liên quan.
     */
    @Test fun stripButtonHold() {
        assertEquals("bắt đầu lúc đang gõ: giữ lâu cũng không có", Verdict.TYPING, sDown(key + 200))
        val d = key + 600
        assertEquals(Verdict.ACCEPTED, sDown(d))
        assertEquals(Verdict.ACCEPTED, PressGuard.stripHold(d, exit = false, lastKey = key))
        assertEquals(Verdict.ACCEPTED, PressGuard.stripHold(d, exit = false, lastKey = null))
        assertEquals("phím gõ trong lúc giữ", Verdict.TYPING, PressGuard.stripHold(d, exit = false, lastKey = d + 200))
        assertEquals(Verdict.TYPING, PressGuard.stripHold(d, exit = false, lastKey = d))
    }

    /** Nút 📋 = nút thanh gợi ý với vùng chạm thu lại: hai đường cho cùng kết quả. */
    @Test fun clipboardIsAStripButton() {
        for (at in longArrayOf(key + 100, key + 600)) {
            assertEquals(sDown(at), down(at))
            assertEquals(sUp(at, at + 20, size = light), up(at, at + 20, size = light))
            assertEquals(sUp(at, at + 200, travel = 14f), up(at, at + 200, travel = 14f))
        }
        assertEquals(sDown(key + 600, inside = false), down(key + 600, y = 40f))
        assertEquals(sDown(key + 100, exit = true), down(key + 100, panelOpen = true))
    }

    // MARK: log Debug mode

    @Test fun logLineHasNoTypedText() {
        assertEquals("press shift dur=20ms size=10.0 base=22.0 since=180ms ignored:graze",
            PressGuard.logLine("shift", 20, 10.0, usual(), 180, Verdict.GRAZE))
        assertEquals("press clip dur=- size=- base=- since=- ignored:typing",
            PressGuard.logLine("clip", null, 0.0, PressGuard.Contact(), null, Verdict.TYPING))
        assertEquals("press clip dur=150ms size=1.0 base=- since=900ms accepted",
            PressGuard.logLine("clip", 150, 1.0, constant(), 900, Verdict.ACCEPTED))
        assertEquals("press dismiss dur=120ms size=21.5 base=22.0 since=200ms ignored:typing",
            PressGuard.logLine("dismiss", 120, 21.5, usual(), 200, Verdict.TYPING))
    }
}
