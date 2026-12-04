package com.viettelex.android.ime

import com.viettelex.keyboard.SpaceSideKey
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** "Phím cạnh dấu cách" = "@" (#193, 04/12/2026): "@" bên trái + "." bên phải phím cách ở ô thường. */
class AtSideKeyTest {
    private fun cfg(side: SpaceSideKey, kind: InputKind = InputKind.NORMAL, plane: Plane = Plane.LETTERS,
                    wDp: Float = 411f, d: Float = 2.625f) =
        LayoutConfig(plane, wDp * d, d * KeyLayout.keyAreaDp(false, false, 0, false), d, kind, spaceSideKey = side)

    private fun bottom(c: LayoutConfig): List<LaidKey> {
        val keys = KeyLayout.build(c)
        val top = keys.maxOf { it.top }
        return keys.filter { it.top == top }.sortedBy { it.left }
    }

    @Test fun atOnTheLeftPeriodOnTheRight() {
        val row = bottom(cfg(SpaceSideKey.AT))
        val space = row.first { it.kind == KeyKind.SPACE }
        val at = row.first { it.kind == KeyKind.PUNCT && it.label == "@" }
        val dot = row.first { it.kind == KeyKind.PUNCT && it.label == "." }
        assertTrue(at.right <= space.left && dot.left >= space.right)
        assertEquals("@", at.insert)
        assertTrue("không còn phím phẩy riêng", row.none { it.label == "," })
        for (i in 1 until row.size) assertTrue(row[i].left >= row[i - 1].right)
        // Phím cách vẫn là phím rộng nhất, kể cả máy hẹp.
        val narrow = bottom(cfg(SpaceSideKey.AT, wDp = 320f, d = 2f))
        val sp = narrow.first { it.kind == KeyKind.SPACE }
        assertTrue(narrow.all { it === sp || (it.right - it.left) <= (sp.right - sp.left) })
    }

    /** "." có popup dấu câu ("," chọn sẵn) vì hàng đáy không còn ","; mặc định (Phẩy) thì không. */
    @Test fun periodKeepsTheCommaPopup() {
        assertTrue(SpaceSideKey.AT.periodHasPopup)
        assertTrue(SpaceSideKey.PERIOD.periodHasPopup)
        assertFalse(SpaceSideKey.COMMA.periodHasPopup)
        assertFalse(SpaceSideKey.BOTH.periodHasPopup)
        assertEquals(SpaceSideKey.AT, SpaceSideKey.of("at"))
    }

    /** Ô email / URL và bàn số không theo tuỳ chọn. */
    @Test fun otherFieldsUnchanged() {
        for (kind in listOf(InputKind.EMAIL, InputKind.URL))
            assertEquals(bottom(cfg(SpaceSideKey.COMMA, kind)).map { it.label }, bottom(cfg(SpaceSideKey.AT, kind)).map { it.label })
        assertEquals(bottom(cfg(SpaceSideKey.COMMA, plane = Plane.NUMBERS)).map { it.label },
            bottom(cfg(SpaceSideKey.AT, plane = Plane.NUMBERS)).map { it.label })
    }
}
