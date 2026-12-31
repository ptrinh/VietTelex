package com.viettelex.android.ime

import com.viettelex.keyboard.KeyboardSettings
import com.viettelex.keyboard.L10n
import com.viettelex.keyboard.TranslateLangs
import com.viettelex.keyboard.TextTool
import com.viettelex.keyboard.tr
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import kotlin.math.abs

/**
 * ☰ hiện khi Mẫu câu HOẶC Công cụ văn bản bật; Mẫu câu tắt ⇒ ☰ mở thẳng công cụ (user 10/2026).
 * Tester 11/2026: thanh chọn [Mẫu câu | Công cụ] thay chip "⚒️ Công cụ" / "‹ Mẫu câu"; lưới cột đều.
 */
class TemplatesMenuTest {
    @Test fun leftZoneMatrixWithPlusGate() {
        for (templates in listOf(false, true)) for (toolsSwitch in listOf(false, true))
            for (unlocked in listOf(false, true)) for (secure in listOf(false, true)) {
                val s = KeyboardSettings(textToolsEnabled = toolsSwitch)
                val z = TemplatesMenu.leftZone(templates, s.textToolsActive(unlocked, secure))
                val want = when {
                    templates -> TemplatesMenu.LeftZone.TEMPLATES
                    toolsSwitch && unlocked && !secure -> TemplatesMenu.LeftZone.TOOLS
                    else -> TemplatesMenu.LeftZone.NONE
                }
                assertEquals("templates=$templates tools=$toolsSwitch unlocked=$unlocked secure=$secure", want, z)
            }
    }

    private val toolLabels get() = TextTool.entries.map { it.label } + tr("Thêm dấu")

    /** Chạm ☰ ở chế độ chỉ-công-cụ: lưới = danh sách công cụ, không thanh chọn / ⚙️. */
    @Test fun toolsOnlyTapOpensToolsDirectly() {
        val p = TemplatesMenu.pane(toolsMode = false, templatesEnabled = false, textTools = true, translate = true)
        assertFalse(p.showTemplates); assertFalse(p.gear); assertFalse(p.segmented)
        assertEquals(toolLabels + tr("Dịch"), p.tools.map { it.first })
        assertEquals(TemplatesMenu.TOOLS_ADD_TONES, p.tools[TextTool.entries.size].second)
        assertEquals(TemplatesMenu.TOOLS_TRANSLATE, p.tools.last().second)
        assertTrue(p.tools.dropLast(2).all { TextTool.byId(it.second) != null })
    }

    /**
     * Ngôn ngữ dịch chọn nhanh (29/11/2026, song sinh iOS): ≥ 2 ngôn ngữ ⇒ mỗi ngôn ngữ một chip "Dịch ↔ <tên>",
     * ngôn ngữ chính đầu; id mang mã ngôn ngữ. Một ngôn ngữ ⇒ chip "Dịch" như cũ. Nguồn ngôn ngữ chỉ đọc khi
     * thẻ Công cụ có ô Dịch.
     */
    @Test fun translateChipPerQuickLanguage() {
        L10n.lang = "vi"
        val targets = TranslateLangs.allTargets("en", "[\"ja\",\"ko\",\"vi\",\"en\"]")
        assertEquals(listOf("en", "ja", "ko"), targets)
        val p = TemplatesMenu.pane(toolsMode = true, templatesEnabled = false, textTools = true, translate = true) { targets }
        val chips = p.tools.takeLast(3)
        assertEquals(toolLabels, p.tools.dropLast(3).map { it.first })
        assertEquals(listOf("Dịch ↔ Tiếng Anh", "Dịch ↔ Tiếng Nhật", "Dịch ↔ Tiếng Hàn"), chips.map { it.first })
        assertEquals(listOf("en", "ja", "ko"), chips.map { TemplatesMenu.translateTarget(it.second) })
        // Một ngôn ngữ ⇒ chip "Dịch" chung (đích = ngôn ngữ chính).
        val one = TemplatesMenu.pane(toolsMode = true, templatesEnabled = false, textTools = true, translate = true) { listOf("en") }
        assertEquals(tr("Dịch") to TemplatesMenu.TOOLS_TRANSLATE, one.tools.last())
        assertEquals(null, TemplatesMenu.translateTarget(TemplatesMenu.TOOLS_TRANSLATE))
        assertEquals(null, TemplatesMenu.translateTarget(TextTool.entries.first().id))
        // Dịch tắt / thẻ Mẫu câu ⇒ không đọc nguồn ngôn ngữ.
        var reads = 0
        TemplatesMenu.pane(toolsMode = true, templatesEnabled = true, textTools = true, translate = false) { reads++; targets }
        TemplatesMenu.pane(toolsMode = false, templatesEnabled = true, textTools = true, translate = true) { reads++; targets }
        assertEquals(0, reads)
        L10n.lang = "en"
        assertEquals("Translate ↔ Japanese", TemplatesMenu.toolItems(false, true, targets)[1].first)
        L10n.lang = L10n.DEFAULT
    }

    /** Mẫu câu bật + công cụ: thanh chọn, ⚙️; không còn chip "⚒️ Công cụ" / "‹ Mẫu câu" trong lưới. */
    @Test fun segmentedHeaderReplacesChips() {
        val grid = TemplatesMenu.pane(toolsMode = false, templatesEnabled = true, textTools = true, translate = false)
        assertTrue(grid.showTemplates); assertTrue(grid.gear); assertTrue(grid.segmented)
        assertTrue(grid.tools.isEmpty())
        val tools = TemplatesMenu.pane(toolsMode = true, templatesEnabled = true, textTools = true, translate = false)
        assertFalse(tools.showTemplates); assertTrue(tools.segmented); assertTrue(tools.gear)
        assertEquals(toolLabels, tools.tools.map { it.first })
        assertFalse(tools.tools.any { it.second == TemplatesMenu.TOOLS_BACK || it.second == TemplatesMenu.TOOLS_ENTRY })
        assertEquals(listOf(TemplatesMenu.TOOLS_BACK, TemplatesMenu.TOOLS_ENTRY), TemplatesMenu.segments().map { it.second })
        val noTools = TemplatesMenu.pane(toolsMode = true, templatesEnabled = true, textTools = false, translate = false)
        assertTrue(noTools.showTemplates); assertFalse(noTools.segmented); assertTrue(noTools.tools.isEmpty())
    }

    /** Lưới: cột bằng nhau, khe ngang = khe dọc, phủ đúng bề ngang; công cụ giãn hàng cuối (không ô trống). */
    @Test fun gridAlignedEqualGaps() {
        val l = 6f; val r = 384f; val gap = 6f; val h = 34f
        for (n in 1..23) for (cols in 3..5) for (stretch in listOf(false, true)) {
            val cells = TemplatesMenu.grid(n, cols, l, r, 10f, h, gap, stretch)
            assertEquals(n, cells.size)
            val rows = cells.groupBy { it.t }.toSortedMap()
            val tops = rows.keys.toList()
            for (i in 1 until tops.size) assertEquals(h + gap, tops[i] - tops[i - 1], 0.01f)
            val colW = (r - l - gap * (cols - 1)) / cols
            for ((_, row) in rows) {
                assertTrue(row.size <= cols)
                assertEquals(l, row.first().l, 0.01f)
                for (i in 1 until row.size) assertEquals(gap, row[i].l - row[i - 1].r, 0.01f)
                assertTrue(row.all { abs(it.b - it.t - h) < 0.01f })
                if (row.size == cols || stretch) assertEquals(r, row.last().r, 0.01f)
                if (row.size == cols || !stretch) assertTrue(row.all { abs(it.r - it.l - colW) < 0.01f })
            }
        }
        assertEquals(5, TemplatesMenu.snippetCols(392f))
        assertEquals(5, TemplatesMenu.snippetCols(360f))
        assertEquals(3, TemplatesMenu.toolCols(392f))
    }

    /** #175: thanh gợi ý có chữ thì ẩn 📋 / 🎤 ⇒ đầu bảng ☰ phải có lối vào cả hai, đúng thứ tự, chỉ khi dùng được. */
    @Test fun quickButtonsFollowAvailability() {
        assertEquals(listOf(TemplatesMenu.QUICK_CLIPBOARD, TemplatesMenu.QUICK_VOICE), TemplatesMenu.quick(clip = true, voice = true))
        assertEquals(listOf(TemplatesMenu.QUICK_VOICE), TemplatesMenu.quick(clip = false, voice = true))
        assertEquals(listOf(TemplatesMenu.QUICK_CLIPBOARD), TemplatesMenu.quick(clip = true, voice = false))
        assertTrue(TemplatesMenu.quick(clip = false, voice = false).isEmpty())
    }

    /** #175: "Hiện mẫu câu theo dòng" — một cột, mỗi dòng có nhãn kèm nội dung; lưới giữ nguyên chỉ nhãn. */
    @Test fun listModeShowsLabelWithText() {
        assertEquals(1, TemplatesMenu.snippetCols(360f, list = true))
        assertEquals(TemplatesMenu.snippetCols(360f), TemplatesMenu.snippetCols(360f, list = false))
        assertEquals("👋", TemplatesMenu.cellText("👋", "Xin chào", list = false))
        assertEquals("👋  Xin chào", TemplatesMenu.cellText("👋", "Xin chào", list = true))
        assertEquals("Xin chào", TemplatesMenu.cellText("", "Xin chào", list = true))
        assertEquals("Xin chào", TemplatesMenu.cellText("Xin chào", "Xin chào", list = true))
        assertEquals("📍  Số 1 Phố A", TemplatesMenu.cellText("📍", "Số 1\nPhố A", list = true))
    }

    /** Ô "+" (thêm mẫu ngay trên bàn phím) sau mẫu cuối, trước ⚙️; thẻ Công cụ / Mẫu câu tắt ⇒ không có. */
    @Test fun addCellInSnippetGrid() {
        assertEquals(4, TemplatesMenu.snippetCellCount(3, gear = true, gearCell = false))   // có đầu bảng: ⚙️ ở đầu
        assertEquals(5, TemplatesMenu.snippetCellCount(3, gear = true, gearCell = true))    // + và ⚙️ cuối lưới
        assertEquals(1, TemplatesMenu.snippetCellCount(0, gear = true, gearCell = false))   // chưa có mẫu: vẫn có "+"
        assertEquals(3, TemplatesMenu.snippetCellCount(3, gear = false, gearCell = false))
        assertFalse(TemplatesMenu.ADD_TEMPLATE in TemplatesMenu.toolItems(textTools = true, translate = true).map { it.second })
    }

    /**
     * #239: dải gợi ý đang vẽ nhận 📋 / 🎤 / ⚙️ lúc bảng ☰ mở ⇒ bảng không còn hàng nút nhanh. Không có dải ⇒ y như
     * trước (hàng [Clipboard | Giọng nói | ⚙️] ở lại).
     */
    @Test fun quickRowMovesToTheStripWhenThereIsOne() {
        for (clip in listOf(false, true)) for (voice in listOf(false, true)) {
            assertEquals(TemplatesMenu.quick(clip, voice), TemplatesMenu.quick(clip, voice, onStrip = false))
            assertTrue(TemplatesMenu.quick(clip, voice, onStrip = true).isEmpty())
        }
    }

    /** Đầu bảng + chỗ của ⚙️: không lên dải ⇒ đúng luật cũ; lên dải ⇒ bảng không vẽ ⚙️, chỉ còn thanh chọn (nếu có). */
    @Test fun headRowWithAndWithoutTheStrip() {
        for (segmented in listOf(false, true)) for (quick in 0..2) for (gear in listOf(false, true)) for (tools in listOf(false, true)) {
            val tag = "segmented=$segmented quick=$quick gear=$gear tools=$tools"
            // Luật trước #239 (TemplatesPane.layout): đầu bảng khi có thanh chọn hoặc nút nhanh; ⚙️ đầu bảng khi có
            // thanh chọn hoặc lưới là mẫu câu; không đầu bảng ⇒ ⚙️ là ô cuối lưới mẫu câu.
            val hasHeader = segmented || quick > 0
            val old = TemplatesMenu.Head(hasHeader, gear = hasHeader && gear && (segmented || !tools), gearCell = !hasHeader && gear && !tools)
            assertEquals(tag, old, TemplatesMenu.head(segmented, quick, gear, tools))
            assertEquals(tag, old, TemplatesMenu.head(segmented, quick, gear, tools, gearOnStrip = false))
            // Lên dải: nút nhanh không còn (quick = 0) và ⚙️ không ở đâu trong bảng.
            val h = TemplatesMenu.head(segmented, 0, gear, tools, gearOnStrip = true)
            assertEquals(tag, TemplatesMenu.Head(shown = segmented, gear = false, gearCell = false), h)
        }
        // Trường hợp của người báo lỗi: chỉ Mẫu câu, có 📋 + 🎤 — trước có đầu bảng, giờ không.
        assertTrue(TemplatesMenu.head(false, 2, gear = true, toolsGrid = false).shown)
        assertFalse(TemplatesMenu.head(false, 0, gear = true, toolsGrid = false, gearOnStrip = true).shown)
    }

    /**
     * Bỏ đầu bảng (một hàng ô + lề 8) ⇒ lưới thêm ÍT NHẤT một hàng trọn: phần được trả (cao ô + 8) không nhỏ hơn
     * bước hàng (cao ô + khe 6) — đúng với mọi cỡ chữ / chiều cao bảng.
     */
    @Test fun droppingTheHeadRowFitsAtLeastOneMoreRow() {
        assertEquals(0, TemplatesMenu.fullRows(20f, 8f, 34f, 6f))
        assertEquals(1, TemplatesMenu.fullRows(42f, 8f, 34f, 6f))
        assertEquals(1, TemplatesMenu.fullRows(81.9f, 8f, 34f, 6f))
        assertEquals(2, TemplatesMenu.fullRows(82f, 8f, 34f, 6f))
        val gap = 6f; val pad = 8f
        for (cellH in listOf(28f, 34f, 35.5f, 41f, 52f)) {
            var paneH = cellH + 2 * pad
            while (paneH < 420f) {
                val withHead = TemplatesMenu.fullRows(paneH, pad + cellH + pad, cellH, gap)
                val without = TemplatesMenu.fullRows(paneH, pad, cellH, gap)
                assertTrue("cao ô $cellH, bảng $paneH: $withHead → $without", without >= withHead + 1)
                paneH += 3.7f
            }
        }
        // Điện thoại dọc, 4 hàng phím 56 dp, bảng cao 3 hàng (168 dp), ô ~35 dp: 3 dòng (dòng 4 bị cắt) → 4 dòng trọn.
        assertEquals(3, TemplatesMenu.fullRows(168f, 8f + 35f + 8f, 35f, 6f))
        assertEquals(4, TemplatesMenu.fullRows(168f, 8f, 35f, 6f))
    }
}
