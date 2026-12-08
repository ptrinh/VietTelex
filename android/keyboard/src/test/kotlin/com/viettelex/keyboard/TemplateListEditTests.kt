package com.viettelex.keyboard

import org.junit.Assert.assertEquals
import org.junit.Assert.assertSame
import org.junit.Test

/** Chế độ "Sửa" tab Mẫu Câu: xoá nhiều, đưa lên đầu, ↑ ↓ / kéo ≡ đổi thứ tự. */
class TemplateListEditTests {
    private val a = TemplateItem("👋", "Chào buổi sáng")
    private val b = TemplateItem("", "Cảm ơn nhiều nhé!")
    private val c = TemplateItem("📞", "Em gọi lại sau")
    private val d = TemplateItem("✅", "Đã nhận")
    private val all = listOf(a, b, c, d)

    @Test fun removesSelectedKeepsOrder() {
        assertEquals(listOf(a, d), TemplateListEdit.removing(all, setOf(c, b)))
        assertEquals(emptyList<TemplateItem>(), TemplateListEdit.removing(all, all.toSet()))
        assertSame(all, TemplateListEdit.removing(all, emptySet()))
        // Mục lạ (đã bị xoá nơi khác) không làm hỏng gì.
        assertEquals(listOf(a, b, c), TemplateListEdit.removing(all, setOf(d, TemplateItem("", "x"))))
    }

    @Test fun moveUpDownAndClamp() {
        assertEquals(listOf(b, a, c, d), TemplateListEdit.moved(all, 1, 0))
        assertEquals(listOf(a, c, b, d), TemplateListEdit.moved(all, 1, 2))
        assertEquals(listOf(b, c, d, a), TemplateListEdit.moved(all, 0, 99))
        assertSame(all, TemplateListEdit.moved(all, 0, -1))
        assertSame(all, TemplateListEdit.moved(all, 3, 4))
        assertSame(all, TemplateListEdit.moved(all, 7, 0))
    }

    @Test fun selectedToTopKeepsRelativeOrder() {
        assertEquals(listOf(b, d, a, c), TemplateListEdit.movedToTop(all, setOf(d, b)))
        assertSame(all, TemplateListEdit.movedToTop(all, emptySet()))
    }

    /** Thứ tự mới phải giữ qua lưu pref (JSON, cũng là dữ liệu sao lưu) và export/import YAML. */
    @Test fun orderSurvivesStorageAndExport() {
        val reordered = TemplateListEdit.movedToTop(TemplateListEdit.moved(all, 0, 3), setOf(c))
        assertEquals(listOf(c, b, d, a), reordered)
        assertEquals(reordered, Templates.fromJson(Templates.toJson(reordered)))
        assertEquals(reordered, Templates.parseYAML(Templates.exportYAML(reordered)))
    }

    @Test fun toggleAllAndPrune() {
        assertEquals(all.toSet(), TemplateListEdit.toggleAll(all, setOf(a)))
        assertEquals(emptySet<TemplateItem>(), TemplateListEdit.toggleAll(all, all.toSet()))
        assertEquals(emptySet<TemplateItem>(), TemplateListEdit.toggleAll(emptyList(), emptySet()))
        assertEquals(setOf(a), TemplateListEdit.pruned(listOf(a, c), setOf(a, b)))
    }

    /** Kéo-thả, dòng cao khác nhau (dòng 1 là mẫu câu 3 dòng): đổi chỗ khi vượt nửa dòng kề bên. */
    @Test fun dropIndexUnequalHeights() {
        val h = listOf(40, 120, 40, 60)
        assertEquals(0, TemplateListEdit.dropIndex(h, 0, 0f))
        assertEquals(0, TemplateListEdit.dropIndex(h, 0, 59f))     // chưa quá nửa dòng 1 (60)
        assertEquals(1, TemplateListEdit.dropIndex(h, 0, 61f))
        assertEquals(1, TemplateListEdit.dropIndex(h, 0, 139f))    // 120 + 20 (nửa dòng 2) = 140
        assertEquals(2, TemplateListEdit.dropIndex(h, 0, 141f))
        assertEquals(2, TemplateListEdit.dropIndex(h, 3, -21f))    // lên: quá 40/2 → dòng 2
        assertEquals(2, TemplateListEdit.dropIndex(h, 3, -99f))    // chưa quá 40 + 120/2
        assertEquals(1, TemplateListEdit.dropIndex(h, 3, -101f))
        assertEquals(0, TemplateListEdit.dropIndex(h, 2, -141f))   // 120 + 20
        assertEquals(1, TemplateListEdit.dropIndex(h, 2, -139f))
        // Dùng thẳng cho moved(): kéo dòng 0 xuống quá dòng 2 ⇒ a đứng sau c.
        assertEquals(listOf(b, c, a, d), TemplateListEdit.moved(all, 0, TemplateListEdit.dropIndex(h, 0, 141f)))
    }

    @Test fun dropIndexClampsAtBothEnds() {
        val h = listOf(40, 120, 40, 60)
        assertEquals(3, TemplateListEdit.dropIndex(h, 0, 10_000f))
        assertEquals(0, TemplateListEdit.dropIndex(h, 3, -10_000f))
        assertEquals(0, TemplateListEdit.dropIndex(h, 0, -500f))   // dòng đầu kéo lên: đứng yên
        assertEquals(3, TemplateListEdit.dropIndex(h, 3, 500f))    // dòng cuối kéo xuống: đứng yên
        assertEquals(5, TemplateListEdit.dropIndex(h, 5, 100f))    // chỉ số sai: trả nguyên
        assertEquals(0, TemplateListEdit.dropIndex(emptyList(), 0, 100f))
        assertEquals(220f, TemplateListEdit.clampedDy(h, 0, 999f), 0f)
        assertEquals(-200f, TemplateListEdit.clampedDy(h, 3, -999f), 0f)
        assertEquals(-40f, TemplateListEdit.clampedDy(h, 1, -999f), 0f)
        assertEquals(30f, TemplateListEdit.clampedDy(h, 1, 30f), 0f)
        assertEquals(0f, TemplateListEdit.clampedDy(h, 9, 30f), 0f)
    }

    /** Các dòng nằm giữa chỗ cũ và chỗ đích dịch đúng bằng chiều cao dòng đang kéo. */
    @Test fun neighboursShiftToMakeRoom() {
        // Kéo dòng 1 (cao 120) xuống tới 3: dòng 2, 3 lên 120; dòng 0 đứng yên.
        assertEquals(listOf(0, 0, -120, -120), (0..3).map { TemplateListEdit.shift(it, 1, 3, 120) })
        // Kéo dòng 3 (cao 60) lên tới 1: dòng 1, 2 xuống 60.
        assertEquals(listOf(0, 60, 60, 0), (0..3).map { TemplateListEdit.shift(it, 3, 1, 60) })
        assertEquals(listOf(0, 0, 0, 0), (0..3).map { TemplateListEdit.shift(it, 2, 2, 60) })
    }
}
