package com.viettelex.keyboard

/**
 * Chế độ "Sửa" ở tab Mẫu Câu: chọn nhiều để xoá / đưa lên đầu, ↑ ↓ hoặc kéo ≡ đổi thứ tự. Logic THUẦN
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

    /**
     * Kéo-thả: dòng [from] bị kéo đi [dragDy] px (dương = xuống) ⇒ chỉ số đích trong danh sách
     * KẾT QUẢ (dùng thẳng cho [moved]). [heights] = chiều cao đo được từng dòng (các dòng có thể
     * cao khác nhau — mẫu câu nhiều dòng). Vượt quá NỬA dòng kề bên thì đổi chỗ với dòng đó; kẹp ở
     * hai đầu. [from] sai ⇒ trả [from].
     */
    fun dropIndex(heights: List<Int>, from: Int, dragDy: Float): Int {
        if (from !in heights.indices) return from
        var target = from
        var passed = 0f
        if (dragDy > 0) {
            var j = from + 1
            while (j <= heights.lastIndex && dragDy > passed + heights[j] / 2f) { passed += heights[j]; target = j; j++ }
        } else if (dragDy < 0) {
            var j = from - 1
            while (j >= 0 && -dragDy > passed + heights[j] / 2f) { passed += heights[j]; target = j; j-- }
        }
        return target
    }

    /** Kẹp độ dời của dòng đang kéo để nó không trượt ra ngoài danh sách (đầu dòng 0 … cuối dòng cuối). */
    fun clampedDy(heights: List<Int>, from: Int, dragDy: Float): Float {
        if (from !in heights.indices) return 0f
        val up = heights.subList(0, from).sum().toFloat()
        val down = heights.subList(from + 1, heights.size).sum().toFloat()
        return dragDy.coerceIn(-up, down)
    }

    /**
     * Khi dòng [from] (cao [draggedHeight]) đang được kéo tới [to]: dòng [index] khác phải dịch bao
     * nhiêu px để nhường chỗ (danh sách "đổi thứ tự sống" trước khi thả).
     */
    fun shift(index: Int, from: Int, to: Int, draggedHeight: Int): Int = when {
        index == from -> 0
        from < to && index in (from + 1)..to -> -draggedHeight
        to < from && index in to until from -> draggedHeight
        else -> 0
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
