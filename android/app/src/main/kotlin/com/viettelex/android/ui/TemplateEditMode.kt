package com.viettelex.android.ui

import androidx.compose.foundation.ScrollState
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.gestures.scrollBy
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.Stable
import androidx.compose.runtime.derivedStateOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.LayoutCoordinates
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.zIndex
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
 * tự từng dòng; kéo tay nắm ≡ để đổi chỗ nhanh. Trang là Column cuộn thường (không phải
 * LazyColumn) nên kéo-thả tự làm: CHỈ tay nắm nhận cử chỉ kéo (cuộn trang ở chỗ khác không đổi),
 * khi kéo danh sách giữ nguyên, chỉ dịch hình (graphicsLayer) — thả tay mới lưu qua cùng đường
 * với ↑ ↓. Kéo sát mép trên/dưới màn hình thì trang tự cuộn. Logic thuần ở [TemplateListEdit].
 */

/**
 * Vùng nhìn thấy của trang cuộn (RootScreen cấp): ScrollState + mép trên/dưới theo toạ độ cửa
 * sổ — để kéo-thả tự cuộn trang khi ngón tay tới gần mép.
 */
internal class PageViewport(val scroll: ScrollState) {
    var top = 0f
    var bottom = 0f
}

internal val LocalPageViewport = staticCompositionLocalOf<PageViewport?> { null }

/**
 * Trạng thái kéo-thả một dòng ở chế độ sửa. Trong lúc kéo KHÔNG đổi danh sách: dòng đang kéo dịch
 * theo ngón tay (+ phần trang tự cuộn), các dòng nằm giữa dịch nhường chỗ ([TemplateListEdit.shift]).
 * Thả ⇒ [onDrop] với danh sách mới ([TemplateListEdit.moved]).
 */
@Stable
internal class TemplateDragState(val viewport: PageViewport?) {
    /** Danh sách + hàm lưu của lần dựng mới nhất (cập nhật mỗi lần dựng). */
    var items: List<TemplateItem> = emptyList()
    var onDrop: (List<TemplateItem>) -> Unit = {}
    /** Chiều cao đo được từng dòng (gồm cả đường kẻ phía trên) — dòng nhiều chữ cao hơn. */
    val heights = mutableStateMapOf<TemplateItem, Int>()
    var dragging by mutableStateOf<TemplateItem?>(null)
        private set
    private var fingerDy by mutableFloatStateOf(0f)
    private var scrollAtStart = 0
    /** Y của ngón tay theo toạ độ cửa sổ — để tự cuộn khi tới gần mép. */
    var fingerY = 0f
        private set

    private class Frame(val from: Int, val to: Int, val dy: Float, val height: Int)

    private val frame by derivedStateOf {
        val cur = dragging ?: return@derivedStateOf null
        val from = items.indexOf(cur)
        if (from < 0) return@derivedStateOf null
        val hs = items.map { heights[it] ?: 0 }
        // Trang tự cuộn khi ngón tay đứng yên ⇒ dòng vẫn phải bám ngón tay (theo toạ độ nội dung).
        val scrolled = (viewport?.scroll?.value ?: scrollAtStart) - scrollAtStart
        val dy = TemplateListEdit.clampedDy(hs, from, fingerDy + scrolled)
        Frame(from, TemplateListEdit.dropIndex(hs, from, dy), dy, hs[from])
    }

    /** Độ dịch (px) của dòng [item] trong khung hình hiện tại. */
    fun translationOf(item: TemplateItem): Float {
        val f = frame ?: return 0f
        if (item == dragging) return f.dy
        return TemplateListEdit.shift(items.indexOf(item), f.from, f.to, f.height).toFloat()
    }

    fun start(item: TemplateItem, windowY: Float) {
        if (dragging != null) return
        scrollAtStart = viewport?.scroll?.value ?: 0
        fingerDy = 0f; fingerY = windowY
        dragging = item
    }

    fun dragBy(dy: Float) { fingerDy += dy; fingerY += dy }

    fun end() {
        val f = frame
        val list = items
        dragging = null; fingerDy = 0f
        if (f != null && f.to != f.from) onDrop(TemplateListEdit.moved(list, f.from, f.to))
    }

    fun cancel() { dragging = null; fingerDy = 0f }
}

@Composable
internal fun rememberTemplateDrag(items: List<TemplateItem>, onDrop: (List<TemplateItem>) -> Unit): TemplateDragState {
    val viewport = LocalPageViewport.current
    val state = remember(viewport) { TemplateDragState(viewport) }
    state.items = items
    state.onDrop = onDrop
    // Ngón tay sát mép trên/dưới ⇒ trang tự cuộn, càng sát càng nhanh (danh sách dài vẫn kéo tới được).
    val density = LocalDensity.current
    val active = state.dragging != null
    LaunchedEffect(active, viewport) {
        val vp = viewport ?: return@LaunchedEffect
        if (!active) return@LaunchedEffect
        val zoneTop = with(density) { 96.dp.toPx() }      // tiêu đề nổi + status bar
        val zoneBottom = with(density) { 128.dp.toPx() }  // thanh tab nổi
        val maxStep = with(density) { 14.dp.toPx() }
        while (state.dragging != null) {
            withFrameNanos { }
            val y = state.fingerY
            val step = when {
                y < vp.top + zoneTop -> -maxStep * ((vp.top + zoneTop - y) / zoneTop).coerceIn(0f, 1f)
                y > vp.bottom - zoneBottom -> maxStep * ((y - (vp.bottom - zoneBottom)) / zoneBottom).coerceIn(0f, 1f)
                else -> 0f
            }
            if (step != 0f) vp.scroll.scrollBy(step)
        }
    }
    return state
}

/** Bọc một dòng (kèm đường kẻ) ở chế độ sửa: đo chiều cao, dịch khi kéo, dòng đang kéo nổi lên trên. */
internal fun Modifier.templateDragRow(drag: TemplateDragState, item: TemplateItem): Modifier {
    val lifted = drag.dragging == item
    return this.zIndex(if (lifted) 1f else 0f)
        .onSizeChanged { drag.heights[item] = it.height }
        .graphicsLayer {
            translationY = drag.translationOf(item)
            shadowElevation = if (lifted) 8.dp.toPx() else 0f
        }
}

/** Tay nắm ≡: chỉ ở đây mới kéo được (cuộn trang ở phần còn lại của dòng vẫn bình thường). */
@Composable
internal fun TemplateDragHandle(drag: TemplateDragState, item: TemplateItem) {
    val c = LocalVT.current
    val coords = remember { arrayOfNulls<LayoutCoordinates>(1) }
    Box(
        Modifier.padding(start = 2.dp).size(width = 32.dp, height = 40.dp)
            .onGloballyPositioned { coords[0] = it }
            .pointerInput(item) {
                detectDragGestures(
                    onDragStart = { at ->
                        val y = coords[0]?.takeIf { it.isAttached }?.localToWindow(at)?.y ?: 0f
                        drag.start(item, y)
                    },
                    onDragEnd = { drag.end() },
                    onDragCancel = { drag.cancel() },
                ) { change, amount -> change.consume(); drag.dragBy(amount.y) }
            }
            .semantics { contentDescription = tr("Kéo để đổi thứ tự") },
        contentAlignment = Alignment.Center,
    ) { Text("≡", style = VTType.body, color = if (drag.dragging == item) c.accent else c.secondary) }
}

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

/** Một dòng ở chế độ sửa: ô chọn (chạm cả dòng) + ↑ ↓ + tay nắm kéo [handle]. */
@Composable
internal fun TemplateEditRow(
    item: TemplateItem,
    checked: Boolean,
    canUp: Boolean,
    canDown: Boolean,
    onToggle: () -> Unit,
    onUp: () -> Unit,
    onDown: () -> Unit,
    handle: @Composable () -> Unit = {},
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
        handle()
    }
}

@Composable
private fun ArrowButton(glyph: String, desc: String, enabled: Boolean, onClick: () -> Unit) {
    val c = LocalVT.current
    Box(
        // 30×40 (không phải 36×36): chừa chỗ cho tay nắm ≡ trên máy rộng 360 dp mà vẫn đủ to để chạm.
        Modifier.padding(start = 2.dp).size(width = 30.dp, height = 40.dp).clickable(enabled = enabled, onClick = onClick)
            .semantics { contentDescription = desc },
        contentAlignment = Alignment.Center,
    ) { Text(glyph, style = VTType.body, color = if (enabled) c.accent else c.tertiary) }
}

@Composable
private fun TextAction(title: String, color: Color, enabled: Boolean = true, onClick: () -> Unit) {
    Text(title, style = VTType.body, color = color,
        modifier = Modifier.clickable(enabled = enabled, onClick = onClick).padding(vertical = 4.dp))
}
