package com.viettelex.android.ime

import android.view.View
import androidx.test.core.app.ApplicationProvider
import com.viettelex.keyboard.ClipboardHistory
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner

/**
 * Bảng clipboard tái dùng dòng (lịch sử 20 → 100 mục, 22/11/2026): 100 mục không dựng 100 dòng view một lượt.
 * iOS ClipboardHistoryTests.testPanelBuildsOnlyVisibleRows.
 */
@RunWith(RobolectricTestRunner::class)
class ClipboardPaneTest {
    private val ctx get() = ApplicationProvider.getApplicationContext<android.content.Context>()

    private fun pane() = ClipboardPane(ctx, ImeTheme(ctx)).also { layout(it) }

    private fun layout(v: View) {
        v.measure(View.MeasureSpec.makeMeasureSpec(400, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(300, View.MeasureSpec.EXACTLY))
        v.layout(0, 0, 400, 300)
    }

    @Test fun buildsOnlyVisibleRows() {
        val p = pane()
        val items = (0 until 100).map { ClipboardHistory.Item("mục $it", it.toLong(), pinned = it == 0, sensitive = false) }
        p.show(items, enabled = true, incognito = false)
        layout(p)
        assertEquals(100, p.rowCount)
        assertTrue("có dòng được dựng", p.builtRowCount > 0)
        assertTrue("chỉ dựng các dòng đang thấy: ${p.builtRowCount}", p.builtRowCount < 30)
    }

    @Test fun emptyNoticeAndIncognitoRows() {
        val p = pane()
        p.show(emptyList(), enabled = true, incognito = false)
        assertEquals(1, p.rowCount)
        val one = listOf(ClipboardHistory.Item("a", 1, pinned = false, sensitive = false))
        p.show(one, enabled = true, incognito = true)
        assertEquals("mục + dòng ẩn danh", 2, p.rowCount)
        p.showNotice("Tối đa 5 mục ghim")
        assertEquals(3, p.rowCount)
        p.show(one, enabled = true, incognito = false)
        assertEquals("nạp lại bỏ thông báo", 1, p.rowCount)
        layout(p)
        assertEquals(1, p.builtRowCount)
    }

    /** Dải gợi ý đang hiện ⇒ bỏ hàng tiêu đề, "Xoá hết" xuống cuối danh sách (chỉ khi có mục chưa ghim). */
    @Test fun compactHidesHeaderAndMovesClearAllToTheEnd() {
        val p = pane()
        val items = listOf(ClipboardHistory.Item("a", 2, pinned = true, sensitive = false),
            ClipboardHistory.Item("b", 1, pinned = false, sensitive = false))
        p.show(items, enabled = true, incognito = false)
        assertTrue(p.headerShown); assertFalse(p.hasClearRow); assertEquals(2, p.rowCount)
        p.show(items, enabled = true, incognito = false, compact = true)
        assertFalse(p.headerShown); assertTrue(p.hasClearRow); assertEquals(3, p.rowCount)
        var cleared = 0
        p.listener = object : ClipboardPane.Listener {
            override fun onClipPick(text: String) {}
            override fun onClipTogglePin(text: String) {}
            override fun onClipRemove(text: String) {}
            override fun onClipClearAll() { cleared++ }
            override fun onClipClose() {}
        }
        layout(p)
        p.clickClearRowForTest()
        assertEquals(1, cleared)
        p.show(items.take(1), enabled = true, incognito = false, compact = true)
        assertFalse("chỉ còn mục ghim: không có gì để xoá", p.hasClearRow)
        p.show(emptyList(), enabled = true, incognito = false, compact = true)
        assertFalse(p.headerShown); assertEquals(1, p.rowCount)
        p.show(items, enabled = true, incognito = false)
        assertTrue("không có dải gợi ý: tiêu đề hiện lại", p.headerShown)
    }

    /** Mục ảnh (#193): ảnh thu nhỏ xin một lần qua loader (worker ở IME), cache tới khi đóng bảng. */
    @Test fun imageRowLoadsThumbOnceAndDropsOnClose() {
        val p = pane()
        val asked = ArrayList<String>()
        val pending = ArrayList<(android.graphics.Bitmap?) -> Unit>()
        p.thumbLoader = { name, w, h, done -> assertTrue(w > 0 && h > 0); asked += name; pending += done }
        val name = "0123456789abcdef0123456789abcdef.png"
        val items = listOf(
            ClipboardHistory.Item(com.viettelex.keyboard.ClipImages.key(name), 2, pinned = false, sensitive = false),
            ClipboardHistory.Item("chữ", 1, pinned = false, sensitive = false))
        p.show(items, enabled = true, incognito = false)
        layout(p)
        assertEquals(listOf(name), asked)
        pending.single()(android.graphics.Bitmap.createBitmap(4, 4, android.graphics.Bitmap.Config.ARGB_8888))
        assertEquals(1, p.thumbCount)
        p.show(items, enabled = true, incognito = false)
        layout(p)
        assertEquals("đã cache ⇒ không xin lại", 1, asked.size)
        p.dropThumbs()
        assertEquals(0, p.thumbCount)
    }

    private fun texts(v: View): List<String> = when (v) {
        is android.widget.TextView -> listOf(v.text.toString())
        is android.view.ViewGroup -> (0 until v.childCount).flatMap { texts(v.getChildAt(it)) }
        else -> emptyList()
    }

    /** Dòng phụ thời gian dưới mỗi mục (cùng mốc "bây giờ" của lần show); dòng vẫn cao ≥ 44 dp. */
    @Test fun rowShowsCopyTime() {
        val p = pane()
        val now = 10_000_000_000L
        val items = listOf(
            ClipboardHistory.Item("mới", now - 5 * 60_000, pinned = false, sensitive = false),
            ClipboardHistory.Item("vừa", now - 1_000, pinned = false, sensitive = false))
        p.show(items, enabled = true, incognito = false, now = now)
        layout(p)
        val shown = texts(p)
        assertTrue(shown.toString(), "5 phút trước" in shown)
        assertTrue(shown.toString(), "Vừa xong" in shown)
        val list = (p.getChildAt(0) as android.view.ViewGroup).getChildAt(1) as android.view.ViewGroup
        val minH = (44 * ctx.resources.displayMetrics.density).toInt()
        for (k in 0 until list.childCount) assertTrue("dòng $k", list.getChildAt(k).height >= minH)
    }

    /**
     * Giữ lâu dòng chữ = "Lưu thành mẫu câu" (listener + View tự rung). Mục ảnh / bí mật / Mẫu câu tắt:
     * giữ không làm gì. Chạm vẫn dán.
     */
    @Test fun longPressSavesTextRowOnly() {
        val p = pane()
        val saved = ArrayList<String>()
        val picked = ArrayList<String>()
        p.listener = object : ClipboardPane.Listener {
            override fun onClipPick(text: String) { picked += text }
            override fun onClipTogglePin(text: String) {}
            override fun onClipRemove(text: String) {}
            override fun onClipClearAll() {}
            override fun onClipClose() {}
            override fun onClipSaveTemplate(text: String) { saved += text }
        }
        p.saveTemplateEnabled = true
        val img = com.viettelex.keyboard.ClipImages.key("0123456789abcdef0123456789abcdef.png")
        val items = listOf(
            ClipboardHistory.Item("Em gọi lại sau", 3, pinned = false, sensitive = false),
            ClipboardHistory.Item(img, 2, pinned = false, sensitive = false),
            ClipboardHistory.Item("hunter2", 1, pinned = false, sensitive = true))
        p.show(items, enabled = true, incognito = false)
        layout(p)
        assertTrue(p.builtClipRow(0)!!.performLongClick())
        assertFalse("mục ảnh", p.builtClipRow(1)!!.performLongClick())
        assertFalse("mục bí mật", p.builtClipRow(2)!!.performLongClick())
        assertEquals(listOf("Em gọi lại sau"), saved)
        assertTrue("giữ không dán", picked.isEmpty())
        p.builtClipRow(0)!!.performClick()
        assertEquals(listOf("Em gọi lại sau"), picked)
        // Mẫu câu tắt ⇒ không dòng nào nhận giữ.
        p.saveTemplateEnabled = false
        assertFalse(p.builtClipRow(0)!!.performLongClick())
        assertEquals(1, saved.size)
    }
}
