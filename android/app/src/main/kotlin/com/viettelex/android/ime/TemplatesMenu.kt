package com.viettelex.android.ime

import com.viettelex.keyboard.TranslateLangs
import com.viettelex.keyboard.tr

/**
 * Ô ☰ mép trái thanh gợi ý + nội dung bảng mẫu câu / công cụ — THUẦN (TemplatesMenuTest).
 * Song sinh iOS KeyboardView.leftZone / buildTemplates / TemplateGrid.
 *
 * ☰ hiện khi Mẫu câu HOẶC Công cụ văn bản bật (user 10/2026: tắt Mẫu câu làm mất lối vào
 * Công cụ). Mẫu câu tắt + Công cụ bật ⇒ chạm ☰ mở THẲNG danh sách công cụ (không thanh
 * chọn, không ⚙️). Cả hai bật ⇒ đầu bảng là thanh chọn [Mẫu câu | Công cụ] + ⚙️ bên phải
 * (tester 11/2026: chip "⚒️ Công cụ" / "‹ Mẫu câu" trông như trùng chức năng với ☰ — bỏ
 * hai chip, thay bằng thanh chọn). `toolsEnabled` = Plus mở khoá + công tắc + không phải ô
 * mật khẩu (KeyboardSettings.textToolsActive).
 *
 * Bố cục: lưới cột đều, khe đều ([grid]) — mẫu câu [snippetCols] cột (điện thoại 5), công
 * cụ [toolCols] cột (điện thoại 3); hàng công cụ cuối thiếu ô thì các ô giãn đều phủ kín.
 */
object TemplatesMenu {
    enum class LeftZone { TEMPLATES, TOOLS, NONE }

    fun leftZone(templatesEnabled: Boolean, toolsEnabled: Boolean): LeftZone = when {
        templatesEnabled -> LeftZone.TEMPLATES
        toolsEnabled -> LeftZone.TOOLS
        else -> LeftZone.NONE
    }

    /** id đoạn "Công cụ" của thanh chọn. */
    const val TOOLS_ENTRY = "tools"
    /** id đoạn "Mẫu câu" của thanh chọn. */
    const val TOOLS_BACK = "back"
    const val TOOLS_TRANSLATE = "translate"
    /** Ô "Thêm dấu" (AddTones, PlusGate SENTENCE_DIACRITICS) — đi cùng nhóm công cụ văn bản. */
    const val TOOLS_ADD_TONES = "addTones"

    /** Ô "+" cuối lưới mẫu câu: thêm mẫu từ vùng chọn / clipboard ngay trên bàn phím. */
    const val ADD_TEMPLATE = "addTemplate"

    /**
     * Số ô lưới thẻ Mẫu câu: các mẫu + ô "+" (khi quản lý được mẫu câu — [gear]) + ⚙️ cuối khi không có
     * đầu bảng ([gearCell]). Thẻ Công cụ không có "+".
     */
    fun snippetCellCount(items: Int, gear: Boolean, gearCell: Boolean): Int =
        items + (if (gear) 1 else 0) + (if (gearCell) 1 else 0)

    enum class Tab { TEMPLATES, TOOLS }

    /** id nút nhanh đầu bảng ☰ (#175): lịch sử clipboard, gõ giọng nói. */
    const val QUICK_CLIPBOARD = "quickClipboard"
    const val QUICK_VOICE = "quickVoice"

    /**
     * #175: thanh gợi ý có chữ thì ẩn 📋 / 🎤 (#113) ⇒ đang gõ dở không còn lối mở. Đầu bảng ☰ luôn có hai nút
     * này (theo thứ tự) khi tính năng tương ứng dùng được: [clip] = lịch sử clipboard bật, [voice] = máy có bộ
     * nhận giọng nói và không phải ô mật khẩu.
     */
    fun quick(clip: Boolean, voice: Boolean): List<String> = buildList {
        if (clip) add(QUICK_CLIPBOARD)
        if (voice) add(QUICK_VOICE)
    }

    /**
     * #239: [onStrip] = dải gợi ý đang vẽ nhận các nút này lúc bảng ☰ mở (📋 / 🎤 / ⚙️ ở cụm phải của dải —
     * StripGeometry.menuBar) ⇒ đầu bảng không còn nút nhanh, danh sách mẫu câu lấy chỗ đó. Không có dải (tắt
     * "Thanh gợi ý", không giữ thanh công cụ; ô mật khẩu; TalkBack) ⇒ như [quick] hai tham số.
     */
    fun quick(clip: Boolean, voice: Boolean, onStrip: Boolean): List<String> = if (onStrip) emptyList() else quick(clip, voice)

    /**
     * Đầu bảng và chỗ của ⚙️. [shown] = có hàng đầu bảng (thanh chọn và / hoặc nút nhanh); [gear] = ⚙️ ở đầu bảng;
     * [gearCell] = ⚙️ là ô cuối lưới mẫu câu (không có đầu bảng).
     */
    data class Head(val shown: Boolean, val gear: Boolean, val gearCell: Boolean)

    /**
     * [segmented] = có thanh chọn; [quickCount] = số nút nhanh ([quick]); [gear] = bảng có ⚙️ ([Pane.gear]);
     * [toolsGrid] = lưới đang là ô công cụ; [gearOnStrip] (#239) = ⚙️ đã lên dải gợi ý ⇒ bảng không vẽ ⚙️ nào.
     * Không thanh chọn + nút nhanh lên dải ⇒ không còn đầu bảng: lưới bắt đầu sát mép trên, thêm được một dòng.
     */
    fun head(segmented: Boolean, quickCount: Int, gear: Boolean, toolsGrid: Boolean, gearOnStrip: Boolean = false): Head {
        val shown = segmented || quickCount > 0
        val g = gear && !gearOnStrip
        return Head(shown, gear = shown && g && (segmented || !toolsGrid), gearCell = !shown && g && !toolsGrid)
    }

    /** Số hàng lưới hiện TRỌN trong bảng cao [paneH]: hàng đầu ở [top], mỗi hàng cao [cellH], khe [gap]. */
    fun fullRows(paneH: Float, top: Float, cellH: Float, gap: Float): Int =
        if (cellH <= 0f || paneH < top + cellH) 0 else ((paneH - top + gap) / (cellH + gap)).toInt()

    /** Nhãn nút nhanh (đầu bảng không có thanh chọn ⇒ nút giãn, hiện icon + nhãn). */
    fun quickLabel(id: String): String = if (id == QUICK_VOICE) tr("Giọng nói") else tr("Clipboard")

    /**
     * Nội dung bảng: [tab] đang hiện; [segmented] = có thanh chọn [Mẫu câu | Công cụ] ở đầu;
     * [tools] = ô công cụ (nhãn, id) khi [tab] = TOOLS; [gear] = có nút ⚙️ (quản lý mẫu câu).
     */
    data class Pane(val tab: Tab, val segmented: Boolean, val tools: List<Pair<String, String>>, val gear: Boolean) {
        val showTemplates: Boolean get() = tab == Tab.TEMPLATES
    }

    /** Tiền tố id chip "Dịch ↔ <mã>" (có ngôn ngữ chọn nhanh): "translate:ja". */
    private const val TRANSLATE_TO = "$TOOLS_TRANSLATE:"

    /** id chip dịch sang [code]. */
    fun translateId(code: String): String = TRANSLATE_TO + code

    /** Mã ngôn ngữ của chip dịch [id]; null = không phải chip "Dịch ↔ …" (chip "Dịch" chung trả null). */
    fun translateTarget(id: String): String? = id.removePrefix(TRANSLATE_TO).takeIf { id.startsWith(TRANSLATE_TO) && it.isNotEmpty() }

    /**
     * Ô công cụ theo thứ tự (cùng [EditPanel.toolCells]): TextTool…, Thêm dấu, Dịch. [targets] = ngôn ngữ
     * chính rồi các ngôn ngữ chọn nhanh ([TranslateLangs.allTargets]): có từ hai ngôn ngữ ⇒ mỗi ngôn ngữ một
     * chip "Dịch ↔ <tên>" (ngôn ngữ chính đầu); chỉ một ⇒ một chip "Dịch" như cũ.
     */
    fun toolItems(textTools: Boolean, translate: Boolean, targets: List<String> = emptyList()): List<Pair<String, String>> {
        return EditPanel.toolCells(textTools, translate).flatMap { (label, ins) ->
            when (ins) {
                EditPanel.ADD_TONES_INSERT -> listOf(label to TOOLS_ADD_TONES)
                EditPanel.TRANSLATE_INSERT ->
                    if (targets.size < 2) listOf(label to TOOLS_TRANSLATE)
                    else targets.map { tr("Dịch ↔ %s", TranslateLangs.displayName(it)) to translateId(it) }
                else -> listOf(label to ins.removePrefix(EditPanel.TOOL_PREFIX))
            }
        }
    }

    fun pane(toolsMode: Boolean, templatesEnabled: Boolean, textTools: Boolean, translate: Boolean,
             targets: () -> List<String> = { emptyList() }): Pane {
        val anyTools = textTools || translate
        val tab = if ((toolsMode || !templatesEnabled) && anyTools) Tab.TOOLS else Tab.TEMPLATES
        // Ngôn ngữ dịch chỉ đọc khi thẻ Công cụ có ô Dịch thật sự hiện.
        return Pane(tab, segmented = templatesEnabled && anyTools,
            tools = if (tab == Tab.TOOLS) toolItems(textTools, translate, if (translate) targets() else emptyList()) else emptyList(),
            gear = templatesEnabled)
    }

    /** Hai đoạn của thanh chọn: (nhãn, id). */
    fun segments(): List<Pair<String, String>> = listOf(tr("Mẫu câu") to TOOLS_BACK, tr("Công cụ") to TOOLS_ENTRY)

    /** Số cột lưới mẫu câu theo bề ngang (dp): điện thoại 5, rộng hơn thêm cột, 4…8. */
    fun snippetCols(widthDp: Float): Int = (widthDp / 72f).toInt().coerceIn(4, 8)

    /** "Hiện mẫu câu theo dòng" (#175): [list] ⇒ một cột, mỗi mẫu một dòng; không ⇒ lưới [snippetCols]. */
    fun snippetCols(widthDp: Float, list: Boolean): Int = if (list) 1 else snippetCols(widthDp)

    /**
     * Chữ một ô mẫu câu. Lưới: có nhãn ⇒ chỉ nhãn (ô hẹp). Theo dòng ([list]): "nhãn  nội dung" — lưới chỉ
     * hiện nhãn (thường là một emoji) nên không biết mẫu chứa gì; nhãn trùng nội dung / rỗng ⇒ chỉ nội dung.
     * Xuống dòng trong mẫu ⇒ dấu cách (ô một dòng).
     */
    fun cellText(label: String, text: String, list: Boolean): String {
        val t = text.replace('\n', ' ')
        val l = label.replace('\n', ' ')
        return when {
            l.isEmpty() -> t
            !list || l == t -> l
            else -> "$l  $t"
        }
    }

    /** Số cột lưới công cụ: điện thoại 3, tablet / ngang 4. */
    fun toolCols(widthDp: Float): Int = if (widthDp >= 560f) 4 else 3

    /** Một ô lưới (px). */
    data class Cell(val l: Float, val t: Float, val r: Float, val b: Float)

    /**
     * Lưới [n] ô, [cols] cột bằng nhau phủ đúng [left]…[right], khe ngang = khe dọc = [gap],
     * hàng cao [cellH] bắt đầu từ [top]. Hàng cuối thiếu ô: [stretchLast] ⇒ các ô giãn đều phủ
     * kín hàng (công cụ — không chỗ trống), không thì giữ đúng cột, canh trái (danh sách mẫu câu).
     */
    fun grid(n: Int, cols: Int, left: Float, right: Float, top: Float, cellH: Float, gap: Float,
             stretchLast: Boolean): List<Cell> {
        if (n <= 0 || cols <= 0) return emptyList()
        val out = ArrayList<Cell>(n)
        val colW = (right - left - gap * (cols - 1)) / cols
        val sizes = EditPanel.rowSizes(n, cols)
        for ((r, k) in sizes.withIndex()) {
            val t = top + r * (cellH + gap)
            val w = if (k < cols && stretchLast) (right - left - gap * (k - 1)) / k else colW
            for (i in 0 until k) {
                val l = left + i * (w + gap)
                out += Cell(l, t, l + w, t + cellH)
            }
        }
        return out
    }
}
