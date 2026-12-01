package com.viettelex.android.ime

import android.annotation.SuppressLint
import android.content.Context
import android.view.ViewGroup
import com.viettelex.keyboard.KeyPreviewHeadroom

/**
 * Khung bọc [ImeRootView]: thêm dải TRONG SUỐT phía trên bàn phím cho ô phóng to chữ khi thanh gợi
 * ý không đủ chỗ ([KeyPreviewHeadroom]). Dải = 0 (mặc định) ⇒ khung chỉ là một lớp chuyển tiếp: đo
 * và đặt y hệt view gốc. Ô phóng to (con của view gốc) vẽ ra ngoài khung của nó vào dải nhờ
 * clipChildren = false ở cả hai tầng. Insets / vùng chạm: VietTelexIME.onComputeInsets.
 */
@SuppressLint("ViewConstructor")
class ImeHeadroomHost(context: Context, private val density: Float) : ViewGroup(context) {
    /** "Phóng to chữ khi bấm" — tắt ⇒ không bao giờ có dải. */
    var keyPreview = true
        set(v) { if (field != v) { field = v; requestLayout() } }

    /** Chiều cao dải hiện tại (px); 0 = không có. */
    var headPx = 0
        private set

    init {
        clipChildren = false
        clipToPadding = false
        setWillNotDraw(true)
    }

    val root: ImeRootView? get() = getChildAt(0) as? ImeRootView

    /** Đổi cây view (dựng lại bàn phím): khung giữ nguyên, chỉ thay con. */
    fun setRoot(r: ImeRootView) {
        if (getChildAt(0) === r) return
        removeAllViews()
        (r.parent as? ViewGroup)?.removeView(r)
        addView(r, LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT))
    }

    override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
        val r = root
        if (r == null) { setMeasuredDimension(MeasureSpec.getSize(widthMeasureSpec), 0); return }
        r.measure(widthMeasureSpec, heightMeasureSpec)
        val head = Math.round(KeyPreviewHeadroom.headDp(r.stripHeightPx() / density, keyPreview, r.floating) * density)
        if (head != headPx) {
            headPx = head
            r.balloon.headroomPx = head
        }
        // Thả nổi tự quản clipChildren (ImeRootView.setFloating); còn lại: mở khi có dải.
        if (!r.floating) r.clipChildren = head == 0
        setMeasuredDimension(r.measuredWidth, r.measuredHeight + head)
    }

    override fun onLayout(changed: Boolean, l: Int, t: Int, rr: Int, b: Int) {
        val r = root ?: return
        r.layout(0, headPx, r.measuredWidth, headPx + r.measuredHeight)
    }
}
