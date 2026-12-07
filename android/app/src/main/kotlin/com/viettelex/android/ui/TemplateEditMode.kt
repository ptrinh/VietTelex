package com.viettelex.android.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.viettelex.keyboard.TemplateItem
import com.viettelex.keyboard.TemplateListEdit
import com.viettelex.keyboard.tr

/*
 * Chế độ "Sửa" của tab Mẫu Câu (danh sách 100 mục: xoá từng dòng bằng vuốt quá lâu, không đổi
 * được thứ tự). Chọn nhiều ⇒ "Lên đầu" / "Xoá N mục" (xác nhận ngay trong trang); ↑ ↓ đổi thứ
 * tự từng dòng. Dùng nút ↑ ↓ thay vì kéo-thả: trang là Column cuộn thường (không phải
 * LazyColumn), kéo-thả trong đó dễ vỡ khi cuộn. Logic thuần ở [TemplateListEdit].
 */

/** Dòng đầu danh sách khi KHÔNG sửa: nút "Sửa" bên phải. */
@Composable
internal fun TemplateEditEntryRow(onEdit: () -> Unit) {
    val c = LocalVT.current
    VTRow(onClick = onEdit) {
        Text(tr("Chọn nhiều để xoá hoặc đổi thứ tự"), style = VTType.footnote, color = c.secondary,
            modifier = Modifier.weight(1f))
        Text(tr("Sửa"), style = VTType.body, color = c.accent)
    }
}

/**
 * Thanh công cụ chế độ sửa (đầu danh sách — không phải cuộn xuống cuối): Chọn tất cả / Xong,
 * Lên đầu / Xoá N mục, và dòng xác nhận xoá.
 */
@Composable
internal fun TemplateEditToolbar(
    items: List<TemplateItem>,
    selected: Set<TemplateItem>,
    confirmDelete: Boolean,
    onSelect: (Set<TemplateItem>) -> Unit,
    onConfirmDelete: (Boolean) -> Unit,
    onApply: (List<TemplateItem>) -> Unit,
    onDone: () -> Unit,
) {
    val c = LocalVT.current
    val n = selected.size
    val allSelected = items.isNotEmpty() && items.all { it in selected }
    VTRow {
        TextAction(if (allSelected) tr("Bỏ chọn hết") else tr("Chọn tất cả"), c.accent) {
            onSelect(TemplateListEdit.toggleAll(items, selected)); onConfirmDelete(false)
        }
        Box(Modifier.weight(1f))
        TextAction(tr("Xong"), c.accent, onClick = onDone)
    }
    RowDivider()
    VTRow {
        TextAction(tr("Lên đầu"), if (n > 0) c.accent else c.tertiary, enabled = n > 0) {
            onApply(TemplateListEdit.movedToTop(items, selected)); onConfirmDelete(false)
        }
        Box(Modifier.weight(1f))
        TextAction(tr("Xoá %s mục", n), if (n > 0) c.red else c.tertiary, enabled = n > 0) { onConfirmDelete(true) }
    }
    if (confirmDelete && n > 0) {
        RowDivider()
        VTRow(modifier = Modifier.background(c.red.copy(alpha = 0.08f))) {
            Text(tr("Xoá %s mẫu câu đã chọn?", n), style = VTType.body, color = c.label, modifier = Modifier.weight(1f))
            TextAction(tr("Xoá"), c.red) {
                onApply(TemplateListEdit.removing(items, selected)); onSelect(emptySet()); onConfirmDelete(false)
            }
            Box(Modifier.size(16.dp))
            TextAction(tr("Huỷ"), c.secondary) { onConfirmDelete(false) }
        }
    }
}

/** Một dòng ở chế độ sửa: ô chọn (chạm cả dòng) + ↑ ↓. */
@Composable
internal fun TemplateEditRow(
    item: TemplateItem,
    checked: Boolean,
    canUp: Boolean,
    canDown: Boolean,
    onToggle: () -> Unit,
    onUp: () -> Unit,
    onDown: () -> Unit,
) {
    val c = LocalVT.current
    VTRow(onClick = onToggle, modifier = Modifier.background(c.card)) {
        Box(
            Modifier.size(22.dp).then(
                if (checked) Modifier.background(c.accent, CircleShape)
                else Modifier.border(1.5.dp, c.tertiary, CircleShape)
            ),
            contentAlignment = Alignment.Center,
        ) { if (checked) GlyphIcon(Glyph.Check, Color.White, 14.dp) }
        Text(item.label.ifEmpty { "💬" }, style = VTType.body,
            modifier = Modifier.padding(start = 12.dp).widthIn(min = 30.dp))
        Text(item.text, style = VTType.body, color = c.label, maxLines = 2, overflow = TextOverflow.Ellipsis,
            modifier = Modifier.padding(start = 8.dp).weight(1f))
        ArrowButton("↑", tr("Lên một dòng"), canUp, onUp)
        ArrowButton("↓", tr("Xuống một dòng"), canDown, onDown)
    }
}

@Composable
private fun ArrowButton(glyph: String, desc: String, enabled: Boolean, onClick: () -> Unit) {
    val c = LocalVT.current
    Box(
        Modifier.padding(start = 4.dp).size(36.dp).clickable(enabled = enabled, onClick = onClick)
            .semantics { contentDescription = desc },
        contentAlignment = Alignment.Center,
    ) { Text(glyph, style = VTType.body, color = if (enabled) c.accent else c.tertiary) }
}

@Composable
private fun TextAction(title: String, color: Color, enabled: Boolean = true, onClick: () -> Unit) {
    Text(title, style = VTType.body, color = color,
        modifier = Modifier.clickable(enabled = enabled, onClick = onClick).padding(vertical = 4.dp))
}
