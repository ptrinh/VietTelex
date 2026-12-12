package com.viettelex.android.ime

/**
 * Phát hiện "con trỏ bị dời từ NGOÀI" (spec §4.1, thay textWillChange của iOS).
 *
 * onUpdateSelection tới BẤT ĐỒNG BỘ, thường trễ sau edit của chính mình: gõ
 * nhanh thì edit 2 đã gửi trước khi update của edit 1 về. Vì vậy giữ một hàng
 * đợi các vị trí con trỏ MONG ĐỢI (mỗi thao tác đẩy một mốc, kể cả mốc giữa
 * delete→insert phòng app không tôn trọng batch edit). Update khớp một mốc ⇒
 * của mình (bỏ các mốc cũ hơn). Không khớp mốc nào ⇒ đổi từ ngoài.
 *
 * [WILDCARD] = thao tác không biết trước độ dời (KEYCODE_DEL xoá cả grapheme,
 * ENTER, xoá sạch ô): khớp mọi vị trí, một lần.
 *
 * newSelStart < 0 = app "không biết" (spec InputMethodService) — KHÔNG phải đổi từ
 * ngoài: con trỏ thành chưa biết, báo kế tiếp được nhận làm mốc.
 *
 * [reliable]: app đã báo ít nhất một update khớp CHÍNH XÁC mốc của mình trong phiên ⇒
 * báo cáo selection theo kịp edit của mình, [cursor] dùng được làm offset tuyệt đối
 * (setSelection) và bản sao văn bản (shadow) trong IcProxy tin được.
 *
 * Mốc HẾT HẠN sau [STALE_MS]: app nào bỏ sót update cho edit của mình (gộp, hoặc không báo
 * gì) để lại mốc cũ trong hàng đợi, rồi vài giây sau người dùng chạm đúng vị trí đó (gõ "lam lúc",
 * chạm lại sau "lam") ⇒ bị nhận nhầm là của mình, engine không reset, phím dấu không sửa được từ
 * cũ. WILDCARD cũ còn tệ hơn: khớp MỌI cú chạm. Update thật của mình về trong vài trăm ms.
 *
 * THUẦN — pinned by SelectionTrackerTest.
 */
class SelectionTracker(private val clock: () -> Long = { System.nanoTime() / 1_000_000 }) {
    private val queue = IntArray(CAP)
    /** Lúc đẩy từng mốc (ms, [clock]). */
    private val queueAt = LongArray(CAP)
    /** Mốc là selection (vuốt ⌫ bôi đen): [queue] = đầu, [queueEnd] = cuối; mốc con trỏ ⇒ bằng nhau. */
    private val queueEnd = IntArray(CAP)
    private var n = 0

    /** Vị trí con trỏ mới nhất đã biết/mong đợi (UTF-16); -1 = chưa biết. */
    var cursor = -1
        private set

    /** Xem doc lớp. */
    var reliable = false
        private set

    /** Selection (không rỗng) app báo gần nhất; -1 = không có. */
    private var selStart = -1
    private var selEnd = -1
    val hasSelection: Boolean get() = selStart >= 0
    /** Đầu/cuối selection app báo ([hasSelection]); -1 = không có. */
    val selectionStart: Int get() = selStart
    val selectionEnd: Int get() = selEnd

    fun reset(selStart: Int, selEnd: Int) {
        n = 0
        reliable = false
        cursor = if (selStart >= 0 && selStart == selEnd) selStart else -1
        setSelection(selStart, selEnd)
    }

    private fun setSelection(a: Int, b: Int) {
        if (a >= 0 && b >= 0 && a != b) { selStart = minOf(a, b); selEnd = maxOf(a, b) }
        else { selStart = -1; selEnd = -1 }
    }

    /** Mình vừa xoá `count` đơn vị UTF-16 trước con trỏ. */
    fun deleted(count: Int) {
        if (count <= 0) return
        if (hasSelection) { unknown(); return }       // xoá trước selection: không tính dời
        if (cursor < 0) { push(WILDCARD); return }
        cursor = maxOf(0, cursor - count)
        push(cursor)
    }

    /** Mình vừa chèn chuỗi dài `len` (UTF-16) tại con trỏ (commitText thay cả selection). */
    fun inserted(len: Int) {
        if (hasSelection) {
            cursor = selStart + len
            setSelection(-1, -1)
            push(cursor)
            return
        }
        if (len <= 0) return
        if (cursor < 0) { push(WILDCARD); return }
        cursor += len
        push(cursor)
    }

    /** Mình vừa setSelection(pos, pos). */
    fun movedTo(pos: Int) {
        setSelection(-1, -1)
        cursor = pos
        push(pos)
    }

    /** Mình vừa setSelection(start, end) bôi đen (vuốt ⌫): update khớp ⇒ không phải đổi từ ngoài. */
    fun selectedByMe(start: Int, end: Int) {
        setSelection(start, end)
        cursor = -1
        push(minOf(start, end), maxOf(start, end))
    }

    /** Thao tác không biết trước con trỏ về đâu. */
    fun unknown() {
        cursor = -1
        setSelection(-1, -1)
        push(WILDCARD)
    }

    val hasPending: Boolean get() = n > 0

    /** @return true nếu đây là thay đổi từ NGOÀI (phải reset engine). */
    fun onUpdate(newSelStart: Int, newSelEnd: Int): Boolean {
        dropStale()
        if (newSelStart < 0 || newSelEnd < 0) {
            // "Không biết" — không reset engine; mốc cũ vô nghĩa, nhận báo kế tiếp làm mốc.
            n = 0; cursor = -1; reliable = false
            setSelection(-1, -1)
            push(WILDCARD)
            return false
        }
        if (newSelStart != newSelEnd) {
            val a = minOf(newSelStart, newSelEnd); val b = maxOf(newSelStart, newSelEnd)
            for (i in 0 until n) {
                if (queue[i] == a && queueEnd[i] == b) {
                    drop(i + 1)
                    if (n == 0) { cursor = -1; setSelection(a, b) }
                    return false
                }
            }
            n = 0; cursor = -1
            setSelection(newSelStart, newSelEnd)
            return true
        }
        setSelection(-1, -1)
        for (i in 0 until n) {
            val q = queue[i]
            if (q == WILDCARD || (q == newSelStart && queueEnd[i] == q)) {
                if (q != WILDCARD) reliable = true
                drop(i + 1)
                // Mốc cuối vừa khớp ⇒ con trỏ chắc chắn; còn mốc sau ⇒ giữ dự đoán.
                if (n == 0) cursor = newSelStart
                return false
            }
        }
        if (n == 0 && newSelStart == cursor) return false   // app báo lặp
        n = 0
        cursor = newSelStart
        return true
    }

    private fun push(v: Int, end: Int = v) {
        if (n == CAP) drop(1)
        queue[n] = v; queueEnd[n] = end; queueAt[n] = clock(); n++
    }

    /** Bỏ các mốc quá [STALE_MS] (cũ nhất ở đầu hàng đợi). */
    private fun dropStale() {
        if (n == 0) return
        val now = clock()
        var k = 0
        while (k < n && now - queueAt[k] > STALE_MS) k++
        if (k > 0) drop(k)
    }

    private fun drop(k: Int) {
        if (k >= n) { n = 0; return }
        System.arraycopy(queue, k, queue, 0, n - k)
        System.arraycopy(queueEnd, k, queueEnd, 0, n - k)
        System.arraycopy(queueAt, k, queueAt, 0, n - k)
        n -= k
    }

    companion object {
        const val WILDCARD = Int.MIN_VALUE
        /** Tuổi tối đa của một mốc chờ update (ms). */
        const val STALE_MS = 2_000L
        private const val CAP = 32
    }
}
