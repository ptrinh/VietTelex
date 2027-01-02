package com.viettelex.android.ime

import com.viettelex.keyboard.BarLayout

/**
 * Hình học slot thanh gợi ý — THUẦN. 3 slot BẰNG NHAU, cố định theo bề rộng bar (không
 * theo nội dung) ⇒ không "lúc rộng lúc hẹp" như lỗi iOS 27/09/2026. Thẻ Dán thay CẢ bar
 * (StripView không vẽ slot khi thẻ hiện). Pinned by StripGeometryTest.
 */
object StripGeometry {
    /** Chiều cao pill (thẻ Dán, chip số, Khôi phục) và ô nhấn slot, dp. */
    const val PILL_H = 32f
    /** Bề ngang ô icon con trỏ (sau ô mẫu câu) / ô 📋 (mép phải), dp. */
    const val TOOL_W = 44f
    const val CLIP_W = 40f
    /** Ô 🎤 gõ giọng nói (trái ô 📋), dp. */
    const val MIC_W = 40f

    /**
     * #175: bề ngang cụm công cụ mép phải (dp) = 📋 (lịch sử clipboard bật) + 🎤 (máy có bộ nhận giọng nói, không
     * phải ô mật khẩu). Cả cụm ẩn/hiện cùng [toolsShown] — truyền vào `clipW` của [rightExtraW] / [barRight] với
     * `clipButton = clip || voice`.
     */
    fun rightToolsW(clip: Boolean, voice: Boolean, gear: Boolean = false): Float =
        (if (clip) CLIP_W else 0f) + (if (voice) MIC_W else 0f) + (if (gear) GEAR_W else 0f)
    /** Ô ⚙️ trên dải (#239 — bảng ☰ đang mở / dải chỉ có nút), dp: trái ô 🎤. */
    const val GEAR_W = 40f
    /** Ô nút 😊 sát mép phải / ô nhân vật ("Nút emoji" = Thanh trên), dp. */
    const val EMOJI_W = 40f
    /** Icon thanh công cụ (☰ mẫu câu, con trỏ, 😊, 📋), dp. */
    const val ICON_OPEN = 22f
    /** Icon khi thu gọn (hàng nổi 14 dp). */
    const val ICON_COLLAPSED = 14f
    /** Cỡ chữ gợi ý (sp) — bàn phím Android gốc ~16–17; giữa đậm vừa. */
    const val WORD_SP = 17f

    /** Cỡ icon nội suy theo độ mở [o] (0 thu gọn … 1 mở); [delta] = bớt so với [ICON_OPEN]. */
    fun iconDp(o: Float, delta: Float = 0f): Float =
        ICON_COLLAPSED + (ICON_OPEN - delta - ICON_COLLAPSED) * o.coerceIn(0f, 1f)

    /**
     * #113 kiểu bàn phím Android gốc: đang có nội dung gợi ý (chữ, emoji, chip số/email, thẻ Dán, pill hoàn
     * tác) ⇒ ẩn icon con trỏ + 📋 để 3 slot rộng hơn; ☰ giữ nguyên. Bảng sửa / lịch sử
     * clipboard đang mở ⇒ vẫn hiện icon tương ứng để đóng được. Chỉ đổi khi nội dung rỗng↔có.
     */
    fun toolsShown(hasContent: Boolean, editOpen: Boolean, clipOpen: Boolean, menuOpen: Boolean = false): Boolean =
        !hasContent || editOpen || clipOpen || menuOpen

    /**
     * #239: bảng ☰ đang mở mà dải đang vẽ ([hosted] — IME: dải có nội dung, không TalkBack) ⇒ dải CHỈ còn công cụ,
     * không chữ gợi ý / thẻ Dán (cùng ý với dải của bảng sửa văn bản): ☰ (sáng), con trỏ, ⚙️, 🎤, 📋, 😊 chia đều
     * ([evenCells]; nhân vật / ⌄ ở chỗ thường bên phải). Bảng ☰ bỏ hàng nút nhanh [Clipboard | Giọng nói | ⚙️] — danh sách mẫu
     * câu lấy chỗ đó, bàn phím không đổi chiều cao. Không có dải ⇒ false ⇒ bảng giữ hàng nút nhanh như cũ.
     */
    fun menuBar(templatesPlane: Boolean, hosted: Boolean): Boolean = templatesPlane && hosted

    /**
     * ⚙️ trên dải: lúc bảng ☰ mở ([menuBar]) khi bảng có ⚙️ ([templatesEnabled] — TemplatesMenu.Pane.gear: quản lý
     * mẫu câu, đúng việc của ⚙️ đầu bảng trước đây); dải chỉ có nút ([even]) thì luôn có (mở cài đặt).
     */
    fun gearShown(menuBar: Boolean, templatesEnabled: Boolean, even: Boolean): Boolean = even || (menuBar && templatesEnabled)

    /** Pill đè dải (trạng thái / xem trước vuốt ⌫ / Khôi phục) cần ít nhất chừng này (dp) mới vẽ khi chỉ còn khe giữa các nút. */
    const val MIN_PILL_SPAN = 72f

    /**
     * Dải chia đều (#239): pill đè dải thay các ô công cụ, ☰ ở lại bên trái ⇒ khe còn lại [left]…[right] lệch phải
     * nửa ô và pill căn giữa khe đó trông lệch (báo ở 2.0.7). Trả lề MỖI BÊN để pill nằm giữa CẢ dải
     * ([width]): bên rộng hơn trong hai phía đã có nút. Khe đối xứng hẹp hơn [minSpan] ⇒ -1: caller dùng nguyên
     * khe lệch (đọc được chữ quan trọng hơn cân giữa). Cùng đơn vị với [width].
     */
    fun centeredPillMargin(width: Float, left: Float, right: Float, minSpan: Float): Float {
        val m = maxOf(left, width - right)
        return if (width - 2 * m >= minSpan) m else -1f
    }

    // --- #239: dải chỉ có nút ("Thanh gợi ý" tắt + "Giữ thanh công cụ", StripMode.BUTTONS) chia đều bề ngang ---
    const val EVEN_MENU = 0
    const val EVEN_EDIT = 1
    /** Ô đầu của [actions] lệnh clipboard liền nhau (bảng sửa văn bản mở — thay ⚙️ 🎤 📋). */
    const val EVEN_ACTIONS = 2
    const val EVEN_GEAR = 3
    const val EVEN_MIC = 4
    const val EVEN_CLIP = 5
    const val EVEN_EMOJI = 6
    const val EVEN_DISMISS = 7
    /** 🗑 xoá sạch ô — chỉ lúc bảng ☰ mở trên dải (bảng bỏ hàng phím đáy, nơi 🗑 vốn nằm); đứng sau con trỏ. */
    const val EVEN_CLEAR = 8
    const val EVEN_COUNT = 9
    /** Nút không có mặt. */
    const val NO_CELL = -1f

    /**
     * Dải chỉ có nút: MỌI nút đang hiện chia đều bề ngang, theo thứ tự trái → phải ☰, con trỏ, (lệnh clipboard của
     * bảng sửa), 🗑 ([clear] — chỉ lúc bảng ☰ mở), ⚙️, 🎤, 📋, 😊 / Dịch, ⌄ — trước đây hai nút dồn mép trái, hai nút dồn mép phải, giữa trống. Ô nhân
     * vật ([buddy], bề ngang cố định — hình, không phải nút) giữ góc phải; các nút chia đều phần còn lại nên không ô
     * nào đè ô nào. Mép trái ô của nút id ghi vào [left] ([NO_CELL] = không có); trả bề ngang một ô (cùng đơn vị với
     * [width]). Con trỏ luôn có; [actions] lệnh chiếm [actions] ô liền nhau bắt đầu ở `left[EVEN_ACTIONS]`.
     */
    fun evenCells(width: Float, buddy: Float, menu: Boolean, gear: Boolean, mic: Boolean, clip: Boolean, actions: Int,
                  emoji: Boolean, dismiss: Boolean, left: FloatArray, clear: Boolean = false): Float {
        val n = (if (menu) 1 else 0) + 1 + actions + (if (clear) 1 else 0) + (if (gear) 1 else 0) + (if (mic) 1 else 0) +
            (if (clip) 1 else 0) + (if (emoji) 1 else 0) + (if (dismiss) 1 else 0)
        val cell = maxOf(0f, width - buddy) / n
        var i = 0      // không closure: gọi trong onDraw của dải chỉ có nút
        if (menu) { left[EVEN_MENU] = i * cell; i++ } else left[EVEN_MENU] = NO_CELL
        left[EVEN_EDIT] = i * cell; i++
        if (actions > 0) { left[EVEN_ACTIONS] = i * cell; i += actions } else left[EVEN_ACTIONS] = NO_CELL
        if (clear) { left[EVEN_CLEAR] = i * cell; i++ } else left[EVEN_CLEAR] = NO_CELL
        if (gear) { left[EVEN_GEAR] = i * cell; i++ } else left[EVEN_GEAR] = NO_CELL
        if (mic) { left[EVEN_MIC] = i * cell; i++ } else left[EVEN_MIC] = NO_CELL
        if (clip) { left[EVEN_CLIP] = i * cell; i++ } else left[EVEN_CLIP] = NO_CELL
        if (emoji) { left[EVEN_EMOJI] = i * cell; i++ } else left[EVEN_EMOJI] = NO_CELL
        if (dismiss) { left[EVEN_DISMISS] = i * cell; i++ } else left[EVEN_DISMISS] = NO_CELL
        return cell
    }

    /**
     * Nút dưới hoành độ [x] trong dải chia đều ([left] / [cell] từ [evenCells]); -1 = ngoài mọi ô (ô nhân vật, ngoài
     * dải). Trong các ô lệnh clipboard trả [EVEN_ACTIONS] — ô thứ mấy: `((x - left[EVEN_ACTIONS]) / cell)`.
     */
    fun evenHit(x: Float, cell: Float, actions: Int, left: FloatArray): Int {
        if (cell <= 0f || x < 0f) return -1
        for (id in 0 until EVEN_COUNT) {
            val l = left[id]
            if (l == NO_CELL) continue
            if (x >= l && x < l + cell * (if (id == EVEN_ACTIONS) actions else 1)) return id
        }
        return -1
    }

    /**
     * #190: pill đè bar (trạng thái, xem trước vuốt ⌫, "↩︎ Khôi phục") cũng là nội dung ⇒ icon con trỏ / 🎤 / 📋
     * nhường chỗ; không thì pill chỉ còn phần giữa hai cụm icon và chữ bị cắt thành "↩︎ K…".
     */
    fun overlayShown(status: Boolean, swipePreview: Boolean, restore: Boolean): Boolean = status || swipePreview || restore

    /** Lề mỗi bên của pill căn giữa (dp): zone ☰ + phần lớn hơn giữa ô icon con trỏ (trái) và cụm nút phải. */
    fun pillSideW(zoneW: Float, toolW: Float, toolsShown: Boolean, rightExtra: Float): Float =
        zoneW + maxOf(if (toolsShown) toolW else 0f, rightExtra)

    /**
     * Bar có nội dung đẩy icon đi: chữ/emoji, chip số/email/Dán, thẻ Dán, pill hoàn tác.
     * [idle] (ô trống, chưa có từ trước — SuggestionSet.idle): chữ đệm phổ biến KHÔNG tính.
     */
    fun hasContent(l: BarLayout, idle: Boolean = false): Boolean = when (l) {
        is BarLayout.Slots -> !idle && (l.emojis.isNotEmpty() || l.slots.any { it != null })
        is BarLayout.Chips -> l.chips.isNotEmpty()
        is BarLayout.Pill, BarLayout.PasteCard -> true
    }

    /** Mép trái vùng slot (dp): zone ☰ + ô icon con trỏ khi [toolsShown]. */
    fun barLeft(zoneW: Float, toolW: Float, toolsShown: Boolean): Float =
        zoneW + if (toolsShown) toolW else 0f

    /**
     * Bề ngang các nút giữa slot và mép phải (dp): nhân vật + 😊 ([emojiButton], LUÔN — cả khi có gợi ý, để emoji
     * không mất lối vào) + 📋 (chỉ khi có nút và [toolsShown]).
     */
    fun rightExtraW(clipW: Float, clipButton: Boolean, toolsShown: Boolean, emojiButton: Boolean = false, buddy: Float = 0f,
                    dismiss: Float = 0f): Float =
        dismiss + buddy + (if (emojiButton) EMOJI_W else 0f) + (if (clipButton && toolsShown) clipW else 0f)

    /**
     * "Nút ẩn bàn phím" (Keys.KEYBOARD_DISMISS_BUTTON, mặc định TẮT): ⌄ sát MÉP PHẢI dải gợi ý, chạm = ẩn bàn phím
     * (requestHideSelf). Hiện khi: công tắc bật + dải đang giữ chỗ ([reserved] — kể cả ô mật khẩu/OTP, dải trống) +
     * không ở bàn emoji (hàng ô tìm chiếm dải). Tắt "Thanh gợi ý" ⇒ dải cao 0 ⇒ KHÔNG có ⌄ (không thêm chiều cao chỉ
     * để chứa nó; tablet vẫn còn phím ẩn ở hàng đáy). = iOS KeyboardDismissButton.shown.
     */
    fun dismissShown(enabled: Boolean, reserved: Boolean, emojiPlane: Boolean): Boolean =
        enabled && reserved && !emojiPlane

    /**
     * Bàn emoji (lưới, không phải ô tìm), #238: dải gợi ý đang giữ chỗ LÀ hàng ô tìm của bảng emoji — "🔍 Tìm
     * emoji" (chạm = plane tìm, ô tìm ở nguyên chỗ) + 📋 dán ở mép phải; bảng emoji bên dưới bỏ hàng ô tìm riêng,
     * lưới lấy chỗ đó (bàn phím không đổi chiều cao). Trước đây dải chỉ có ← và 📋 ⇒ bảng emoji mất hẳn một hàng;
     * về bàn chữ đã có phím ABC ở hàng category. Tắt "Thanh gợi ý" (không có dải) / dải không gắn ô tìm
     * ([searchAttached] — KeyboardView.searchStrip) ⇒ bảng emoji tự vẽ ô tìm như cũ.
     */
    fun emojiSearchRow(emojiGrid: Boolean, reserved: Boolean, searchAttached: Boolean = true): Boolean =
        emojiGrid && reserved && searchAttached

    const val EMOJI_ROW_SEARCH = 1
    const val EMOJI_ROW_PASTE = 2
    /** Đích dưới ngón tay (dp) ở hàng ô tìm của bàn emoji: ô mép phải rộng [KeyLayout.STRIP_ZONE_W] = 📋, còn lại = ô tìm. */
    fun emojiRowTarget(xDp: Float, widthDp: Float): Int =
        if (xDp >= widthDp - KeyLayout.STRIP_ZONE_W) EMOJI_ROW_PASTE else EMOJI_ROW_SEARCH

    /** Bề ngang ô ⌄ (dp): = ô ☰ trái (như nút thu gọn cũ); 0 khi không hiện ⇒ mọi khung y như chưa có nút. */
    fun dismissW(shown: Boolean): Float = if (shown) KeyLayout.STRIP_ZONE_W else 0f

    /** Ô "Bạn đồng hành" (dp) sát MÉP PHẢI — 😊 / 📋 dời sang trái đúng bấy nhiêu. = iOS KeyboardView.buddyZoneWidth. */
    const val BUDDY_W = 34f

    /** Mép trái ô nhân vật (dp) khi bar mở: ô sát mép phải, hoặc sát trái ô ⌄ ẩn bàn phím ([dismiss] = [dismissW]). */
    fun buddyLeft(width: Float, dismiss: Float = 0f): Float = width - dismiss - BUDDY_W

    /** Phần nhân vật tràn xuống hàng phím đầu (theo tỉ lệ strip) — = iOS KeyboardView.buddyOverlapRatio. Chỉ là
     *  hình (BuddyView không nhận chạm) nên phím bên dưới vẫn bấm bình thường. */
    const val BUDDY_OVERLAP = 0.65f

    /** Chiều cao ô nhân vật (px) cho strip cao [strip] px: strip + phần tràn. */
    fun buddyHeight(strip: Int): Int = Math.round(strip * (1 + BUDDY_OVERLAP))

    /** Bề ngang khung VẼ nhân vật (px): vuông theo [buddyHeight] (dáng ngủ nằm ngang không bị cắt), tối thiểu ô
     *  chừa [zone]; canh giữa ô chừa nhưng kẹp trong mép phải, được đè lên 📋 / phím (lớp trên cùng). = iOS KeyboardView.buddyFrame. */
    fun buddyDrawWidth(strip: Int, zone: Int): Int = maxOf(zone, buddyHeight(strip))

    /** Mép phải vùng slot (dp): từ mép phải trừ ô ⌄ ([dismiss]), nhân vật, 😊 ([emojiButton]) và 📋 (chỉ khi có nút và [toolsShown]). */
    fun barRight(width: Float, clipW: Float, clipButton: Boolean, toolsShown: Boolean,
                 emojiButton: Boolean = false, buddy: Float = 0f, dismiss: Float = 0f): Float =
        width - rightExtraW(clipW, clipButton, toolsShown, emojiButton, buddy, dismiss)

    /** Chữ gợi ý dài co tối đa tới mức này (như iOS); vẫn không vừa mới cắt giữa. */
    const val MIN_WORD_SCALE = 0.7f

    /** Hệ số cỡ chữ để chữ rộng [textW] vừa ô rộng [maxW]: 1 = vừa sẵn, không dưới [MIN_WORD_SCALE]. */
    fun fitScale(textW: Float, maxW: Float): Float =
        if (textW <= maxW || textW <= 0f) 1f else (maxW / textW).coerceIn(MIN_WORD_SCALE, 1f)

    /**
     * Hệ số co để chữ THỰC SỰ vừa [maxW]; [measure] đo bề rộng chữ ở hệ số cho trước. Bề rộng chữ
     * không co đúng tỉ lệ theo cỡ ⇒ co theo tỉ lệ rồi ĐO LẠI, còn lố thì co thêm (trước đây chữ co
     * vừa khít vẫn bị cắt "…"). Hết mức trả [MIN_WORD_SCALE] — người gọi đo lại để biết có phải cắt.
     */
    inline fun fitScale(maxW: Float, measure: (Float) -> Float): Float {
        var k = fitScale(measure(1f), maxW)
        if (k >= 1f) return 1f
        repeat(FIT_TRIES) {
            if (k <= MIN_WORD_SCALE) return MIN_WORD_SCALE
            val w = measure(k)
            if (w <= maxW) return k
            k = (k * maxW / w * FIT_SLACK).coerceAtLeast(MIN_WORD_SCALE)
        }
        return k
    }
    const val FIT_TRIES = 3
    const val FIT_SLACK = 0.99f

    /** Mép trái/phải slot i (0..2) trong [barL, barR] → ghi vào [l]/[r]. */
    fun thirds(barL: Float, barR: Float, l: FloatArray, r: FloatArray) = cells(barL, barR, 3, l, r)

    /**
     * [n] ô bằng nhau ("Số từ gợi ý" — SuggestionCount.fit) trong [barL, barR] → mép trái/phải ô
     * i (0 until n) ghi vào [l]/[r]; ô cuối chạm đúng [barR].
     */
    fun cells(barL: Float, barR: Float, n: Int, l: FloatArray, r: FloatArray) {
        val w = (barR - barL) / n
        for (i in 0 until n) { l[i] = barL + i * w; r[i] = if (i == n - 1) barR else l[i] + w }
    }
}
