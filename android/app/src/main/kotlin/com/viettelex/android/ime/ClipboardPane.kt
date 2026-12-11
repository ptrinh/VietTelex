package com.viettelex.android.ime

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Bitmap
import android.graphics.drawable.GradientDrawable
import android.text.TextUtils
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.view.accessibility.AccessibilityNodeInfo
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout
import android.view.ViewGroup
import android.widget.BaseAdapter
import android.widget.ListView
import android.widget.TextView
import com.viettelex.keyboard.ClipTime
import com.viettelex.keyboard.ClipboardHistory
import com.viettelex.keyboard.Templates
import com.viettelex.keyboard.tr

/**
 * Bảng lịch sử clipboard — phủ đúng vùng phím (ImeRootView overlay), mở bằng nút 📋 trên
 * strip. ListView tái dùng dòng (lịch sử tới 100 mục — chỉ dựng các dòng đang thấy). Chạm dòng = dán; 📌 ghim/bỏ
 * ghim; ✕ xoá; giữ lâu dòng chữ = "Lưu thành mẫu câu" ([canSaveTemplate]; không cho mục ảnh / mục bí mật);
 * "Xoá hết" giữ mục ghim; "ABC" về bàn phím chữ. Mục ảnh (#193): ảnh thu nhỏ do [thumbLoader]
 * giải mã trên worker, cache nhỏ trong bảng tới khi đóng ([dropThumbs]). Dòng phụ nhỏ dưới mỗi mục: copy
 * lúc nào ([ClipTime.label], tính lúc dựng dòng — không trên đường gõ).
 */
@SuppressLint("ViewConstructor")
class ClipboardPane(context: Context, private val theme: ImeTheme) : FrameLayout(context) {

    interface Listener {
        fun onClipPick(text: String)
        fun onClipTogglePin(text: String)
        fun onClipRemove(text: String)
        fun onClipClearAll()
        fun onClipClose()
        /** Giữ lâu một dòng chữ: lưu thành mẫu câu (cùng đường với ô "+" bảng ☰). */
        fun onClipSaveTemplate(text: String) {}
    }

    /** Mẫu câu bật ⇒ dòng chữ nhận giữ lâu (IME đặt mỗi lần mở bảng). */
    var saveTemplateEnabled = false

    var listener: Listener? = null
    /** (tên file, rộng px, cao px, xong) — IME giải mã trên worker, gọi xong trên main. null = không ảnh. */
    var thumbLoader: ((String, Int, Int, (Bitmap?) -> Unit) -> Unit)? = null
    /** Ảnh thu nhỏ đã giải mã (≤ ClipImages.MAX_IMAGES mục) + tên đang chờ. */
    private val thumbs = HashMap<String, Bitmap>()
    private val thumbsLoading = HashSet<String>()
    /** Test: số ảnh thu nhỏ đang giữ. */
    internal val thumbCount: Int get() = thumbs.size

    /** Đóng bảng: thả ảnh thu nhỏ (RAM) — lần mở sau giải mã lại. */
    fun dropThumbs() {
        thumbs.clear(); thumbsLoading.clear()
    }

    private fun requestThumb(name: String, w: Int, h: Int) {
        if (name in thumbs || !thumbsLoading.add(name)) return
        val loader = thumbLoader ?: run { thumbsLoading.remove(name); return }
        loader(name, w, h) { b ->
            if (!thumbsLoading.remove(name)) return@loader      // đã dropThumbs
            if (b != null) { thumbs[name] = b; adapter.notifyDataSetChanged() }
        }
    }
    private sealed class Row {
        data class Note(val text: String, val sp: Float, val alpha: Float, val center: Boolean) : Row()
        data class Clip(val item: ClipboardHistory.Item) : Row()
        /** "Xoá hết" cuối danh sách — khi hàng tiêu đề ẩn ([show] compact). */
        object ClearAll : Row()
    }
    private var rows: List<Row> = emptyList()
    /** Mốc "bây giờ" của lần [show] — mọi dòng cùng một mốc (cuộn không làm nhãn nhảy). */
    private var shownAt = 0L
    private val adapter = object : BaseAdapter() {
        override fun getCount() = rows.size
        override fun getItem(position: Int): Any = rows[position]
        override fun getItemId(position: Int) = position.toLong()
        override fun getViewTypeCount() = 3
        override fun getItemViewType(position: Int) = when (rows[position]) { is Row.Clip -> 1; is Row.ClearAll -> 2; else -> 0 }
        override fun isEnabled(position: Int) = false       // dòng tự bắt chạm
        override fun areAllItemsEnabled() = false
        override fun getView(position: Int, convertView: View?, parent: ViewGroup?): View =
            when (val r = rows[position]) {
                is Row.Clip -> ((convertView as? ClipRow) ?: ClipRow()).also { it.bind(r.item) }
                is Row.Note -> ((convertView as? TextView) ?: label("", r.sp)).also { bindNote(it, r) }
                is Row.ClearAll -> convertView ?: FrameLayout(context).apply {
                    addView(button(tr("Xoá hết")) { listener?.onClipClearAll() },
                        LayoutParams(-2, -2, Gravity.END).apply { marginEnd = dp(6f) })
                }
            }
    }
    private val scroll = ListView(context).apply {
        isVerticalScrollBarEnabled = true
        divider = null; dividerHeight = 0
        selector = android.graphics.drawable.ColorDrawable(0)
        cacheColorHint = 0
        adapter = this@ClipboardPane.adapter
    }
    /** Test: số dòng của danh sách / số dòng view đang được dựng. */
    internal val rowCount: Int get() = rows.size
    /** Test: hàng tiêu đề đang hiện / danh sách có dòng "Xoá hết". */
    internal val headerShown: Boolean get() = header.visibility == View.VISIBLE
    internal val hasClearRow: Boolean get() = rows.any { it is Row.ClearAll }
    /** Test: chạm nút "Xoá hết" của dòng cuối danh sách (đang được dựng). */
    internal fun clickClearRowForTest() {
        for (i in 0 until scroll.childCount) {
            val f = scroll.getChildAt(i) as? FrameLayout ?: continue
            if (f is ClipRow) continue
            f.getChildAt(0)?.performClick()
        }
    }
    internal val builtRowCount: Int get() = scroll.childCount
    /** Test: khung dòng mục clipboard thứ [i] trong các dòng đang dựng (null = không phải dòng mục). */
    internal fun builtClipRow(i: Int): View? = (scroll.getChildAt(i) as? ClipRow)?.row
    private fun dp(v: Float) = theme.dp(v).toInt()

    /** Hàng tiêu đề (Clipboard · Xoá hết · ABC) — ẩn khi dải gợi ý đang hiện ([show] compact). */
    private val header = LinearLayout(context)

    init {
        setBackgroundColor(theme.paneBg)
        isClickable = true              // chạm vùng trống không rơi xuống phím
        val col = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
        header.orientation = LinearLayout.HORIZONTAL
        header.gravity = Gravity.CENTER_VERTICAL
        header.setPadding(dp(12f), dp(4f), dp(4f), dp(2f))
        header.addView(label("Clipboard", 15f, bold = true), LinearLayout.LayoutParams(0, -2, 1f))
        header.addView(button(tr("Xoá hết")) { listener?.onClipClearAll() })
        header.addView(button("ABC") { listener?.onClipClose() })
        col.addView(header, LinearLayout.LayoutParams(-1, -2))
        col.addView(scroll, LinearLayout.LayoutParams(-1, 0, 1f))
        addView(col, LayoutParams(-1, -1))
    }

    /**
     * Nạp lại danh sách (ghim trên, mới nhất trước). [compact]: dải gợi ý đang hiện (nút clipboard trên
     * dải đóng bảng) ⇒ bỏ hàng tiêu đề cho danh sách rộng hơn, "Xoá hết" xuống cuối danh sách. Không có
     * dải ⇒ giữ hàng tiêu đề (nút "ABC" là lối đóng duy nhất).
     */
    fun show(items: List<ClipboardHistory.Item>, enabled: Boolean, incognito: Boolean, now: Long = System.currentTimeMillis(),
             compact: Boolean = false) {
        header.visibility = if (compact) View.GONE else View.VISIBLE
        shownAt = now
        rows = if (items.isEmpty()) {
            val msg = when {
                !enabled -> tr("Lịch sử clipboard đang tắt — bật trong app VietTelex › Tính Năng › Riêng tư & sao lưu.")
                incognito -> tr("Đang ẩn danh — không lưu mục mới.")
                else -> tr("Chưa có mục nào — copy gì đó rồi mở lại. Ghim để giữ lâu.")
            }
            listOf(Row.Note(msg, 14f, 0.6f, center = true))
        } else {
            items.map { Row.Clip(it) } +
                (if (compact && items.any { !it.pinned }) listOf(Row.ClearAll) else emptyList()) +
                (if (incognito) listOf(Row.Note(tr("Đang ẩn danh — không lưu mục mới."), 12f, 0.6f, center = false)) else emptyList())
        }
        adapter.notifyDataSetChanged()
    }

    fun scrollTop() { scroll.setSelection(0) }

    /** Thông báo ngắn đầu danh sách (vd đã đủ số mục ghim miễn phí). */
    fun showNotice(msg: String) {
        rows = listOf<Row>(Row.Note(msg, 13f, 0.8f, center = false)) + rows
        adapter.notifyDataSetChanged()
        scrollTop()
    }

    private fun bindNote(v: TextView, r: Row.Note) {
        v.text = r.text
        v.setTextSize(TypedValue.COMPLEX_UNIT_SP, r.sp)
        v.setTextColor(theme.withAlpha(theme.ink, r.alpha))
        v.gravity = if (r.center) Gravity.CENTER else Gravity.START
        val pad = if (r.center) dp(16f) else dp(6f)
        v.setPadding(dp(16f), pad, dp(16f), if (r.center) pad else dp(8f))
    }

    /** Một dòng mục clipboard — view dựng một lần, [bind] khi tái dùng. Lề ngoài nằm ở khung bọc (ListView bỏ margin). */
    private inner class ClipRow : FrameLayout(context) {
        private var item: ClipboardHistory.Item? = null
        /** Khung bo góc nhận chạm (dán) / giữ lâu (lưu mẫu câu). */
        lateinit var row: LinearLayout
        private val text = label("", 15f).apply {
            maxLines = 2; ellipsize = TextUtils.TruncateAt.END
            setPadding(0, dp(6f), dp(4f), 0)
        }
        /** Copy lúc nào — chữ nhỏ, mờ; nằm trong cùng vùng chạm "dán" của dòng. */
        private val time = label("", 11f, alpha = 0.55f).apply {
            maxLines = 1
            setPadding(0, dp(1f), dp(4f), dp(5f))
            importantForAccessibility = IMPORTANT_FOR_ACCESSIBILITY_NO
        }
        private var pinId = ImeIcons.PIN
        private var pinAlpha = 0.6f
        // Icon thay chữ "Ghim" (tester 15/11/2026: gọn hơn, nhường chỗ cho nội dung) — như iOS pin / pin.fill.
        private val pin = iconButton({ pinId }, { pinAlpha }) { item?.let { listener?.onClipTogglePin(it.text) } }
        private val del = iconButton({ ImeIcons.DELETE_X }, { 0.6f }, size = 22f) { item?.let { listener?.onClipRemove(it.text) } }
            .apply { contentDescription = tr("Xoá mục") }
        /** Ảnh thu nhỏ (mục ảnh) — ẩn ở mục chữ. */
        private val thumb = ImageView(context).apply {
            scaleType = ImageView.ScaleType.FIT_START
            visibility = View.GONE
            setPadding(0, dp(4f), dp(8f), dp(4f))
        }

        init {
            val r = LinearLayout(context).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER_VERTICAL
                background = GradientDrawable().apply { cornerRadius = theme.dp(8f); setColor(theme.keyFill) }
                setPadding(dp(12f), dp(2f), dp(2f), dp(2f))
                minimumHeight = dp(44f)
                setOnClickListener { item?.let { listener?.onClipPick(it.text) } }
                // Giữ lâu = lưu thành mẫu câu. Trả true ⇒ View tự rung LONG_PRESS và nhả tay KHÔNG dán;
                // dòng không lưu được (ảnh / bí mật / Mẫu câu tắt) trả false — không chặn gì.
                setOnLongClickListener {
                    val c = item ?: return@setOnLongClickListener false
                    if (!saveTemplateEnabled || Templates.clipSource(c) == null) return@setOnLongClickListener false
                    listener?.onClipSaveTemplate(c.text)
                    true
                }
                // TalkBack: đặt tên cho thao tác giữ lâu (chỉ ở dòng lưu được).
                accessibilityDelegate = object : View.AccessibilityDelegate() {
                    override fun onInitializeAccessibilityNodeInfo(host: View, info: AccessibilityNodeInfo) {
                        super.onInitializeAccessibilityNodeInfo(host, info)
                        val c = item
                        if (c != null && saveTemplateEnabled && Templates.clipSource(c) != null) {
                            info.addAction(AccessibilityNodeInfo.AccessibilityAction(
                                AccessibilityNodeInfo.ACTION_LONG_CLICK, tr("Lưu thành mẫu câu")))
                        }
                    }
                }
            }
            row = r
            r.addView(thumb, LinearLayout.LayoutParams(dp(THUMB_W), dp(THUMB_H)))
            val body = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
            body.addView(text, LinearLayout.LayoutParams(-1, -2))
            body.addView(time, LinearLayout.LayoutParams(-1, -2))
            r.addView(body, LinearLayout.LayoutParams(0, -2, 1f))
            r.addView(pin); r.addView(del)
            addView(r, LayoutParams(-1, -2).apply { setMargins(dp(8f), dp(3f), dp(8f), dp(3f)) })
        }

        fun bind(it: ClipboardHistory.Item) {
            item = it
            val img = it.image
            if (img != null) {
                thumb.visibility = View.VISIBLE
                val b = thumbs[img]
                thumb.setImageBitmap(b)
                if (b == null) requestThumb(img, dp(THUMB_W), dp(THUMB_H))
                text.text = tr("Ảnh")
                text.contentDescription = tr("Dán ảnh")
            } else {
                if (thumb.visibility != View.GONE) { thumb.setImageDrawable(null); thumb.visibility = View.GONE }
                text.text = it.text.replace('\n', ' ').take(300)
                text.contentDescription = tr("Dán: %s", it.text.take(80))
            }
            time.text = ClipTime.label(it.at, shownAt)
            pinId = if (it.pinned) ImeIcons.PIN_FILL else ImeIcons.PIN
            pinAlpha = if (it.pinned) 1f else 0.6f
            pin.contentDescription = if (it.pinned) tr("Bỏ ghim") else tr("Ghim")
            pin.invalidate()
        }
    }

    private companion object {
        /** Khung ảnh thu nhỏ trong dòng (dp). */
        const val THUMB_W = 96f
        const val THUMB_H = 56f
    }

    private fun label(s: String, sp: Float, bold: Boolean = false, alpha: Float = 1f) = TextView(context).apply {
        text = s
        setTextSize(TypedValue.COMPLEX_UNIT_SP, sp)
        setTextColor(theme.withAlpha(theme.ink, alpha))
        if (bold) setTypeface(typeface, android.graphics.Typeface.BOLD)
    }

    /** Nút icon vuông 40 dp (vùng chạm ≥ 40 dp) — vẽ [ImeIcons] màu chữ của theme. */
    private fun iconButton(id: () -> Int, alpha: () -> Float, size: Float = 20f, onClick: () -> Unit) = object : View(context) {
        private val paint = android.graphics.Paint(android.graphics.Paint.ANTI_ALIAS_FLAG)
        override fun onDraw(c: android.graphics.Canvas) {
            paint.color = theme.withAlpha(theme.ink, alpha())
            ImeIcons.draw(c, id(), width / 2f, height / 2f, dp(size).toFloat(), paint)
        }
    }.apply {
        layoutParams = LinearLayout.LayoutParams(dp(40f), dp(40f))
        isClickable = true
        setOnClickListener { onClick() }
    }

    private fun button(s: String, alpha: Float = 0.85f, onClick: () -> Unit) = label(s, 14f, alpha = alpha).apply {
        gravity = Gravity.CENTER
        minWidth = dp(44f); minHeight = dp(40f)
        setPadding(dp(10f), 0, dp(10f), 0)
        setOnClickListener { onClick() }
    }
}
