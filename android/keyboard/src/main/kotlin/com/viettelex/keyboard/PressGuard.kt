package com.viettelex.keyboard

import kotlin.math.max

/**
 * Bấm CÓ CHỦ ĐÍCH — THUẦN (26/12/2026). Hai đích hay bị chạm nhầm lúc gõ: nút 📋 trên thanh gợi ý (nằm ngay trên
 * o / p, một chạm là bảng clipboard phủ lên phím) và phím ⇧. Bản iOS: iOS/Keyboard/TouchGeometry.swift
 * (`PressGuard`) — CÙNG luật, cùng hằng số, sửa cả hai. Pinned by PressGuardTests.
 *
 * Nút 📋 (đang đóng) chỉ mở khi đủ cả bốn:
 *  1. KHÔNG đang gõ: không phím nào còn đè, và phím gần nhất chạm / nhấc đã quá [TYPING_WINDOW_MS]. Cú bấm bắt đầu
 *     trong cửa sổ đó bị bỏ luôn (nhấc muộn cũng không tính); có phím chạm xuống GIỮA lúc bấm cũng bỏ.
 *  2. Chạm gọn: bắt đầu và nhấc trong vùng nút, trôi không quá [MAX_SLIDE] (trượt từ nút xuống hàng phím, hay từ
 *     phím lên nút, đều không mở).
 *  3. Vùng nút không chạy tới mép dưới thanh: chỉ tới đáy icon + [KEY_SIDE_MARGIN] ([clipboardBottom]).
 *  4. Không phải chạm phớt ([isGraze]).
 * Bảng đang MỞ (nút là nút đóng, dưới bảng không có phím chữ): cả ô, không luật nào ở trên — chạm thường là đóng.
 *
 * Phím ⇧: CHỈ lọc chạm phớt (người gõ nhanh bấm ⇧ giữa chừng nên không có cửa sổ "đang gõ"). ⇧ vẫn bật ngay khi
 * ngón đè đủ [GRAZE_MS], khi phím khác chạm xuống lúc ⇧ còn đè, hoặc lúc nhấc nếu không phải chạm phớt ([Gate]).
 *
 * Trợ năng / chạm không phải ngón tay ([Source.ASSISTIVE]) không bao giờ bị lọc.
 */
object PressGuard {
    /**
     * Cửa sổ "đang gõ" (ms). Khoảng cách giữa hai phím khi gõ thường 100–350 ms; rời hàng phím, nhắm một icon
     * nhỏ trên thanh rồi bấm mất lâu hơn thế. 500 = trên khoảng gõ dài nhất thường gặp một quãng, mà chờ nửa giây
     * sau phím cuối thì người bấm thật không thấy trễ. Giá trị khởi đầu — chỉnh theo log Debug mode.
     */
    const val TYPING_WINDOW_MS = 500L
    /** Chạm gọn: ngón trôi quá ngần này (dp / pt) từ điểm chạm xuống ⇒ không phải bấm nút. */
    const val MAX_SLIDE = 10f
    /** Vùng nút 📋 dừng ở đáy icon + ngần này (dp / pt) về phía hàng phím. */
    const val KEY_SIDE_MARGIN = 2f
    /**
     * Chạm phớt: ngắn hơn ngần này (ms). Màn hình quét 60 Hz ⇒ thời lượng đo được nhảy bậc ~16,7 ms; dưới 40 ms =
     * ngón chỉ có mặt 1–2 lượt quét (quệt ngang), trong khi một cú bấm có chủ đích thường 50–150 ms. Cũng là
     * độ trễ tối đa trước khi ⇧ bật lúc đè. Giá trị khởi đầu — chỉnh theo log Debug mode.
     */
    const val GRAZE_MS = 40L
    /** "Nhẹ": vùng tiếp xúc nhỏ hơn ngần này × vùng tiếp xúc quen của chính người dùng ([Contact.mean]). */
    const val LIGHT_RATIO = 0.7
    /** Cần ít nhất ngần này phím đã gõ mới tin được [Contact.mean]. */
    const val BASELINE_MIN_SAMPLES = 8
    private const val BASELINE_WINDOW = 16

    enum class Source { FINGER, ASSISTIVE }

    /** Kết quả + luật đã bỏ cú bấm ([log] ghi vào log Debug mode). */
    enum class Verdict(val log: String) {
        ACCEPTED("accepted"),
        /** Ngoài vùng nút (kể cả dải mép dưới sát hàng phím, nhấc ngoài nút). */
        OUTSIDE("ignored:outside"),
        /** Còn phím đang đè. */
        KEY_DOWN("ignored:key-down"),
        /** Trong cửa sổ đang gõ, hoặc có phím chạm xuống giữa lúc bấm. */
        TYPING("ignored:typing"),
        /** Ngón trôi quá [MAX_SLIDE]. */
        SLID("ignored:slid"),
        /** Chạm phớt: rất ngắn và nhẹ (hoặc rất ngắn khi máy không báo vùng tiếp xúc dùng được). */
        GRAZE("ignored:graze");
        val accepted: Boolean get() = this == ACCEPTED
    }

    /**
     * Vùng tiếp xúc QUEN của người dùng: trung bình trượt các lần chạm phím gần đây (đơn vị của máy — iOS
     * `majorRadius`, Android `touchMajor` / `size`; chỉ so TỈ LỆ nên không cần đổi đơn vị). Đường phím: mỗi phím
     * một lần [add] (vài phép tính số thực, không cấp phát).
     *
     * [usable] = đã đủ mẫu VÀ máy thật sự đo (có máy báo một hằng số cho mọi chạm ⇒ min = max ⇒ không dùng được,
     * lúc đó [isLight] trả null và chỉ còn xét thời lượng).
     */
    class Contact {
        var count = 0; private set
        var mean = 0.0; private set
        private var min = 0.0
        private var max = 0.0

        fun add(size: Double) {
            if (!(size > 0.0)) return
            if (count == 0) { mean = size; min = size; max = size }
            else {
                if (size < min) min = size
                if (size > max) max = size
                mean += (size - mean) / minOf(count + 1, BASELINE_WINDOW)
            }
            if (count < Int.MAX_VALUE) count++
        }

        val usable: Boolean get() = count >= BASELINE_MIN_SAMPLES && max > min

        /** [size] nhẹ so với thói quen? null = không có số đo dùng được (máy không báo, chưa đủ mẫu). */
        fun isLight(size: Double): Boolean? = if (!usable || !(size > 0.0)) null else size < LIGHT_RATIO * mean
    }

    /**
     * Chạm phớt: rất ngắn VÀ nhẹ. Rất ngắn mà vùng tiếp xúc bình thường ⇒ KHÔNG lọc: ngón đã áp trọn xuống mặt
     * kính trong ngần ấy thời gian là một cú gõ mạnh, nhanh — bỏ nó là nuốt phím của người gõ nhanh (ở ⇧ là sai
     * hoa / thường), còn cú quệt thì hầu như không bao giờ có vùng tiếp xúc đầy. Không có số đo dùng được ⇒ chỉ xét
     * thời lượng. Thời lượng 0 (down và up cùng một mốc giờ) = chạm do máy bơm vào (công cụ tự động), ngón tay
     * thật luôn kéo dài ít nhất một lượt quét ⇒ không lọc.
     */
    fun isGraze(durationMs: Long, size: Double, baseline: Contact): Boolean {
        if (durationMs <= 0L || durationMs >= GRAZE_MS) return false
        return baseline.isLight(size) ?: true
    }

    /** Phím ⇧ nhấc sau [durationMs]: nhận hay bỏ (chỉ luật chạm phớt). */
    fun shift(durationMs: Long, size: Double, baseline: Contact, source: Source = Source.FINGER): Verdict =
        if (source == Source.FINGER && isGraze(durationMs, size, baseline)) Verdict.GRAZE else Verdict.ACCEPTED

    /** Mép dưới vùng nút 📋 khi bảng đóng: đáy icon + [KEY_SIDE_MARGIN], không quá mép dưới ô. */
    fun clipboardBottom(zoneBottom: Float, iconCenterY: Float, iconHalfHeight: Float): Float =
        minOf(zoneBottom, iconCenterY + iconHalfHeight + KEY_SIDE_MARGIN)

    /** ([x], [y]) thuộc nút 📋? Ô [l, r) × [t, zoneBottom); bảng đóng ⇒ chỉ tới [bottom]. */
    fun clipboardContains(x: Float, y: Float, l: Float, t: Float, r: Float, zoneBottom: Float, bottom: Float,
                          panelOpen: Boolean): Boolean =
        x >= l && x < r && y >= t && y < (if (panelOpen) zoneBottom else bottom)

    /**
     * Nút trên thanh gợi ý (☰, con trỏ, 🎤, 😊 / Dịch, ⌄, nhân vật — và 📋 với vùng chạm thu lại): ngón chạm xuống
     * lúc [now] (ms), cú bấm có được bắt đầu không. [inside] = điểm chạm thuộc nút; [exit] = nút đang là LỐI RA
     * của thứ đang mở (đóng bảng mẫu câu / clipboard / sửa văn bản) ⇒ không lọc — đóng phải luôn dễ. [lastKey] =
     * lần gần nhất một phím chạm / nhấc (null = chưa gõ), [keyDown] = còn phím đang đè. Quyết ở lúc CHẠM XUỐNG ⇒
     * áp cho cả chạm lẫn giữ lâu trên nút.
     */
    fun stripDown(inside: Boolean, now: Long, exit: Boolean, lastKey: Long?, keyDown: Boolean,
                  source: Source = Source.FINGER): Verdict {
        if (!inside) return Verdict.OUTSIDE
        if (exit || source == Source.ASSISTIVE) return Verdict.ACCEPTED
        if (keyDown) return Verdict.KEY_DOWN
        if (lastKey != null && now - lastKey < TYPING_WINDOW_MS) return Verdict.TYPING
        return Verdict.ACCEPTED
    }

    /**
     * Ngón (đã được [stripDown] nhận lúc [downAt]) nhấc lúc [now]; [inside] = điểm nhấc còn thuộc nút. [travel] =
     * quãng xa nhất ngón đã rời điểm chạm xuống, [size] = vùng tiếp xúc lớn nhất của cú bấm.
     */
    fun stripUp(downAt: Long, inside: Boolean, now: Long, travel: Float, size: Double, exit: Boolean, lastKey: Long?,
                baseline: Contact, source: Source = Source.FINGER): Verdict {
        if (!inside) return Verdict.OUTSIDE
        if (exit || source == Source.ASSISTIVE) return Verdict.ACCEPTED
        if (travel > MAX_SLIDE) return Verdict.SLID
        if (lastKey != null && lastKey >= downAt) return Verdict.TYPING
        if (isGraze(now - downAt, size, baseline)) return Verdict.GRAZE
        return Verdict.ACCEPTED
    }

    /**
     * Giữ lâu trên nút sắp kích hoạt (cú bấm đã qua [stripDown] lúc [downAt]): có phím chạm xuống / nhấc từ lúc
     * đó ⇒ bỏ. Chạm phớt không liên quan (đã giữ lâu); quãng trôi do bộ nhận giữ lâu của từng nền tảng lo.
     */
    fun stripHold(downAt: Long, exit: Boolean, lastKey: Long?, source: Source = Source.FINGER): Verdict {
        if (exit || source == Source.ASSISTIVE) return Verdict.ACCEPTED
        if (lastKey != null && lastKey >= downAt) return Verdict.TYPING
        return Verdict.ACCEPTED
    }

    /** Nút 📋: ngón chạm xuống ([x], [y]) lúc [now] — [stripDown] với vùng chạm [clipboardContains] (bảng mở = lối ra). */
    fun clipboardDown(x: Float, y: Float, now: Long, l: Float, t: Float, r: Float, zoneBottom: Float, bottom: Float,
                      panelOpen: Boolean, lastKey: Long?, keyDown: Boolean, source: Source = Source.FINGER): Verdict {
        val open = panelOpen || source == Source.ASSISTIVE
        return stripDown(clipboardContains(x, y, l, t, r, zoneBottom, bottom, open), now, panelOpen, lastKey, keyDown, source)
    }

    /** Nút 📋: ngón (đã được [clipboardDown] nhận lúc [downAt]) nhấc ở ([x], [y]) lúc [now] — [stripUp]. */
    fun clipboardUp(downAt: Long, x: Float, y: Float, now: Long, travel: Float, size: Double,
                    l: Float, t: Float, r: Float, zoneBottom: Float, bottom: Float, panelOpen: Boolean,
                    lastKey: Long?, baseline: Contact, source: Source = Source.FINGER): Verdict {
        val open = panelOpen || source == Source.ASSISTIVE
        return stripUp(downAt, clipboardContains(x, y, l, t, r, zoneBottom, bottom, open), now, travel, size, panelOpen,
            lastKey, baseline, source)
    }

    /**
     * Một dòng log Debug mode cho một cú bấm trên một đích được lọc ([target]: clip, shift, menu, emoji, translate,
     * mic, edit, dismiss, buddy) — KHÔNG có chữ đã gõ, không tên phím nào khác.
     */
    fun logLine(target: String, durationMs: Long?, size: Double, baseline: Contact, sinceKeyMs: Long?, verdict: Verdict): String =
        "press $target dur=${durationMs?.let { max(it, 0L).toString() + "ms" } ?: "-"} size=${num(size)} base=${if (baseline.usable) num(baseline.mean) else "-"}" +
            " since=${sinceKeyMs?.let { max(it, 0L).toString() + "ms" } ?: "-"} ${verdict.log}"

    private fun num(v: Double): String = if (v > 0.0) (Math.round(v * 100.0) / 100.0).toString() else "-"

    /**
     * Cú bấm ⇧ đang CHỜ (chưa bật): ⇧ đổi trạng thái ngay lúc chạm sẽ không kịp biết đó là chạm phớt, nên trạng
     * thái shift, âm, rung, sáng phím đều hoãn tới khi [activate] — muộn nhất [GRAZE_MS] sau khi chạm.
     *
     *  - [begin] lúc ngón chạm ⇧; view hẹn giờ [GRAZE_MS] rồi gọi [activate].
     *  - Phím khác chạm xuống lúc còn chờ ⇒ view gọi [activate] TRƯỚC phím đó (lăn ⇧ + chữ nhanh vẫn ra chữ hoa).
     *  - Nhấc lúc còn chờ ⇒ [release]: ACCEPTED ⇒ view bật ⇧ rồi nhả như một chạm thường; GRAZE ⇒ bỏ, không gì đổi.
     * Giờ đưa vào ShiftHold luôn là [downAt] (giờ chạm THẬT) ⇒ chạm đôi Caps Lock / lăn ngón tính như cũ.
     */
    class Gate {
        var pending = false; private set
        var downAt = 0L; private set
        var size = 0.0; private set

        fun begin(now: Long, size: Double) { pending = true; downAt = now; this.size = size }
        /** Vùng tiếp xúc lớn dần trong lúc đè: giữ số lớn nhất. */
        fun grow(size: Double) { if (size > this.size) this.size = size }
        /** Đè đủ lâu / phím khác chạm xuống: true đúng MỘT lần nếu đang chờ ⇒ view bật ⇧. */
        fun activate(): Boolean { if (!pending) return false; pending = false; return true }
        /** Nhấc lúc còn chờ. */
        fun release(now: Long, baseline: Contact, source: Source = Source.FINGER): Verdict {
            pending = false
            return shift(now - downAt, size, baseline, source)
        }
        fun cancel() { pending = false }
    }
}
