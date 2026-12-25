package com.viettelex.android.ime

import org.junit.Assert.assertNull
import org.junit.Assert.assertSame
import org.junit.Assert.assertTrue
import org.junit.Test

/** Chọn phím theo ngữ cảnh trên layout Android thật (logic: keyboard/TouchTarget.kt). */
class SmartTouchTest {
    private val keys = KeyLayout.build(LayoutConfig(Plane.LETTERS, 390f, KeyLayout.keyAreaDp(false, false, 0), 1f))
    private fun key(c: String) = keys.first { it.kind == KeyKind.LETTER && it.label == c }
    private val onlyW: (Char) -> Float? = { if (it == 'w') 1f else 0f }

    @Test fun centerKeepsNearestEvenAgainstPrior() {
        val q = key("q")
        val cx = (q.left + q.right) / 2; val cy = (q.top + q.bottom) / 2
        assertSame(q, SmartTouch.refine(keys, q, cx, cy, onlyW))
    }

    @Test fun borderFollowsPrior() {
        val q = key("q"); val w = key("w")
        val cy = (q.top + q.bottom) / 2
        val x = q.right - 0.05f * (q.right - q.left)
        assertSame(w, SmartTouch.refine(keys, q, x, cy, onlyW))
        // Không prior / prior không biết ⇒ giữ phím gần nhất.
        assertSame(q, SmartTouch.refine(keys, q, x, cy, null))
        assertSame(q, SmartTouch.refine(keys, q, x, cy) { null })
    }

    @Test fun nonLetterUntouched() {
        val shift = keys.first { it.kind == KeyKind.SHIFT }
        assertSame(shift, SmartTouch.refine(keys, shift, shift.right - 1f, (shift.top + shift.bottom) / 2, onlyW))
    }

    // MARK: khe trên phím cách (SpaceGap)

    /** Mọi bố cục: trong khe ⇒ phím cách của đúng nửa; trong khung chữ, trong phím cách, ngoài bề ngang ⇒ không. */
    @Test fun spaceInGapAllLayouts() {
        fun area(landscape: Boolean) = KeyLayout.keyAreaDp(false, landscape, 0)
        val cfgs = listOf(
            LayoutConfig(Plane.LETTERS, 411f, area(false), 1f),
            LayoutConfig(Plane.LETTERS, 411f, area(false), 1f, oneHand = OneHandSide.LEFT),
            LayoutConfig(Plane.LETTERS, 411f, area(false), 1f, oneHand = OneHandSide.RIGHT),
            LayoutConfig(Plane.LETTERS, 891f, area(true), 1f),
            LayoutConfig(Plane.LETTERS, 891f, area(true), 1f, split = true),
            LayoutConfig(Plane.LETTERS, 1000f, KeyLayout.keyAreaDp(true, false, 0), 1f, tablet = true),
            LayoutConfig(Plane.LETTERS, 1000f, KeyLayout.keyAreaDp(true, false, 0), 1f, tablet = true, split = true),
        )
        for (c in cfgs) {
            val ks = KeyLayout.build(c); var n = 0
            for (s in ks.filter { it.kind == KeyKind.SPACE }) for (l in ks) {
                if (l.kind != KeyKind.LETTER || l.top > s.top || s.top - l.bottom > 30f) continue      // hàng chữ cuối
                val x = (maxOf(l.left, s.left) + minOf(l.right, s.right)) / 2
                if (maxOf(l.left, s.left) >= minOf(l.right, s.right)) continue
                if (l.bottom >= s.top) continue
                n++
                for (y in listOf(l.bottom, (l.bottom + s.top) / 2, s.top - 0.1f)) {
                    assertSame("$c ${l.label}", s, SmartTouch.spaceInGap(ks, l, x, y) { it == l.label[0] })
                    assertNull("từ còn đi tiếp", SmartTouch.spaceInGap(ks, l, x, y) { false })
                }
                val never: (Char) -> Boolean = { throw AssertionError("ngoài khe không được hỏi từ") }
                assertNull("trong khung ${l.label}", SmartTouch.spaceInGap(ks, l, x, l.bottom - 0.1f, never))
                assertNull(SmartTouch.spaceInGap(ks, l, x, s.top, never))
                assertNull(SmartTouch.spaceInGap(ks, l, s.left - 0.5f, (l.bottom + s.top) / 2, never).takeIf { ks.count { it.kind == KeyKind.SPACE } == 1 })
            }
            assertTrue("$c: $n phím chữ trên phím cách", n >= 2)
        }
    }
}
