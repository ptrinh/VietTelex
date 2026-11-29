package com.viettelex.android.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.input.KeyboardCapitalization
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.viettelex.keyboard.CustomSymbols
import com.viettelex.keyboard.Keys
import com.viettelex.keyboard.tr

/**
 * "Ký tự của tôi" (trang con của Phím & cử chỉ, cạnh "Nút emoji"): thêm (dán emoji / ký tự / đoạn
 * ngắn), xoá, đổi thứ tự. Lưu MỘT chuỗi JSON mảng [Keys.CUSTOM_SYMBOLS] ([CustomSymbols]); bàn phím
 * đọc khi mở tab ký tự đặc biệt của bảng emoji — nhóm "Của tôi" đứng đầu. Song sinh iOS.
 */
@Composable
internal fun CustomSymbolsPage(onBack: () -> Unit) {
    val c = LocalVT.current
    var raw by rememberStringPref(Keys.CUSTOM_SYMBOLS, "[]")
    val items = CustomSymbols.load(raw)
    var input by remember { mutableStateOf("") }
    var notice by remember { mutableStateOf<String?>(null) }
    fun save(list: List<String>) { raw = CustomSymbols.encode(list) }

    SubPageHeader(tr("Ký tự của tôi"), onBack, backTitle = "‹ " + FeaturePage.Phim.title)
    VTSection(footer = notice ?: tr(SettingCaption.customSymbols)) {
        val canAdd = input.isNotBlank()
        VTRow {
            VTTextField(input, { input = it; notice = null }, tr("Dán emoji, ký tự hoặc đoạn ngắn"),
                modifier = Modifier.weight(1f), capitalization = KeyboardCapitalization.None)
            Text(tr("Thêm"), style = VTType.body, color = if (canAdd) c.accent else c.tertiary,
                modifier = Modifier.padding(start = 12.dp).clickable(enabled = canAdd) {
                    val next = CustomSymbols.adding(input, items)
                    if (next != null) { save(next); input = "" }
                    else notice = tr("Không thêm được: rỗng, đã có, dài quá %d ký tự hoặc đã đủ %d mục.",
                        CustomSymbols.MAX_LENGTH, CustomSymbols.MAX_ITEMS)
                })
        }
    }
    VTSection(header = if (items.isEmpty()) null else tr("%d mục", items.size)) {
        if (items.isEmpty()) {
            VTRow { Text(tr("Chưa có mục nào — dán emoji hoặc ký tự rồi bấm Thêm."), style = VTType.footnote, color = c.secondary) }
        }
        items.forEachIndexed { i, s ->
            if (i > 0) RowDivider()
            VTRow {
                Text(s, style = VTType.title3, color = c.label, maxLines = 1, overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.weight(1f))
                SymbolButton("↑", tr("Chuyển lên"), i > 0) { save(CustomSymbols.moving(items, i, i - 1)) }
                SymbolButton("↓", tr("Chuyển xuống"), i < items.lastIndex) { save(CustomSymbols.moving(items, i, i + 1)) }
                Box(Modifier.size(40.dp).clickable { save(items - s) }.semantics { contentDescription = tr("Xoá") },
                    contentAlignment = Alignment.Center) { GlyphIcon(Glyph.Trash, c.red, 18.dp) }
            }
        }
    }
}

@Composable
private fun SymbolButton(symbol: String, description: String, enabled: Boolean, onClick: () -> Unit) {
    val c = LocalVT.current
    Box(Modifier.size(40.dp).clickable(enabled = enabled, onClick = onClick).semantics { contentDescription = description },
        contentAlignment = Alignment.Center) {
        Text(symbol, style = VTType.title3, color = if (enabled) c.accent else c.tertiary)
    }
}
