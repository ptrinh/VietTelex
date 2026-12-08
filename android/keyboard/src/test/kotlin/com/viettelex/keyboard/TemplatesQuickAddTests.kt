package com.viettelex.keyboard

import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** Nút "+" bảng ☰: thêm mẫu câu từ vùng chọn / clipboard ngay trên bàn phím. */
class TemplatesQuickAddTests {
    @AfterTest fun reset() { L10n.lang = L10n.DEFAULT }

    private val a = TemplateItem("👋", "Chào buổi sáng")

    @Test fun selectionWinsAndClipIsReadLazily() {
        var reads = 0
        val clip = { reads++; "từ clipboard" }
        assertEquals("đang chọn", Templates.quickSource("  đang chọn \n", clip))
        assertEquals(0, reads, "có vùng chọn ⇒ không đọc clipboard")
        assertEquals("từ clipboard", Templates.quickSource(null, clip))
        assertEquals("từ clipboard", Templates.quickSource("   ", clip))
        assertEquals(2, reads)
    }

    @Test fun nothingUsable() {
        assertNull(Templates.quickSource(null) { null })
        assertNull(Templates.quickSource("") { " \n " })
        val long = "x".repeat(Templates.IMPORT_MAX_CHARS + 1)
        assertNull(Templates.quickSource(long) { long })
        assertEquals("ngắn", Templates.quickSource(long) { "ngắn" })
    }

    @Test fun addsAtEndWithoutLabel() {
        val (list, msg) = Templates.quickAdd(listOf(a), "Em gọi lại sau")
        assertEquals(listOf(a, TemplateItem("", "Em gọi lại sau")), list)
        assertEquals("Đã thêm mẫu câu", msg)
    }

    @Test fun duplicateAndEmptyDoNotWrite() {
        val (dup, dupMsg) = Templates.quickAdd(listOf(a), "Chào buổi sáng")
        assertNull(dup)
        assertEquals("Mẫu câu đã có (dòng 1)", dupMsg)
        val (none, noneMsg) = Templates.quickAdd(listOf(a), null)
        assertNull(none)
        assertEquals("Chọn chữ hoặc copy trước để thêm mẫu câu", noneMsg)
        assertTrue(noneMsg.length <= 60, "câu báo ngắn — vừa thanh gợi ý")
    }

    @Test fun english() {
        L10n.lang = L10n.EN
        assertEquals("Snippet added", Templates.quickAdd(emptyList(), "x").second)
        assertEquals("Snippet already exists (row 1)", Templates.quickAdd(listOf(a), a.text).second)
        assertEquals("Select or copy text first to add a snippet", Templates.quickAdd(emptyList(), null).second)
    }

    /** Giữ dòng bảng clipboard: mục ảnh / mục bí mật không lưu được thành mẫu. */
    @Test fun clipSourceSkipsImagesAndSensitive() {
        assertEquals("Em gọi lại sau", Templates.clipSource(ClipboardHistory.Item(" Em gọi lại sau\n", 1, pinned = false, sensitive = false)))
        assertNull(Templates.clipSource(ClipboardHistory.Item("hunter2", 1, pinned = false, sensitive = true)))
        assertNull(Templates.clipSource(ClipboardHistory.Item(ClipImages.key("0123456789abcdef0123456789abcdef.png"), 1, pinned = true, sensitive = false)))
        assertNull(Templates.clipSource(ClipboardHistory.Item("  ", 1, pinned = false, sensitive = false)))
    }
}
