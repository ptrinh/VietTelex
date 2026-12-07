package com.viettelex.keyboard

import org.junit.Assert.assertEquals
import org.junit.Assert.assertSame
import org.junit.Test

/** Chế độ "Sửa" tab Mẫu Câu: xoá nhiều, đưa lên đầu, ↑ ↓ đổi thứ tự. */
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
}
