package com.viettelex.android.ime

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class SelectionTrackerTest {

    @Test fun ownEditIsNotExternal() {
        val t = SelectionTracker()
        t.reset(0, 0)
        t.inserted(1)                       // "a"
        assertFalse(t.onUpdate(1, 1))
    }

    @Test fun belatedUpdatesWhileTypingFast() {
        // Gõ nhanh: 3 edit gửi đi trước khi update đầu tiên về — không được reset.
        val t = SelectionTracker()
        t.reset(10, 10)
        t.inserted(1)                       // 11
        t.deleted(1); t.inserted(1)         // v → ư: 10, 11
        t.inserted(1)                       // 12
        assertFalse(t.onUpdate(11, 11))
        assertFalse(t.onUpdate(11, 11))     // update giữa batch cũng khớp mốc
        assertFalse(t.onUpdate(12, 12))
    }

    @Test fun intermediateDeleteStateAccepted() {
        // App không tôn trọng batch edit ⇒ báo cả trạng thái sau delete.
        val t = SelectionTracker()
        t.reset(5, 5)
        t.deleted(2); t.inserted(3)         // 3 → 6
        assertFalse(t.onUpdate(3, 3))
        assertFalse(t.onUpdate(6, 6))
    }

    @Test fun tapElsewhereIsExternal() {
        val t = SelectionTracker()
        t.reset(4, 4)
        t.inserted(1)
        assertFalse(t.onUpdate(5, 5))
        assertTrue(t.onUpdate(0, 0))
    }

    /**
     * Mạng xã hội báo lỗi (12/12/2026): gõ "lam lúc", chạm lại sau "lam" để thêm dấu thì phím dấu
     * thành chữ. App bỏ sót update cho edit của mình ⇒ mốc cũ (3) nằm lại; cú chạm vài giây sau
     * đúng vị trí đó không được nhận là của mình. Update đến kịp vẫn khớp như cũ.
     */
    @Test fun staleExpectedPositionDoesNotSwallowALaterTap() {
        var now = 0L
        val t = SelectionTracker { now }
        t.reset(0, 0)
        t.inserted(3)                       // "lam" — app không báo
        t.inserted(1); t.inserted(3)        // " lúc" — app không báo
        now = 150
        assertFalse("update kịp của mình", t.onUpdate(7, 7))
        t.inserted(1)                       // " " — app không báo
        now = 5_000
        assertTrue("chạm sau \"lam\" vài giây sau là đổi từ ngoài", t.onUpdate(3, 3))
    }

    @Test fun staleWildcardDoesNotSwallowALaterTap() {
        var now = 0L
        val t = SelectionTracker { now }
        t.reset(5, 5)
        t.unknown()                         // ENTER / KEYCODE_DEL — app không báo
        now = 100
        assertFalse(SelectionTracker { now }.also { it.reset(5, 5); it.unknown() }.onUpdate(9, 9))
        now = 4_000
        assertTrue(t.onUpdate(2, 2))
    }

    @Test fun selectionIsExternal() {
        val t = SelectionTracker()
        t.reset(4, 4)
        assertTrue(t.onUpdate(0, 4))
    }

    @Test fun wildcardAcceptsUnknownDelta() {
        val t = SelectionTracker()
        t.reset(8, 8)
        t.unknown()                          // KEYCODE_DEL xoá emoji 2 đơn vị
        assertFalse(t.onUpdate(6, 6))
        // sau đó con trỏ đã biết lại: edit kế khớp chính xác
        t.inserted(1)
        assertFalse(t.onUpdate(7, 7))
        assertTrue(t.onUpdate(2, 2))
    }

    @Test fun unknownStartUsesWildcards() {
        val t = SelectionTracker()
        t.reset(-1, -1)
        t.inserted(1)
        assertFalse(t.onUpdate(42, 42))
        t.inserted(1)
        assertFalse(t.onUpdate(43, 43))
    }

    @Test fun duplicateReportIgnored() {
        val t = SelectionTracker()
        t.reset(3, 3)
        assertFalse(t.onUpdate(3, 3))
    }

    @Test fun ownSelectionIsNotExternal() {
        // Vuốt ⌫ bôi đen bằng setSelection: update range khớp mốc ⇒ không reset engine.
        val t = SelectionTracker()
        t.reset(12, 12)
        t.selectedByMe(9, 12)
        t.selectedByMe(4, 12)
        assertFalse(t.onUpdate(9, 12))
        assertTrue(t.hasSelection)           // còn mốc sau ⇒ giữ selection dự đoán (4..12)
        assertFalse(t.onUpdate(4, 12))
        assertTrue(t.hasSelection)
        t.movedTo(12)                         // huỷ: thu về con trỏ cũ
        assertFalse(t.onUpdate(12, 12))
        assertEquals(12, t.cursor)
        assertTrue(t.onUpdate(2, 12))         // selection user tự kéo: đổi từ ngoài
    }
}
