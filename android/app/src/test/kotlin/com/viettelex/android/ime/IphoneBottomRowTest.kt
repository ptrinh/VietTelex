package com.viettelex.android.ime

import com.viettelex.keyboard.SpaceSideKey
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * "Hàng đáy kiểu iPhone" (thư góp ý 01/12/2026, người dùng song song iPhone + Android): bàn 123 /
 * #+= bỏ "," "." cạnh phím cách (hàng 3 đã có), Enter rộng 20 % (trước 25 % — bấm nhầm, 12/2026).
 * Mặc định TẮT ⇒ bố cục y như cũ.
 */
class IphoneBottomRowTest {
    private fun cfg(plane: Plane, on: Boolean, tablet: Boolean = false, kind: InputKind = InputKind.NORMAL,
                    side: SpaceSideKey = SpaceSideKey.DEFAULT, wDp: Float = 411f, d: Float = 2.625f) =
        LayoutConfig(plane, wDp * d, d * KeyLayout.keyAreaDp(tablet, false, 0, false), d, kind,
            tablet = tablet, spaceSideKey = side, iphoneBottomRow = on)

    private fun bottom(c: LayoutConfig): List<LaidKey> {
        val keys = KeyLayout.build(c)
        val top = keys.maxOf { it.top }
        return keys.filter { it.top == top }.sortedBy { it.left }
    }

    @Test fun offByDefaultAndUnchanged() {
        assertFalse(LayoutConfig(Plane.LETTERS, 411f, 224f, 1f).iphoneBottomRow)
        for (plane in listOf(Plane.LETTERS, Plane.NUMBERS, Plane.SYMBOLS)) {
            val row = bottom(cfg(plane, on = false))
            val ret = row.first { it.kind == KeyKind.RETURN }
            assertEquals("$plane", 0.15f, (ret.right - ret.left) / (411f * 2.625f), 0.001f)
        }
        assertTrue(bottom(cfg(Plane.NUMBERS, on = false)).any { it.kind == KeyKind.PUNCT && it.label == "," })
    }

    @Test fun symbolPlanesDropCommaAndPeriodBesideSpace() {
        for (plane in listOf(Plane.NUMBERS, Plane.SYMBOLS)) {
            val row = bottom(cfg(plane, on = true))
            assertTrue("$plane", row.none { it.kind == KeyKind.PUNCT })
            // "," "." vẫn gõ được: hàng 3 bàn 123 (#195: bàn #+= không lặp lại).
            val all = KeyLayout.build(cfg(Plane.NUMBERS, on = true)).filter { it.kind == KeyKind.CHAR }.map { it.label }
            assertTrue("$plane", "," in all && "." in all)
        }
    }

    /** Bàn chữ: phím cạnh dấu cách vẫn theo "Phím cạnh dấu cách"; chỉ Enter rộng ra. */
    @Test fun lettersKeepTheSideKeyAndWidenEnter() {
        for (side in SpaceSideKey.entries) {
            val off = bottom(cfg(Plane.LETTERS, on = false, side = side))
            val on = bottom(cfg(Plane.LETTERS, on = true, side = side))
            assertEquals("$side", off.filter { it.kind == KeyKind.PUNCT }.map { it.label },
                on.filter { it.kind == KeyKind.PUNCT }.map { it.label })
            val ret = on.first { it.kind == KeyKind.RETURN }
            assertEquals("$side", KeyLayout.IPHONE_RETURN, (ret.right - ret.left) / (411f * 2.625f), 0.001f)
            // Phím cách co lại nhưng vẫn là phím rộng nhất hàng, không phím nào chồng nhau.
            val space = on.first { it.kind == KeyKind.SPACE }
            assertTrue("$side", on.all { it === space || (it.right - it.left) <= (space.right - space.left) })
            for (i in 1 until on.size) assertTrue("$side", on[i].left >= on[i - 1].right)
        }
    }

    /** Ô địa chỉ: bỏ "/" (chỉ còn "." như iPhone) ⇒ phím cách rộng lại; ô email giữ "@"; tắt ⇒ y như cũ. */
    @Test fun urlFieldDropsSlashBesideSpace() {
        val off = bottom(cfg(Plane.LETTERS, on = false, kind = InputKind.URL))
        val on = bottom(cfg(Plane.LETTERS, on = true, kind = InputKind.URL))
        assertEquals(listOf("/", "."), off.filter { it.kind == KeyKind.PUNCT }.map { it.label })
        assertEquals(listOf("."), on.filter { it.kind == KeyKind.PUNCT }.map { it.label })
        val space = on.first { it.kind == KeyKind.SPACE }
        assertTrue((space.right - space.left) / (411f * 2.625f) > 0.33f)
        // "/" vẫn gõ được ở bàn 123.
        assertTrue("/" in KeyLayout.build(cfg(Plane.NUMBERS, on = true, kind = InputKind.URL)).map { it.label })
        assertEquals(listOf("@", "."),
            bottom(cfg(Plane.LETTERS, on = true, kind = InputKind.EMAIL)).filter { it.kind == KeyKind.PUNCT }.map { it.label })
    }

    /** Thư góp ý 03/12/2026: ô địa chỉ, phím cách lệch trái ⇒ ngón cái phải bấm nhầm ".". Phím cách phải nằm giữa hàng. */
    @Test fun urlFieldSpaceIsCentred() {
        val w = 411f * 2.625f
        val on = bottom(cfg(Plane.LETTERS, on = true, kind = InputKind.URL))
        val space = on.first { it.kind == KeyKind.SPACE }
        assertEquals(0.5f, (space.left + space.right) / 2 / w, 0.01f)
        assertTrue((space.right - space.left) / w > 0.42f)
        assertEquals(listOf("."), on.filter { it.kind == KeyKind.PUNCT }.map { it.label })
        // Enter không hẹp hơn mặc định, không rộng hơn kiểu iPhone.
        assertEquals(0.15f, KeyLayout.iphoneUrlReturn(0.15f + 0.10f + 0.10f), 0.001f)   // ?123 + 😊 + "."
        // Thêm 🌐: Enter 25 % (trần riêng ô địa chỉ, rộng hơn IPHONE_RETURN) để phím cách vẫn nằm giữa.
        assertEquals(0.25f, KeyLayout.iphoneUrlReturn(0.15f + 0.10f + 0.10f + 0.10f), 0.001f)
        val globe = bottom(cfg(Plane.LETTERS, on = true, kind = InputKind.URL).copy(needsGlobe = true))
        val gs = globe.first { it.kind == KeyKind.SPACE }
        assertEquals(0.5f, (gs.left + gs.right) / 2 / w, 0.01f)
        assertEquals(0.15f, KeyLayout.iphoneUrlReturn(0.15f + 0.10f), 0.001f)   // 😊 ở thanh trên
        // Ô thường không đổi: Enter vẫn IPHONE_RETURN.
        val ret = bottom(cfg(Plane.LETTERS, on = true)).first { it.kind == KeyKind.RETURN }
        assertEquals(KeyLayout.IPHONE_RETURN, (ret.right - ret.left) / w, 0.001f)
    }

    /** Thư góp ý 12/2026: Enter 25 % hay bị bấm nhầm ⇒ 20 %, phần dư cộng hết vào phím cách. */
    @Test fun enterNarrowedSpaceWider() {
        val w = 411f * 2.625f
        assertEquals(0.20f, KeyLayout.IPHONE_RETURN, 0.0001f)
        for (side in SpaceSideKey.entries) for (plane in listOf(Plane.LETTERS, Plane.NUMBERS, Plane.SYMBOLS)) {
            val on = bottom(cfg(plane, on = true, side = side))
            val ret = on.first { it.kind == KeyKind.RETURN }
            assertEquals("$plane $side", 0.20f, (ret.right - ret.left) / w, 0.001f)
            // Bàn chữ: phím cách chỉ hẹp hơn lúc TẮT đúng phần Enter rộng thêm — 5 % hàng (Enter 25 % cũ: 10 %).
            if (plane == Plane.LETTERS) {
                val sw = on.first { it.kind == KeyKind.SPACE }.let { it.right - it.left }
                val off = bottom(cfg(plane, on = false, side = side)).first { it.kind == KeyKind.SPACE }.let { it.right - it.left }
                assertEquals("$side", 0.05f, (off - sw) / w, 0.001f)
            }
            // Vẫn rộng hơn Enter mặc định.
            assertTrue("$plane $side", (ret.right - ret.left) / w > 0.15f)
        }
    }

    @Test fun narrowPhonesStillFit() {
        for (plane in listOf(Plane.LETTERS, Plane.NUMBERS, Plane.SYMBOLS)) for (w in listOf(320f, 360f)) {
            val row = bottom(cfg(plane, on = true, side = SpaceSideKey.BOTH, wDp = w, d = 2f))
            for (i in 1 until row.size) assertTrue("$plane $w", row[i].left >= row[i - 1].right)
            assertTrue("$plane $w", row.last().right <= w * 2f + 0.5f)
            val space = row.first { it.kind == KeyKind.SPACE }
            assertTrue("$plane $w", space.right - space.left > 0.2f * w * 2f)
        }
    }

    @Test fun tabletIgnoresTheSwitch() {
        for (plane in listOf(Plane.LETTERS, Plane.NUMBERS, Plane.SYMBOLS)) {
            val on = KeyLayout.build(cfg(plane, on = true, tablet = true, wDp = 800f, d = 2f)).map { it.toString() }
            val off = KeyLayout.build(cfg(plane, on = false, tablet = true, wDp = 800f, d = 2f)).map { it.toString() }
            assertEquals("$plane", off, on)
        }
    }
}
