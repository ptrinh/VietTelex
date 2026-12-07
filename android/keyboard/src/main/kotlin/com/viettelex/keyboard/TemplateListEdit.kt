package com.viettelex.keyboard

/**
 * Chế độ "Sửa" ở tab Mẫu Câu: chọn nhiều để xoá / đưa lên đầu, ↑ ↓ đổi thứ tự. Logic THUẦN
 * (test được); cùng hành vi với iOS `TemplateEdit` (removing/moved/movedToTop).
 *
 * Thứ tự danh sách = thứ tự lưu pref [Keys.USER_TEMPLATES] = thứ tự trên bàn phím (☰), sao lưu
 * và export YAML — nên chỉ cần trả danh sách mới đúng thứ tự rồi ghi lại.
 * Chọn theo chính mục (không theo chỉ số): đổi thứ tự xong vẫn chọn đúng dòng.
 */
object TemplateListEdit {
    /** Bỏ mọi mục nằm trong [selected]; thứ tự phần còn lại giữ nguyên. */
    fun removing(items: List<TemplateItem>, selected: Set<TemplateItem>): List<TemplateItem> =
        if (selected.isEmpty()) items else items.filter { it !in selected }

    /**
     * Chuyển dòng [from] tới vị trí [to] (chỉ số trong danh sách KẾT QUẢ, kẹp vào biên).
     * [from] sai hoặc không đổi chỗ ⇒ trả nguyên danh sách.
     */
    fun moved(items: List<TemplateItem>, from: Int, to: Int): List<TemplateItem> {
        if (from !in items.indices) return items
        val dest = to.coerceIn(0, items.lastIndex)
        if (dest == from) return items
        return items.toMutableList().also { it.add(dest, it.removeAt(from)) }
    }

    /** Các mục đã chọn lên đầu (giữ thứ tự tương đối của chúng), phần còn lại theo sau. */
    fun movedToTop(items: List<TemplateItem>, selected: Set<TemplateItem>): List<TemplateItem> {
        if (selected.isEmpty()) return items
        val (top, rest) = items.partition { it in selected }
        return top + rest
    }

    /** Chọn tất cả ⇄ bỏ chọn hết: đã chọn đủ ⇒ rỗng, còn thiếu ⇒ tất cả. */
    fun toggleAll(items: List<TemplateItem>, selected: Set<TemplateItem>): Set<TemplateItem> =
        if (items.isNotEmpty() && items.all { it in selected }) emptySet() else items.toSet()

    /** Bỏ khỏi lựa chọn những mục không còn trong danh sách (sau xoá / import / sửa). */
    fun pruned(items: List<TemplateItem>, selected: Set<TemplateItem>): Set<TemplateItem> =
        selected.intersect(items.toSet())
}
