package com.viettelex.android.ui

import com.viettelex.android.ui.BottomOverlays.Dock
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * #232: vuốt xoá mẫu câu hiện thanh báo "Đã xoá mẫu câu · Hoàn tác", nhưng nút nổi "Gõ thử" nằm cùng mức (cách
 * đáy 76 dp) và vẽ sau ⇒ đè lên chữ "Hoàn tác", không bấm được. Giờ thanh báo luôn nằm trên lớp nổi sát đáy.
 */
class BottomOverlaysTest {
    private val pillDp = 40f
    private val fieldDp = 48f

    private fun height(d: Dock) = when (d) { Dock.NONE -> 0f; Dock.PILL -> pillDp; Dock.FIELD -> fieldDp }

    /** Mọi trạng thái (gõ thử × bàn phím × trang Plus): dải dọc của thanh báo không chạm dải của lớp bên dưới. */
    @Test fun snackbarNeverSharesABandWithTheDock() {
        for (tryTyping in listOf(false, true)) for (kb in listOf(false, true)) for (plus in listOf(false, true)) {
            val dock = BottomOverlays.dock(tryTyping, kb, plus)
            val base = BottomOverlays.baseBottomDp(kb).toFloat()
            val dockTop = base + height(dock)
            val snack = BottomOverlays.snackbarBottomDp(kb, dock, height(dock))
            val what = "tryTyping=$tryTyping keyboard=$kb plus=$plus dock=$dock"
            if (dock == Dock.NONE) assertEquals(what, base, snack, 0f)
            else assertTrue("$what: thanh báo ($snack) phải ở trên lớp sát đáy ($dockTop)", snack >= dockTop + BottomOverlays.GAP_DP)
        }
    }

    /** Ca trong video báo lỗi: bàn phím ẩn, không gõ thử ⇒ có nút "Gõ thử"; thanh báo nằm trên nút, không cùng mức. */
    @Test fun reportedCaseSnackbarSitsAboveThePill() {
        val dock = BottomOverlays.dock(tryTyping = false, keyboardShown = false, showPlus = false)
        assertEquals(Dock.PILL, dock)
        assertEquals(76, BottomOverlays.baseBottomDp(false))
        assertEquals(76f + pillDp + 8f, BottomOverlays.snackbarBottomDp(false, dock, pillDp), 0f)
    }

    /** Đang gõ thử (bàn phím hiện hay ẩn): ô gõ nằm sát đáy, thanh báo trên ô gõ — kể cả khi ô cao lên 3 dòng. */
    @Test fun tryTypingFieldKeepsSnackbarVisible() {
        for (kb in listOf(false, true)) {
            assertEquals(Dock.FIELD, BottomOverlays.dock(true, kb, false))
            assertEquals(Dock.FIELD, BottomOverlays.dock(true, kb, true))
            val base = BottomOverlays.baseBottomDp(kb)
            for (h in listOf(48f, 72f, 96f))
                assertEquals(base + h + 8f, BottomOverlays.snackbarBottomDp(kb, Dock.FIELD, h), 0f)
        }
        assertEquals(8, BottomOverlays.baseBottomDp(true))
    }

    /** Bàn phím hiện mà không gõ thử (đang sửa một mẫu câu), hoặc trang Plus: không có lớp nào ⇒ vị trí cũ. */
    @Test fun noDockKeepsOldPosition() {
        assertEquals(Dock.NONE, BottomOverlays.dock(false, true, false))
        assertEquals(Dock.NONE, BottomOverlays.dock(false, true, true))
        assertEquals(Dock.NONE, BottomOverlays.dock(false, false, true))
        assertEquals(8f, BottomOverlays.snackbarBottomDp(true, Dock.NONE, 123f), 0f)
        assertEquals(76f, BottomOverlays.snackbarBottomDp(false, Dock.NONE, 123f), 0f)
    }

    /** Chưa đo xong (0) hay số đo âm: không bao giờ thấp hơn mép dưới của lớp sát đáy. */
    @Test fun unmeasuredDockStillClearsTheBase() {
        assertEquals(84f, BottomOverlays.snackbarBottomDp(false, Dock.PILL, 0f), 0f)
        assertEquals(84f, BottomOverlays.snackbarBottomDp(false, Dock.PILL, -5f), 0f)
    }
}
