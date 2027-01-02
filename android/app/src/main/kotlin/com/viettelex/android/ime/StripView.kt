package com.viettelex.android.ime

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.text.TextPaint
import android.text.TextUtils
import android.view.MotionEvent
import android.view.View
import com.viettelex.android.R
import com.viettelex.keyboard.BarChip
import com.viettelex.keyboard.BarLayout
import com.viettelex.keyboard.PressGuard
import com.viettelex.keyboard.SlotTapLatch
import com.viettelex.keyboard.SuggestionBarHeight
import com.viettelex.keyboard.SuggestionCount
import com.viettelex.keyboard.SuggestionSet
import com.viettelex.keyboard.SuggestionSlots
import com.viettelex.keyboard.TouchLog
import kotlin.math.abs
import kotlin.math.hypot
import com.viettelex.keyboard.tr

/**
 * Strip gợi ý (spec §6.6, §7.1): [☰ 52][ "nguyên văn" | từ 1 | từ 2 / ≤3 emoji ][😊][📋][nhân vật]([⌄ 52])
 * sát mép phải — nút ⌄ thu gọn đã bỏ (10/2026, nhường chỗ cho gợi ý); ⌄ ẨN BÀN PHÍM (11/2026) chỉ khi bật
 * "Nút ẩn bàn phím" (mặc định tắt ⇒ bố cục y như trước, [StripGeometry.dismissShown]); thẻ Dán kiểu iOS 27.
 * #239: bảng ☰ mở ⇒ dải chỉ còn công cụ, chia đều — [☰][con trỏ][🗑][⚙️][🎤][📋][😊] rồi [nhân vật]([⌄]) ở chỗ
 * thường, không chữ gợi ý ([StripGeometry.menuBar]); "Thanh gợi ý" tắt + "Giữ thanh công cụ" ⇒ mọi nút (thêm ⚙️)
 * chia đều bề ngang ([StripGeometry.evenCells]).
 * View này PHỦ lên mép trên vùng phím 4 dp — chạm không trúng mục tiêu nào trả false
 * để rơi xuống [KeyboardView].
 */
@SuppressLint("ViewConstructor")
class StripView(context: Context, private val theme: ImeTheme, private val feedback: Feedback) : View(context) {

    interface Listener {
        fun onSuggestion(item: String)
        fun onToggleTemplates()
        /** Chạm ô "↩︎ Khôi phục" sau vuốt ⌫ xoá theo từ. */
        fun onRestoreDeleted()
        /** Icon con trỏ: mở/đóng bảng sửa văn bản. */
        fun onToggleEditPanel()
        /** Icon lệnh clipboard trên thanh lúc bảng sửa mở ([EditPanel.STRIP_ACTIONS]). */
        fun onStripEdit(action: EditAction) {}
        /** Giữ lâu icon con trỏ: bật/tắt chế độ một tay (chỉ khi [oneHandAvailable]). */
        fun onToggleOneHand()
        /** Nút 📋 (khi lịch sử clipboard bật): mở/đóng bảng lịch sử. */
        fun onToggleClipboard()
        /** Nút 🎤 (#175, khi máy có bộ nhận giọng nói): chuyển sang gõ giọng nói. */
        fun onVoiceInput() {}
        /** Nút 😊 ("Nút emoji" = Thanh trên): chạm = bảng emoji. */
        fun onEmojiButton() {}
        fun onBuddyTickle() {}
        /**
         * Giữ nút 😊 strip: menu như giữ phím 😊 (đổi bàn phím, giọng nói, một tay…). Toạ độ px của
         * StripView; IME đổi sang toạ độ bàn phím. true = menu đã mở (nhận [onEmojiButtonHoldMove]).
         */
        fun onEmojiButtonHold(anchorCx: Float, anchorTop: Float, anchorBottom: Float, x: Float, y: Float): Boolean = false
        fun onEmojiButtonHoldMove(x: Float, y: Float) {}
        fun onEmojiButtonHoldEnd(cancel: Boolean) {}
        /** Chạm nút Dịch ở ô nút emoji ("Nút emoji" = Dịch, #201). */
        fun onTranslateButton() {}
        /**
         * Giữ nút Dịch: mở hàng ô ngôn ngữ chọn nhanh; true = đã mở (move / nhấc đi qua
         * [onEmojiButtonHoldMove] / [onEmojiButtonHoldEnd] như menu giữ 😊). false ⇒ nhấc vẫn là chạm.
         */
        fun onTranslateButtonHold(anchorCx: Float, anchorTop: Float, anchorBottom: Float, x: Float, y: Float): Boolean = false
        /** ⌄ "Nút ẩn bàn phím" (góc phải dải): ẩn bàn phím — cùng tên KeyboardView.Listener (IME requestHideSelf). */
        fun onDismissKeyboard() {}
        /** Ô "Tìm emoji" trên dải ở bàn emoji (#238): sang plane tìm emoji. */
        fun onEmojiSearch() {}
        /**
         * ⚙️ trên dải (#239). [manageTemplates]: bảng ☰ đang mở và bảng có ⚙️ ⇒ đúng việc của ⚙️ đầu bảng trước đây
         * (mở trang quản lý mẫu câu); false (dải chỉ có nút, bảng đóng / bảng chỉ có công cụ) ⇒ mở cài đặt.
         */
        fun onStripGear(manageTemplates: Boolean) {}
        /**
         * 🗑 trên dải (#239) — chỉ có lúc bảng ☰ mở: xoá sạch ô, đúng việc phím 🗑 ở hàng đáy của bảng (hàng đó đã bỏ
         * khi ☰ trên dải đóng được bảng). Bảng vẫn mở.
         */
        fun onStripClear() {}
    }

    /** Điện thoại (không tablet): giữ lâu icon con trỏ = một tay. */
    var oneHandAvailable = false

    /**
     * Lời mời dán (thẻ Dán / chip clipboard) hiện (true) / rời bar (false) — PasteOfferOnce.
     * Gọi khi ĐỔI, và mỗi lượt show khi đang hiện; lúc gõ chữ (không có lời mời) không gọi.
     */
    var onPasteOffer: ((Boolean) -> Unit)? = null
    private var pasteOfferOn = false
    private fun notePasteOffer(on: Boolean = !editBar && !menuBar && (paste || (0 until chipCount).any { i ->
        slotPayload[i]?.let { it == SuggestionSet.PASTE_TOKEN || it.startsWith(SuggestionSet.CLIP_CHIP_PREFIX) } == true
    })) {
        if (!on && on == pasteOfferOn) return
        pasteOfferOn = on
        onPasteOffer?.invoke(on)
    }

    var listener: Listener? = null

    private val d = theme.density
    var suggestionsEnabled = false; private set
    /** Dải giữ chỗ (công tắc toàn cục — [KeyLayout.stripReserved]); nội dung theo [suggestionsEnabled]. */
    private var reserved = false
    private var plane = Plane.LETTERS
    private var templatesEnabled = true
    /**
     * Công cụ văn bản hiện (Plus + công tắc, không phải ô mật khẩu) — Mẫu câu tắt mà công cụ
     * bật thì ☰ vẫn hiện, mở thẳng công cụ (TemplatesMenu). IME đặt mỗi lần vào ô.
     */
    var toolsEnabled = false
        set(v) { if (field != v) { field = v; invalidate() } }
    private fun burgerShown() =
        TemplatesMenu.leftZone(templatesEnabled, toolsEnabled) != TemplatesMenu.LeftZone.NONE

    /** Dàn lại ô gợi ý + thẻ Dán rồi vẽ lại (bố cục nút vừa đổi). */
    private fun relayout() { lastSet?.let { layoutSlots(it) }; layoutPaste(); invalidate() }

    /**
     * #239 — dải nhận các nút của hàng đầu bảng ☰ (IME đặt mỗi lần vào ô: dải có vẽ, không TalkBack; cùng cờ với
     * [KeyboardView.menuToolsOnStrip]). Bảng ☰ mở ⇒ dải chỉ còn công cụ ([StripGeometry.menuBar]). false ⇒ y như cũ.
     */
    var menuToolsOnStrip = false
        set(v) { if (field != v) { field = v; relayout() } }
    private val menuBar get() = StripGeometry.menuBar(plane == Plane.TEMPLATES, menuToolsOnStrip)
    /** ⚙️ trong cụm nút phải của bố cục thường: chỉ lúc bảng ☰ mở và bảng có ⚙️ (Mẫu câu bật). */
    private fun menuGear() = StripGeometry.gearShown(menuBar, templatesEnabled, even = false)

    /**
     * #239 — "Thanh gợi ý" tắt + "Giữ thanh công cụ" (StripMode.BUTTONS; IME đặt mỗi lần vào ô): dải chỉ có nút ⇒
     * mọi nút chia đều bề ngang, thêm ⚙️ ([StripGeometry.evenCells]); ô nhân vật giữ góc phải, ⌄ là ô cuối bên
     * trái nó. false (bật gợi ý, ô mật khẩu…) ⇒ bố cục thường, không đổi gì.
     */
    var buttonsOnly = false
        set(v) { if (field != v) { field = v; relayout(); onBuddySlot?.invoke(); requestLayout() } }   // root đặt lại ô nhân vật ([dismissPx])
    private fun evenMode() = buttonsOnly && suggestionsEnabled
    /**
     * #239 — bảng ☰ mở trên dải đang bật gợi ý: dải chỉ còn công cụ ([menuBar]) ⇒ cũng chia đều như dải chỉ có nút,
     * thay cho hai cụm dồn hai mép với khoảng trống ở giữa. Khác [evenMode]: ⌄ và ô nhân vật giữ chỗ thường ở mép
     * phải (bảng đóng / mở không làm chúng dời chỗ) — các nút chia đều phần bên trái chúng; ⚙️ chỉ có khi bảng có
     * ⚙️ ([menuGear]).
     */
    private fun evenMenu() = menuBar && !evenMode()
    /** Mép phải (px) của vùng chia đều: cả dải, hoặc mép trái ô ⌄ khi [evenMenu]. */
    private fun evenRight(): Float = if (evenMenu()) width - dismissPx() else width.toFloat()
    private val evenL = FloatArray(StripGeometry.EVEN_COUNT)
    private var evenCell = 0f
    private var evenActions = 0
    /**
     * Dải đang chia đều? Có ⇒ tính lại các ô ([evenL] / [evenCell], px) theo trạng thái lúc gọi — gọi đầu mỗi lượt
     * vẽ / dò chạm (vài phép cộng; dải chỉ có nút không vẽ lại theo từng phím). Bố cục thường ⇒ false, không tính gì.
     */
    private fun even(): Boolean {
        if (!barVisible) return false
        val menu = evenMenu()
        if (!menu && !evenMode()) return false
        val edit = editBar
        evenActions = if (edit) EditPanel.STRIP_ACTIONS.size else 0
        evenCell = StripGeometry.evenCells(evenRight(), theme.dp(buddyDp), burgerShown(), gear = if (menu) menuGear() else !edit,
            mic = voiceFx, clip = clipFx, actions = evenActions, emoji = emojiButton, dismiss = !menu && dismissShown(), left = evenL,
            clear = menuBar)          // bảng ☰ mở trên dải: bảng không còn hàng phím đáy ⇒ 🗑 của hàng đó lên đây
        return true
    }
    /**
     * Công cụ của dải chia đều (con trỏ, ⚙️, 🎤, 📋) có vẽ / chạm được không: như [tools], trừ lúc bảng ☰ mở mà có
     * dòng báo ngắn ([statusText] — "Đã lưu mẫu câu" sau ô "+" của bảng — hoặc xem trước vuốt ⌫): bảng mở thì công
     * cụ luôn hiện nên dòng báo không có chỗ ⇒ nhường các ô công cụ cho nó trong lúc báo (vài giây, rồi hiện lại);
     * ☰ ở lại để đóng bảng. Pill "Khôi phục" (ở lâu, chạm được) KHÔNG đẩy công cụ của bảng đi — đóng bảng mới hiện.
     */
    private fun evenTools() = tools() && !(plane == Plane.TEMPLATES && (statusText != null || swipePreview != null))
    private fun evenHas(id: Int) = evenL[id] != StripGeometry.NO_CELL
    private fun evenCx(id: Int) = evenL[id] + evenCell / 2

    // --- nội dung bar ---
    // Pool cố định SuggestionCount.MAX ô; đang dùng [slotCount] ô ("Số từ gợi ý" — [slotSetting]).
    private val slotText = arrayOfNulls<String>(SuggestionCount.MAX)      // đã ellipsize
    private val slotPayload = arrayOfNulls<String>(SuggestionCount.MAX)
    /** Hệ số co chữ của ô (StripGeometry.fitScale): từ dài co lại trước, hết mức mới cắt giữa (#178). */
    private val slotScale = FloatArray(SuggestionCount.MAX) { 1f }
    private val slotL = FloatArray(SuggestionCount.MAX); private val slotR = FloatArray(SuggestionCount.MAX)
    /** "Số từ gợi ý" (0 = Tự động). */
    private var slotSetting = SuggestionCount.AUTO
    /** Số ô đang dùng = [SuggestionCount.fit] theo bề rộng bar (ô < 44 dp ⇒ bớt ô). */
    private var slotCount = SuggestionCount.AUTO_SLOTS
    /** Ô tô đậm (bàn phím Android gốc: gợi ý chính) — [SuggestionSlots.primaryIndex]. */
    private var primary = 1
    /**
     * Ô tô nền (ONBOARDING-SPEC §8: bản tự sửa dấu cách sẽ áp) — -1 = không. Vẽ cùng nền/chữ chip
     * của theme ([ImeTheme.chip] / [ImeTheme.chipInk]) ⇒ theo sáng/tối và theme tự tạo.
     */
    private var highlight = -1
    private val emojiText = arrayOfNulls<String>(3)
    private val emojiL = FloatArray(3); private val emojiR = FloatArray(3)
    private var emojiCount = 0
    private var paste = false
    /** Slot đang là chip tách số (vẽ nền pill, chia đều bar theo [chipCount]). */
    private var chipCount = 0
    /** Nút 📋 lịch sử clipboard (sát phải bar, bar co lại). */
    private var clipButton = false
    private var clipOpen = false
    /** Nút 🎤 gõ giọng nói (#175) — trái ô 📋, ẩn/hiện cùng 📋 ([tools]). IME đặt theo VoiceInput.available. */
    private var voiceButton = false
    fun setVoiceButton(on: Boolean) {
        if (on == voiceButton) return
        voiceButton = on
        lastSet?.let { layoutSlots(it) }
        layoutPaste()
        invalidate()
    }
    /** Cụm công cụ mép phải (📋 + 🎤): có nút nào không / bề ngang dp. */
    private fun rightTools() = clipFx || voiceFx || menuGear()
    private fun rightToolsW() = StripGeometry.rightToolsW(clipFx, voiceFx, menuGear())
    /**
     * Bảng sửa văn bản mở: phần giữa thanh là bốn icon lệnh clipboard ([EditPanel.STRIP_ACTIONS])
     * thay gợi ý / thẻ Dán; 📋 và 🎤 nhường chỗ cho chúng (đóng bảng là hiện lại).
     */
    private val editBar get() = plane == Plane.EDIT
    private val clipFx get() = clipButton && !editBar
    private val voiceFx get() = voiceButton && !editBar
    /** Ô đang có vùng chọn (IME báo) — icon Sao chép / Cắt sáng lên. */
    var editHasSelection = false
        set(v) { if (field != v) { field = v; if (editBar) invalidate() } }
    private fun editSpanL() = if (even()) evenL[StripGeometry.EVEN_ACTIONS] else theme.dp(KeyLayout.STRIP_ZONE_W + STRIP_TOOL_W)
    private fun editSpanR() = if (even()) evenL[StripGeometry.EVEN_ACTIONS] + evenCell * evenActions else width - extraW()
    /** Nút 😊 sát mép phải ("Nút emoji" = Thanh trên) — luôn hiện (cả khi có gợi ý), StripGeometry.EMOJI_W. */
    var emojiButton = false; private set
    /** Ô nút emoji vẽ nút Dịch thay 😊 ("Nút emoji" = Dịch, #201) — cùng bề ngang, chỉ khác icon + lệnh. */
    var translateButton = false; private set
    /** "Vuốt xuống để ẩn bàn phím" (mặc định TẮT; #193): vuốt xuống bắt đầu từ dải = ẩn bàn phím. Tắt ⇒ chạm y như cũ. */
    var swipeDownDismiss = false
    /** Công tắc "Nút ẩn bàn phím" (mặc định TẮT) — ⌄ hiện thật theo [dismissShown]. */
    var dismissButton = false; private set
    /** ⌄ ẩn bàn phím đang hiện (bật + dải giữ chỗ + không ở bàn emoji). Hiện cả khi dải TRỐNG (ô mật khẩu). */
    private fun dismissShown(): Boolean =
        StripGeometry.dismissShown(dismissButton, reserved, plane == Plane.EMOJI || plane == Plane.EMOJI_SEARCH)
    /**
     * Bề ngang ô ⌄ SÁT MÉP PHẢI (px); 0 khi không hiện ⇒ mọi khung bên phải y như chưa có nút. Root dùng đặt ô nhân
     * vật. Dải chỉ có nút chia đều (#239): ⌄ là một ô trong hàng nút, ô nhân vật giữ góc phải ⇒ 0.
     */
    fun dismissPx(): Float = if (evenMode()) 0f else theme.dp(StripGeometry.dismissW(dismissShown()))
    private var lastSig = ""
    private var lastSet: SuggestionSet? = null
    /** Bộ gợi ý đang hiện (Đập chuột đọc ứng viên lúc thả chuột — không mỗi phím). */
    val shownSet: SuggestionSet? get() = lastSet
    /** Bar đang có nội dung gợi ý (chữ/emoji/chip/thẻ Dán/pill) ⇒ ẩn icon con trỏ + 📋 (#113). */
    private var hasContent = false

    /** Icon con trỏ + 📋 có hiện không — chỉ đổi khi nội dung rỗng↔có (StripGeometry.toolsShown). */
    private fun tools(): Boolean = StripGeometry.toolsShown(
        hasContent || overlayOn(), plane == Plane.EDIT, clipOpen, menuBar)
    private fun overlayOn() = StripGeometry.overlayShown(statusText != null, swipePreview != null, restoreOffer)

    /** Đổi pill đè bar ([change]) — icon con trỏ/🎤/📋 ẩn↔hiện theo thì dàn lại ô (#190). */
    private inline fun overlayChange(change: () -> Unit) {
        val before = tools()
        change()
        if (tools() != before) { lastSet?.let { layoutSlots(it) }; layoutPaste() }
        invalidate()
    }

    /** Chữ ô gợi ý ("Màu chữ gợi ý", mặc định Xám) — giải lúc configure, không mỗi lần vẽ. */
    private var wordInk = theme.suggestionInk(com.viettelex.keyboard.SuggestionInk.DEFAULT)
    private val wordPaint = TextPaint(theme.text(StripGeometry.WORD_SP, color = theme.barInk))
    private var wordOff = theme.centerOffset(wordPaint)
    /** Bàn phím Android gốc nhấn mạnh gợi ý giữa (medium). */
    private val wordCenterPaint = TextPaint(theme.text(StripGeometry.WORD_SP, color = theme.barInk, medium = true))
    private var wordCenterOff = theme.centerOffset(wordCenterPaint)
    init {
        // Phông điểm ảnh (theme Pixel 8-bit) cả trên ô gợi ý — iOS refreshBarFonts y hệt. Theme khác: null, không đổi gì.
        theme.stripTypeface?.let { tf ->
            wordPaint.typeface = tf; wordCenterPaint.typeface = tf
            wordOff = theme.centerOffset(wordPaint); wordCenterOff = theme.centerOffset(wordCenterPaint)
        }
    }
    /** Strip MỞ (dp) theo "Chiều cao thanh gợi ý" ([SuggestionBarHeight]; mặc định Vừa = [KeyLayout.OPEN_STRIP]). */
    var openStripDp = KeyLayout.OPEN_STRIP; private set
    /** Tâm dọc nội dung bar khi mở (dp). */
    private fun barCyDp() = KeyLayout.barCy(openStripDp)
    private val emojiPaint = theme.text(22f)
    private val emojiOff = theme.centerOffset(emojiPaint)
    private val iconPaint = Paint(Paint.ANTI_ALIAS_FLAG)
    private val pasteTitle = theme.text(15f, color = theme.barInk, medium = true, align = Paint.Align.LEFT)
    private val pasteSub = theme.text(13f, color = theme.withAlpha(theme.barInk, 0.7f), align = Paint.Align.LEFT)
    private val pasteTitleText = tr("Dán")
    private val pasteSubText = tr("Nội dung vừa copy")
    private val pasteSubImageText = tr("Ảnh vừa copy")
    /** Thẻ Dán đang mời dán ẢNH (#193): icon ảnh + "Ảnh vừa copy", chạm gửi PASTE_IMAGE_TOKEN. */
    private var pasteImage = false
    private val pasteSubCur get() = if (pasteImage) pasteSubImageText else pasteSubText
    private var pasteIconCx = 0f; private var pasteTextX = 0f; private var pasteSubX = 0f
    private var pasteL = 0f; private var pasteR = 0f; private var pasteT = 0f; private var pasteB = 0f
    private var pasteShowSub = true
    private val chipPaint = theme.fill(theme.chip)
    /**
     * Độ mờ chip (hoạt ảnh / nhấn, 0…255) NHÂN vào alpha gốc của chip — không `chipPaint.alpha = …`: chip bán
     * trong (Kính tối = trắng 30%, độ trong suốt phím) sẽ thành trắng đặc, chữ trắng biến mất (bug 19/10/2026).
     */
    private fun setChipOpacity(a: Int) { chipPaint.color = theme.chipFill(a / 255f) }
    private val pressPaint = theme.fill(theme.withAlpha(theme.barInk, 0.10f))
    private var pressed = T_NONE
    private var pressedIndex = 0
    private var pasteTitleBase = 0f; private var pasteSubBase = 0f; private var pasteIconCy = 0f

    // --- vuốt ⌫: xem trước đoạn sẽ xoá / ô Khôi phục (đè nội dung bar tới khi gỡ) ---
    private var swipePreview: String? = null
    /** Dòng trạng thái không chạm được (vd "Đang dịch…", nhắc tải gói dịch); null = gỡ. */
    private var statusText: String? = null
    private var restoreOffer = false
    /** Hoàn tác thêm dấu (SuggestionSlots tầng 1) — vẽ cùng kiểu pill ô Khôi phục. */
    private var actionPill: BarChip? = null
    private val restoreDefault = "↩\uFE0E " + tr("Khôi phục")
    private var restoreText = restoreDefault
    private val chipText = TextPaint(theme.text(15f, color = theme.barInk, medium = true))
    private val chipTextOff = theme.centerOffset(chipText)

    // --- touch ---
    private var target = T_NONE
    private var targetIndex = 0
    private var downX = 0f; private var downY = 0f

    // --- các nút trên dải (📋, ☰, con trỏ, 🎤, 😊 / Dịch, ⌄, nhân vật): chỉ nhận cú bấm có chủ đích ([PressGuard]) ---
    // Các nút nằm sát hàng phím trên cùng: ngón đang gõ quệt vào là mở bảng / ẩn bàn phím. Ô gợi ý KHÔNG lọc
    // (bấm gợi ý ngay sau khi gõ là việc bình thường), hàng ô tìm ở bàn emoji (ô tìm, dán) cũng không.
    /** Bàn phím (IME gắn): "đang gõ?" + vùng tiếp xúc quen. null (test dựng dải lẻ) ⇒ coi như chưa gõ phím nào. */
    var keyboard: KeyboardView? = null
    /** TalkBack (chạm khám phá) đang bật — IME đặt: không lọc chạm nào. */
    var assistiveTouch = false
    private var pressDownT = 0L
    private var pressTravel = 0f
    private var pressSize = 0.0
    private var pressSince: Long? = null
    private var pressSource = PressGuard.Source.FINGER
    private val noContact = PressGuard.Contact()

    /** Tên đích trong log Debug mode; null = đích không lọc (ô gợi ý, thẻ Dán, ô tìm / dán ở bàn emoji…). */
    private fun guardName(t: Int): String? = when (t) {
        T_CLIP -> "clip"
        T_BURGER -> "menu"
        T_EDIT -> "edit"
        T_MIC -> "mic"
        T_GEAR -> "gear"
        T_CLEAR -> "clear"
        T_EMOJI_BTN -> if (translateButton) "translate" else "emoji"
        T_DISMISS -> "dismiss"
        T_BUDDY -> "buddy"
        else -> null
    }
    /** Nút đang là LỐI RA của thứ đang mở (bấm là đóng bảng) ⇒ không lọc — đóng phải luôn dễ. */
    private fun guardExit(t: Int): Boolean = when (t) {
        T_CLIP -> clipOpen
        T_BURGER -> plane == Plane.TEMPLATES
        T_EDIT -> plane == Plane.EDIT
        else -> false
    }
    /** Cú bấm đang diễn ra có bị lọc không (ngón tay, nút không phải lối ra) — lọc thì không sáng nút lúc đè. */
    private fun guardFilters(t: Int): Boolean = pressSource == PressGuard.Source.FINGER && !guardExit(t)

    private fun pressContact(e: MotionEvent): Double {
        val major = e.touchMajor
        return (if (major > 0f) major else e.size).toDouble()
    }
    private fun pressLastKey(): Long? = keyboard?.lastKeyT?.takeIf { it != KeyboardView.NEVER_KEY }
    /** Mép trái ô 📋 (px) — cùng công thức [findTarget] / [drawExtras]. */
    private fun clipLeftPx(): Float = if (even()) evenL[StripGeometry.EVEN_CLIP] else
        width - dismissPx() - theme.dp(buddyDp) - (if (emojiButton) theme.dp(StripGeometry.EMOJI_W) else 0f) - theme.dp(CLIP_W)
    /** Bề ngang ô 📋 (px): [CLIP_W], hoặc một ô của dải chia đều. */
    private fun clipWPx(): Float = if (even()) evenCell else theme.dp(CLIP_W)
    /** Mép dưới vùng chạm nút 📋 khi bảng đóng (dp): đáy icon + [PressGuard.KEY_SIDE_MARGIN], không tới mép dưới dải. */
    internal fun clipBottomDp(): Float =
        PressGuard.clipboardBottom(openStripDp, barCyDp(), StripGeometry.iconDp(1f, delta = 1f) / 2)
    /** Test: ô nút 📋 (px, toạ độ view) với `bottom` = mép dưới vùng chạm khi bảng đóng; null = nút không hiện. */
    @androidx.annotation.VisibleForTesting
    internal fun clipZoneForTest(): android.graphics.RectF? {
        if (!barVisible || !clipFx || !tools()) return null
        val l = clipLeftPx()
        return android.graphics.RectF(l, 0f, l + clipWPx(), theme.dp(clipBottomDp()))
    }
    /**
     * Test: tâm nút được lọc (px, toạ độ view) theo tên trong log ("menu", "edit", "gear", "mic", "clip", "emoji",
     * "translate", "dismiss", "buddy"); null = nút không hiện ở đó.
     */
    @androidx.annotation.VisibleForTesting
    internal fun buttonCenterForTest(name: String): android.graphics.PointF? {
        val cy = theme.dp(barCyDp())
        val x = if (even()) {
            val id = when (name) {
                "menu" -> StripGeometry.EVEN_MENU
                "edit" -> StripGeometry.EVEN_EDIT
                "gear" -> StripGeometry.EVEN_GEAR
                "clear" -> StripGeometry.EVEN_CLEAR
                "mic" -> StripGeometry.EVEN_MIC
                "clip" -> StripGeometry.EVEN_CLIP
                "emoji", "translate" -> StripGeometry.EVEN_EMOJI
                "dismiss" -> if (evenMenu()) -2 else StripGeometry.EVEN_DISMISS
                "buddy" -> -1
                else -> return null
            }
            when {
                id == -2 -> width - dismissPx() / 2
                id < 0 -> evenRight() - theme.dp(buddyDp) / 2
                evenHas(id) -> evenCx(id)
                else -> return null
            }
        } else {
            val right = width - dismissPx() - theme.dp(buddyDp)
            val em = if (emojiButton) theme.dp(StripGeometry.EMOJI_W) else 0f
            val cw = if (clipFx && tools()) theme.dp(CLIP_W) else 0f
            val mw = if (voiceFx && tools()) theme.dp(StripGeometry.MIC_W) else 0f
            when (name) {
                "menu" -> theme.dp(KeyLayout.STRIP_ZONE_W) / 2
                "edit" -> theme.dp(KeyLayout.STRIP_ZONE_W + STRIP_TOOL_W / 2)
                "gear" -> right - em - cw - mw - theme.dp(StripGeometry.GEAR_W) / 2
                "mic" -> right - em - cw - theme.dp(StripGeometry.MIC_W) / 2
                "clip" -> right - em - theme.dp(CLIP_W) / 2
                "emoji", "translate" -> emojiButtonCx()
                "dismiss" -> width - dismissPx() / 2
                "buddy" -> width - dismissPx() - theme.dp(buddyDp) / 2
                else -> return null
            }
        }
        return if (guardName(findTarget(x, cy)) == name) android.graphics.PointF(x, cy) else null
    }
    /** Test: tên nút được lọc dưới điểm ([x], [y]) (px) như [buttonCenterForTest]; null = ô gợi ý / pill / chỗ trống. */
    @androidx.annotation.VisibleForTesting
    internal fun buttonAtForTest(x: Float, y: Float): String? = guardName(findTarget(x, y))
    /** Test: dải đang chỉ còn công cụ vì bảng ☰ mở (#239). */
    @androidx.annotation.VisibleForTesting
    internal val menuBarForTest: Boolean get() = barVisible && menuBar
    /** Test: dải chỉ có nút đang chia đều (#239). */
    @androidx.annotation.VisibleForTesting
    internal val evenForTest: Boolean get() = even()
    /** Test: mép trái / phải (px) của khung pill đè dải; null = không có chỗ cho pill. */
    @androidx.annotation.VisibleForTesting
    internal fun pillSpanForTest(): Pair<Float, Float>? = if (pillBox()) pillL to pillR else null
    /** Test: tâm ô gợi ý [i] (px); null = ô trống. */
    @androidx.annotation.VisibleForTesting
    internal fun slotCenterForTest(i: Int): android.graphics.PointF? =
        if (i in slotText.indices && slotText[i] != null) android.graphics.PointF((slotL[i] + slotR[i]) / 2, theme.dp(barCyDp())) else null

    private fun logPress(t: Int, durationMs: Long?, v: PressGuard.Verdict) {
        if (!TouchLog.enabled) return
        val name = guardName(t) ?: return
        TouchLog.write(PressGuard.logLine(name, durationMs, pressSize, keyboard?.contact ?: noContact, pressSince, v))
    }
    /** Ngón chạm xuống trên nút [t]: cú bấm có được bắt đầu không (không đang gõ; 📋 thêm: trong vùng icon). */
    private fun guardDown(e: MotionEvent, t: Int): Boolean {
        pressSource = if (assistiveTouch || e.getToolType(0) != MotionEvent.TOOL_TYPE_FINGER) PressGuard.Source.ASSISTIVE
            else PressGuard.Source.FINGER
        pressDownT = e.eventTime; pressTravel = 0f; pressSize = pressContact(e)
        pressSince = pressLastKey()?.let { e.eventTime - it }
        val keyDown = keyboard?.keyTouchDown == true
        val v = if (t == T_CLIP) {
            val d = theme.density
            val l = clipLeftPx() / d
            PressGuard.clipboardDown(e.x / d, e.y / d, e.eventTime, l, 0f, l + clipWPx() / d, openStripDp, clipBottomDp(),
                clipOpen, pressLastKey(), keyDown, pressSource)
        } else PressGuard.stripDown(true, e.eventTime, guardExit(t), pressLastKey(), keyDown, pressSource)
        if (!v.accepted) logPress(t, null, v)
        return v.accepted
    }
    /** Ngón nhấc: chạm gọn trong nút, không phải chạm phớt, không có phím nào chạm xuống giữa chừng. */
    private fun guardUp(e: MotionEvent, t: Int): Boolean {
        val d = theme.density
        pressTravel = maxOf(pressTravel, hypot(e.x - downX, e.y - downY) / d)
        pressSize = maxOf(pressSize, pressContact(e))
        val v = if (t == T_CLIP) {
            val l = clipLeftPx() / d
            PressGuard.clipboardUp(pressDownT, e.x / d, e.y / d, e.eventTime, pressTravel, pressSize, l, 0f, l + clipWPx() / d,
                openStripDp, clipBottomDp(), clipOpen, pressLastKey(), keyboard?.contact ?: noContact, pressSource)
        } else PressGuard.stripUp(pressDownT, findTarget(e.x, e.y) == t, e.eventTime, pressTravel, pressSize, guardExit(t),
            pressLastKey(), keyboard?.contact ?: noContact, pressSource)
        logPress(t, e.eventTime - pressDownT, v)
        return v.accepted
    }
    /**
     * Giữ lâu trên nút [t] sắp kích hoạt: có phím gõ từ lúc ngón chạm nút ⇒ bỏ (nhấc sau đó cũng không thành chạm —
     * [guardUp] bỏ vì cùng lý do và ghi dòng log của cú bấm). Quãng trôi KHÔNG xét ở đây: menu giữ 😊 / Dịch chọn
     * mục bằng cách trượt ngón.
     */
    private fun guardHold(t: Int): Boolean = PressGuard.stripHold(pressDownT, guardExit(t), pressLastKey(), pressSource).accepted
    /** Giữ lâu đã làm việc của nó (nhấc sau đó không còn là chạm): dòng log của cú bấm. */
    private fun logHold(t: Int) = logPress(t, android.os.SystemClock.uptimeMillis() - pressDownT, PressGuard.Verdict.ACCEPTED)

    init {
        importantForAccessibility = IMPORTANT_FOR_ACCESSIBILITY_NO
        layoutPaste()
    }

    /** Bề rộng dành cho nhân vật + 😊 + 📋 ở mép phải. */
    private fun extraW(): Float = theme.dp(StripGeometry.rightExtraW(rightToolsW(), rightTools(), tools(), emojiButton, buddyDp,
        StripGeometry.dismissW(dismissShown())))

    /**
     * Ô "Bạn đồng hành" (dp; 0 = tắt): bar chừa đúng bấy nhiêu sát mép phải, 😊 / 📋 dời trái — nhân vật không
     * bao giờ đè chip. IME đặt mỗi lần hiện.
     */
    var buddyDp = 0f
        set(v) { if (field != v) { field = v; lastSet?.let { layoutSlots(it) }; layoutPaste(); onBuddySlot?.invoke(); invalidate() } }
    /** Ô nhân vật đang hiện (bar mở, plane chữ/số). */
    fun buddySlotShown(): Boolean = buddyDp > 0f && barVisible
    var buddyFigure: com.viettelex.keyboard.BuddyRect? = null
    /** Gọi khi [buddySlotShown] có thể đổi (plane, cấu hình). */
    var onBuddySlot: (() -> Unit)? = null
    /** Lề mỗi bên cho pill căn giữa: zone ☰ + phần lớn hơn giữa icon con trỏ (trái) và 😊/📋/nhân vật (phải). */
    private fun sideW(): Float = theme.dp(StripGeometry.pillSideW(KeyLayout.STRIP_ZONE_W, STRIP_TOOL_W, tools(),
        StripGeometry.rightExtraW(rightToolsW(), rightTools(), tools(), emojiButton, buddyDp, StripGeometry.dismissW(dismissShown()))))

    /** Nút 📋 (lịch sử bật) + chỉ báo ẩn danh; [open] = bảng lịch sử đang mở (tô đậm). */
    fun setExtras(clipButton: Boolean, open: Boolean = clipOpen) {
        if (clipButton == this.clipButton && open == clipOpen) return
        this.clipButton = clipButton; clipOpen = open
        lastSet?.let { layoutSlots(it) }
        layoutPaste()
        invalidate()
    }

    /** Chiều cao strip (dp → px) — root dùng để đặt vùng phím. */
    fun stripPx(): Float = if (!reserved) 0f else theme.dp(openStripDp)

    /** Chiều cao view = strip + 4 dp phủ lên mép hàng phím. */
    fun viewHeightPx(): Int = if (!reserved) 0 else (stripPx() + theme.dp(4f)).toInt()

    /** [reserved]: giữ chỗ dải dù ô này không có gợi ý (bàn phím không đổi cao giữa các ô). */
    fun configure(enabled: Boolean, templatesEnabled: Boolean, reserved: Boolean = enabled,
                  emojiButton: Boolean = false, translateButton: Boolean = false, slotSetting: Int = SuggestionCount.AUTO,
                  barHeight: SuggestionBarHeight = SuggestionBarHeight.DEFAULT, landscapeCap: Boolean = false,
                  suggestionInk: com.viettelex.keyboard.SuggestionInk = com.viettelex.keyboard.SuggestionInk.DEFAULT,
                  dismissButton: Boolean = false) {
        this.slotSetting = slotSetting
        wordInk = theme.suggestionInk(suggestionInk)
        applyBarHeight(barHeight, landscapeCap)
        if (emojiButton != this.emojiButton) { this.emojiButton = emojiButton; layoutPaste() }
        this.translateButton = emojiButton && translateButton
        val dismissBefore = dismissShown()
        this.suggestionsEnabled = enabled
        this.reserved = reserved || enabled
        val gearBefore = menuGear()
        this.templatesEnabled = templatesEnabled
        this.dismissButton = dismissButton
        if (dismissShown() != dismissBefore || menuGear() != gearBefore) layoutPaste()   // slot: lượt show kế (lastSig rỗng) đặt lại
        lastSig = ""
        if (!enabled) { clearContent(); notePasteOffer(false) }
        onBuddySlot?.invoke()
        invalidate()
    }

    /** "Chiều cao thanh gợi ý": strip mở + cỡ chữ gợi ý (chỉ khi đổi — lúc hiện bàn phím, không mỗi phím). */
    private fun applyBarHeight(h: SuggestionBarHeight, landscapeCap: Boolean) {
        val open = h.openStripDp(landscapeCap)
        val sp = theme.sp(h.wordSp(landscapeCap))
        if (open == openStripDp && sp == wordPaint.textSize) return
        openStripDp = open
        if (sp != wordPaint.textSize) {
            wordPaint.textSize = sp; wordCenterPaint.textSize = sp
            wordOff = theme.centerOffset(wordPaint); wordCenterOff = theme.centerOffset(wordCenterPaint)
        }
        lastSet?.let { layoutSlots(it) }
        layoutPaste()
    }

    fun setPlane(p: Plane) {
        if (p == plane) return
        val before = tools()
        val dismissBefore = dismissShown()
        val editBefore = editBar
        val menuBefore = menuBar
        plane = p
        onBuddySlot?.invoke()
        if (p == Plane.EMOJI || p == Plane.EMOJI_SEARCH) { paste = false; notePasteOffer(false) }
        if (tools() != before || dismissShown() != dismissBefore || editBar != editBefore || menuBar != menuBefore) {
            lastSet?.let { layoutSlots(it) }; layoutPaste()
        }
        if (editBar != editBefore || menuBar != menuBefore) notePasteOffer()     // thẻ Dán bị icon che / hiện lại
        invalidate()
    }

    /**
     * Ô tìm emoji của bàn phím (KeyboardView gắn): plane EMOJI_SEARCH + dải giữ chỗ ⇒ dải vẽ ô tìm (#191);
     * plane EMOJI ⇒ dải vẽ ô tìm lúc nghỉ ([emojiRow], #238).
     */
    var searchBar: EmojiSearchBar? = null
    private val searchHosted get() = plane == Plane.EMOJI_SEARCH && reserved && searchBar != null

    private val barVisible get() = suggestionsEnabled && plane != Plane.EMOJI && plane != Plane.EMOJI_SEARCH

    private fun clearContent() {
        for (i in slotText.indices) { slotText[i] = null; slotPayload[i] = null }
        for (i in emojiText.indices) emojiText[i] = null
        emojiCount = 0; paste = false; chipCount = 0; actionPill = null; highlight = -1
        lastSet = null; hasContent = false
    }

    /** Vuốt ⌫: đoạn sẽ xoá (null = gỡ). */
    fun showSwipePreview(text: String?) {
        if (text == swipePreview) return
        overlayChange { swipePreview = text }
    }

    /** Trạng thái tạm (không chạm được) đè lên thanh gợi ý; null = gỡ. */
    fun showStatus(text: String?) {
        if (text == statusText) return
        overlayChange { statusText = text }
    }

    /** Ô "↩︎ Khôi phục" một lượt sau vuốt ⌫ xoá; [label] khác (vd "Hoàn tác" công cụ văn bản). */
    fun showRestore(on: Boolean, label: String? = null) {
        val text = label?.let { "↩\uFE0E $it" } ?: restoreDefault
        if (on == restoreOffer && text == restoreText) return
        overlayChange { restoreOffer = on; restoreText = text }
    }

    /** Có phím chữ ⇒ ẩn thẻ Dán NGAY (không đợi gợi ý nền). */
    fun hidePasteCard() {
        notePasteOffer(false)
        if (!paste) return
        paste = false; lastSig = ""
        invalidate()
    }

    /** Token AI: gợi ý vừa đổi (sau khi xếp ô) — IME chỉ đặt khi kiểu là Token AI; null = 0 chi phí. */
    var onShown: ((SuggestionSet) -> Unit)? = null
    /** Mép trái / phải vùng ô gợi ý (px, toạ độ view này) của lần xếp gần nhất. */
    var slotSpanL = 0f; private set
    var slotSpanR = 0f; private set

    fun show(set: SuggestionSet?) {
        if (!suggestionsEnabled) return
        if (set == null) return
        val sig = set.signature() + (if (set.paste) "\u0005p" else "")
        if (sig != lastSig || width <= 0) {
            lastSig = sig
            lastSet = set
            layoutSlots(set)
            invalidate()
            onShown?.invoke(set)
        }
        notePasteOffer()
    }

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
        if (w != oldw) { lastSet?.let { layoutSlots(it) }; layoutPaste() }
    }

    private fun layoutSlots(set: SuggestionSet) {
        val disp = arrayOfNulls<String>(SuggestionCount.MAX)
        val toolsBefore = tools()
        clearContent()
        lastSet = set
        // Thứ tự ưu tiên slot (hoàn tác > clipboard > Thêm dấu > chip số > chữ): SuggestionSlots.
        // Bàn phím Android gốc: từ kế tiếp tốt nhất ở GIỮA; không ngoặc kép quanh nguyên văn.
        var l = SuggestionSlots.arrange(set, undoAsPill = true, bestInMiddle = true, pasteLabel = pasteTitleText,
            count = SuggestionCount.resolved(slotSetting))
        hasContent = StripGeometry.hasContent(l, set.idle)
        val shown = tools()
        if (shown != toolsBefore) layoutPaste()
        // Trái: ô mẫu câu + icon con trỏ (bảng sửa); phải: 😊 / 📋 / nhân vật sát mép. Có gợi ý ⇒ ẩn con trỏ/📋 (#113).
        val barL = theme.dp(StripGeometry.barLeft(KeyLayout.STRIP_ZONE_W, STRIP_TOOL_W, shown))
        val barR = theme.dp(StripGeometry.barRight(width / d, rightToolsW(), rightTools(), shown, emojiButton, buddyDp,
            StripGeometry.dismissW(dismissShown())))
        slotSpanL = barL; slotSpanR = barR
        // Bar chật (máy nhỏ, icon con trỏ/📋/😊 đang hiện) ⇒ bớt ô cho mỗi ô ≥ 44 dp.
        slotCount = if (width > 0) SuggestionCount.fit(slotSetting, (barR - barL) / d) else SuggestionCount.resolved(slotSetting)
        if (l is BarLayout.Slots && l.slots.size != slotCount)
            l = SuggestionSlots.arrange(set, undoAsPill = true, bestInMiddle = true, pasteLabel = pasteTitleText, count = slotCount)
        val led = set.action == SuggestionSet.ADD_TONES_TOKEN || set.action == SuggestionSet.UNDO_REVISE_TOKEN ||
            set.action == SuggestionSet.UNDO_AUTOCORRECT_TOKEN || set.action == SuggestionSet.RETRO_OFFER_TOKEN ||
            set.action == SuggestionSet.UNDO_RETRO_TOKEN
        primary = SuggestionSlots.primaryIndex(slotCount, set.nextWords.isNotEmpty() && !led, bestInMiddle = true,
            firstSlotTaken = set.nextWords.isNotEmpty() || set.literal != null || led || set.math != null)
        when (l) {
            is BarLayout.Pill -> { actionPill = l.chip; return }
            BarLayout.PasteCard -> {
                paste = true
                if (pasteImage != set.pasteIsImage) { pasteImage = set.pasteIsImage; layoutPaste() }
                return
            }
            is BarLayout.Chips -> {
                // Chip tách số thay thẻ Dán: [Dán OTP 482913][Dán] — chia đều bar, nền pill.
                chipCount = l.chips.size
                val each = (barR - barL) / chipCount
                val pad = theme.dp(10f)
                for (i in 0 until chipCount) {
                    slotL[i] = barL + i * each; slotR[i] = slotL[i] + each
                    slotPayload[i] = l.chips[i].payload
                    slotText[i] = TextUtils.ellipsize(l.chips[i].label, chipText, each - 2 * pad - theme.dp(4f),
                        TextUtils.TruncateAt.END).toString()
                }
                return
            }
            is BarLayout.Slots -> {
                for (i in l.slots.indices) l.slots[i]?.let { disp[i] = it.label; slotPayload[i] = it.payload }
                highlight = l.slots.indexOfFirst { it?.highlight == true }
                emojiCount = l.emojis.size
                for (i in l.emojis.indices) emojiText[i] = l.emojis[i]
            }
        }

        // Bàn phím Android gốc: [slotCount] ô bằng nhau (Tự động = 3), không vạch ngăn; emoji chia đều ô cuối.
        val n = slotCount
        val cell = (barR - barL) / n
        val pad = theme.dp(4f)
        StripGeometry.cells(barL, barR, n, slotL, slotR)
        val nextWords = set.nextWords.isNotEmpty()
        for (i in 0 until n) {
            var t = disp[i] ?: continue
            val p = if (i == primary || i == highlight) wordCenterPaint else wordPaint
            val maxW = cell - 2 * pad
            val full = p.textSize
            var k = StripGeometry.fitScale(maxW) { s -> p.textSize = full * s; p.measureText(t) }
            if (k < 1f) {
                p.textSize = full * k
                var fits = p.measureText(t) <= maxW
                if (!fits && nextWords && slotPayload[i] == t) {
                    // Cụm từ kế tiếp co hết mức vẫn không vừa ⇒ ô chỉ còn âm tiết đầu (hiện gì chèn nấy).
                    val head = SuggestionSlots.phraseHead(t, fits = false)
                    if (head.length != t.length) {
                        t = head; slotPayload[i] = head
                        k = StripGeometry.fitScale(maxW) { s -> p.textSize = full * s; p.measureText(t) }
                        p.textSize = full * k
                        fits = k >= 1f || p.measureText(t) <= maxW
                    }
                }
                slotText[i] = if (fits) t else TextUtils.ellipsize(t, p, maxW, TextUtils.TruncateAt.MIDDLE).toString()
                p.textSize = full
            } else slotText[i] = t
            slotScale[i] = k
        }
        if (emojiCount > 0) {
            val each = cell / emojiCount
            val z = slotL[n - 1]
            for (i in 0 until emojiCount) { emojiL[i] = z + i * each; emojiR[i] = z + (i + 1) * each }
        }
    }

    /** Chip clipboard kiểu bàn phím Android gốc: pill màu secondary container giữa bar, icon + "Dán" + mô tả. */
    private fun layoutPaste() {
        val cy = theme.dp(barCyDp())
        val h = theme.dp(StripGeometry.PILL_H)
        val icon = theme.dp(18f); val gap = theme.dp(6f); val padH = theme.dp(12f)
        val tW = pasteTitle.measureText(pasteTitleText); val sW = pasteSub.measureText(pasteSubCur)
        val maxW = maxOf(0f, width - 2 * sideW())
        var total = padH + icon + gap + tW + gap + sW + padH
        pasteShowSub = total <= maxW
        if (!pasteShowSub) total = padH + icon + gap + tW + padH
        pasteL = (width - total) / 2; pasteR = pasteL + total
        pasteT = cy - h / 2; pasteB = cy + h / 2
        pasteIconCx = pasteL + padH + icon / 2
        pasteIconCy = cy
        pasteTextX = pasteL + padH + icon + gap
        pasteSubX = pasteTextX + tW + gap
        pasteTitleBase = cy + theme.centerOffset(pasteTitle)
        pasteSubBase = cy + theme.centerOffset(pasteSub)
    }

    // MARK: vẽ

    override fun onDraw(c: Canvas) {
        ImeTrace.drew(keys = false)
        if (searchHosted) { searchBar?.draw(c); return }
        // ⌄ ẩn bàn phím: vẽ TRƯỚC khi xét bar — dải trống (ô mật khẩu) vẫn có nút.
        if (dismissShown() && !evenMode()) drawDismiss(c, width.toFloat(), theme.dp(barCyDp()))
        if (emojiRow) { drawEmojiRow(c); return }
        if (!barVisible) return
        if (even()) { drawEven(c); return }
        val w = width.toFloat()
        val cyOpen = theme.dp(barCyDp())
        val cy = cyOpen
        val icon = theme.dp(StripGeometry.ICON_OPEN)
        if (burgerShown()) {
            val bx = theme.dp(26f)
            val active = plane == Plane.TEMPLATES
            if (active) c.drawCircle(bx, cy, theme.dp(18f), chipPaint)
            iconPaint.color = theme.withAlpha(theme.barInk, if (active) 1f else 0.75f)
            ImeIcons.draw(c, ImeIcons.GRID, bx, cy, icon, iconPaint)
        }
        if (tools()) {
            // Icon con trỏ (bảng sửa văn bản) cạnh ô mẫu câu — ẩn khi đang có gợi ý (#113).
            val ex = theme.dp(KeyLayout.STRIP_ZONE_W + STRIP_TOOL_W / 2)
            val active = plane == Plane.EDIT
            if (active || pressed == T_EDIT) c.drawCircle(ex, cy, theme.dp(18f), chipPaint)
            iconPaint.color = theme.withAlpha(theme.barInk, if (active) 1f else 0.75f)
            ImeIcons.draw(c, ImeIcons.CURSOR, ex, cy, icon, iconPaint)
        }
        drawExtras(c, w, cy)
        val alpha = 255
        if (drawOverlay(c)) return
        if (menuBar) return                 // bảng ☰ mở: chỉ công cụ — không chữ gợi ý, không thẻ Dán (#239)
        if (editBar) { drawEditActions(c, cy); return }
        actionPill?.let { drawChip(c, it.label, alpha, TextUtils.TruncateAt.END); return }
        if (paste) { drawPaste(c, alpha); return }
        val barCy = cyOpen
        val hh = theme.dp(StripGeometry.PILL_H / 2); val inset = theme.dp(2f)
        if (pressed == T_SLOT) {
            val i = pressedIndex
            c.drawRoundRect(slotL[i] + inset, barCy - hh, slotR[i] - inset, barCy + hh, hh, hh, pressPaint)
        } else if (pressed == T_EMOJI) {
            val i = pressedIndex
            c.drawRoundRect(emojiL[i] + inset, barCy - hh, emojiR[i] - inset, barCy + hh, hh, hh, pressPaint)
        }
        if (chipCount > 0) {
            chipText.color = theme.chipInk; chipText.alpha = alpha
            val ci = theme.dp(3f)
            for (i in 0 until chipCount) {
                val s = slotText[i] ?: continue
                setChipOpacity(if (pressed == T_SLOT && pressedIndex == i) (alpha * 0.8f).toInt() else alpha)
                c.drawRoundRect(slotL[i] + ci, barCy - hh, slotR[i] - ci, barCy + hh, hh, hh, chipPaint)
                c.drawText(s, (slotL[i] + slotR[i]) / 2, barCy + chipTextOff, chipText)
            }
            setChipOpacity(255)
            return
        }
        // alpha hoạt ảnh nhân alpha của màu chữ (Xám = chữ bán trong).
        val wa = alpha * com.viettelex.keyboard.ThemeColor.alpha(wordInk) / 255
        wordPaint.color = wordInk; wordPaint.alpha = wa
        wordCenterPaint.color = wordInk; wordCenterPaint.alpha = wa
        for (i in 0 until slotCount) {
            val s = slotText[i] ?: continue
            if (i == highlight) {
                // Ô tô nền (§8): pill màu chip theme, chữ đậm màu chữ chip.
                setChipOpacity(if (pressed == T_SLOT && pressedIndex == i) (alpha * 0.8f).toInt() else alpha)
                c.drawRoundRect(slotL[i] + inset, barCy - hh, slotR[i] - inset, barCy + hh, hh, hh, chipPaint)
                setChipOpacity(255)
                wordCenterPaint.color = theme.chipInk; wordCenterPaint.alpha = alpha
                drawWord(c, s, i, barCy + wordCenterOff, wordCenterPaint)
                wordCenterPaint.color = wordInk; wordCenterPaint.alpha = wa
            } else if (i == primary) drawWord(c, s, i, barCy + wordCenterOff, wordCenterPaint)
            else drawWord(c, s, i, barCy + wordOff, wordPaint)
        }
        emojiPaint.alpha = alpha
        for (i in 0 until emojiCount) {
            val s = emojiText[i] ?: continue
            c.drawText(s, (emojiL[i] + emojiR[i]) / 2, barCy + emojiOff, emojiPaint)
        }
    }

    /** Pill đè dải theo thứ tự ưu tiên: trạng thái, xem trước vuốt ⌫, Khôi phục. true = đang có pill (kể cả khi không đủ chỗ vẽ). */
    private fun drawOverlay(c: Canvas): Boolean {
        statusText?.let { drawChip(c, it, 255, TextUtils.TruncateAt.END); return true }
        swipePreview?.let { drawChip(c, "⌫ " + it.replace('\n', ' '), 255, TextUtils.TruncateAt.START); return true }
        if (restoreOffer) { drawChip(c, restoreText, 255, TextUtils.TruncateAt.END); return true }
        return false
    }

    /**
     * Dải chỉ có nút, chia đều (#239, [even] vừa tính các ô): ☰, con trỏ, ⚙️, 🎤, 📋, 😊 / Dịch, ⌄ — mỗi nút giữa ô
     * của nó. Pill đè dải thay cụm công cụ (con trỏ, ⚙️, 🎤, 📋) như bố cục thường; bảng sửa văn bản mở ⇒ bốn lệnh
     * clipboard thay ⚙️ 🎤 📋, mỗi lệnh một ô.
     */
    private fun drawEven(c: Canvas) {
        val cy = theme.dp(barCyDp())
        val icon = theme.dp(StripGeometry.ICON_OPEN)
        val t = evenTools()
        if (evenHas(StripGeometry.EVEN_MENU)) {
            val on = plane == Plane.TEMPLATES
            evenIcon(c, StripGeometry.EVEN_MENU, ImeIcons.GRID, cy, icon, on, on)
        }
        if (t) {
            val on = plane == Plane.EDIT
            evenIcon(c, StripGeometry.EVEN_EDIT, ImeIcons.CURSOR, cy, icon, on || pressed == T_EDIT, on)
            if (evenHas(StripGeometry.EVEN_CLEAR)) evenIcon(c, StripGeometry.EVEN_CLEAR, ImeIcons.TRASH, cy, icon, pressed == T_CLEAR, false)
            if (evenHas(StripGeometry.EVEN_GEAR)) evenIcon(c, StripGeometry.EVEN_GEAR, ImeIcons.SETTINGS, cy, icon, pressed == T_GEAR, false)
            if (evenHas(StripGeometry.EVEN_MIC)) evenIcon(c, StripGeometry.EVEN_MIC, ImeIcons.MIC, cy, icon, pressed == T_MIC, false)
            if (evenHas(StripGeometry.EVEN_CLIP)) evenIcon(c, StripGeometry.EVEN_CLIP, ImeIcons.CLIPBOARD, cy,
                theme.dp(StripGeometry.iconDp(1f, delta = 1f)), clipOpen, clipOpen)
        }
        if (evenHas(StripGeometry.EVEN_EMOJI)) evenIcon(c, StripGeometry.EVEN_EMOJI,
            if (translateButton) ImeIcons.TRANSLATE else ImeIcons.FACE, cy, icon, pressed == T_EMOJI_BTN, false)
        if (evenHas(StripGeometry.EVEN_DISMISS)) evenIcon(c, StripGeometry.EVEN_DISMISS, ImeIcons.KB_DISMISS, cy, icon, pressed == T_DISMISS, false)
        if (drawOverlay(c)) return
        if (evenActions > 0) drawEditActions(c, cy)
    }

    /** Một nút của dải chia đều, giữa ô [id]: vòng nền khi [lit] (đang mở / đang đè), icon đậm khi [strong]. */
    private fun evenIcon(c: Canvas, id: Int, iconId: Int, cy: Float, size: Float, lit: Boolean, strong: Boolean) {
        val cx = evenCx(id)
        if (lit) c.drawCircle(cx, cy, minOf(theme.dp(18f), evenCell / 2), chipPaint)
        iconPaint.color = theme.withAlpha(theme.barInk, if (strong) 1f else 0.75f)
        ImeIcons.draw(c, iconId, cx, cy, size, iconPaint)
    }

    /**
     * Khung ngang của pill đè dải → [pillL] / [pillR] (px); false = không có chỗ ⇒ không vẽ, không chạm được. Bố cục
     * thường: giữa dải, lề hai bên [sideW] (như cũ). Bảng ☰ mở (#239): dải chia đều, công cụ luôn hiện ⇒ pill
     * "Khôi phục" không có chỗ (hiện lại khi đóng bảng); dòng báo ngắn thì thay các ô công cụ ([evenTools]). Dải chia đều: thay các ô công cụ (con trỏ…📋) và nằm giữa cả dải ([StripGeometry.centeredPillMargin]),
     * hoặc thay các ô lệnh clipboard khi bảng sửa mở; công cụ phải hiện (bảng ☰ / bảng clipboard đang mở) ⇒ không có chỗ.
     */
    private fun pillBox(): Boolean {
        if (even()) {
            when {
                !evenTools() -> {
                    pillL = if (evenHas(StripGeometry.EVEN_MENU)) evenCell else 0f
                    pillR = when {
                        evenHas(StripGeometry.EVEN_EMOJI) -> evenL[StripGeometry.EVEN_EMOJI]
                        evenHas(StripGeometry.EVEN_DISMISS) -> evenL[StripGeometry.EVEN_DISMISS]
                        else -> evenRight() - theme.dp(buddyDp)
                    }
                    // ☰ ở lại bên trái ⇒ khe lệch phải: căn pill vào giữa cả dải khi còn đủ chỗ.
                    val m = StripGeometry.centeredPillMargin(width.toFloat(), pillL, pillR, theme.dp(StripGeometry.MIN_PILL_SPAN))
                    if (m >= 0f) { pillL = m; pillR = width - m }
                }
                evenActions > 0 -> { pillL = editSpanL(); pillR = editSpanR() }
                else -> return false
            }
            return pillR - pillL >= theme.dp(StripGeometry.MIN_PILL_SPAN)
        }
        if (menuBar) {
            pillL = theme.dp(KeyLayout.STRIP_ZONE_W + STRIP_TOOL_W); pillR = width - extraW()
            return pillR - pillL >= theme.dp(StripGeometry.MIN_PILL_SPAN)
        }
        val side = sideW()
        pillL = side; pillR = width - side
        return true
    }
    private var pillL = 0f
    private var pillR = 0f

    /** Bốn icon lệnh clipboard chia đều khoảng giữa thanh; Sao chép / Cắt mờ khi chưa chọn chữ. */
    private fun drawEditActions(c: Canvas, cy: Float) {
        val l = editSpanL(); val r = editSpanR()
        val n = EditPanel.STRIP_ACTIONS.size
        if (r <= l) return
        val cell = (r - l) / n
        for ((i, a) in EditPanel.STRIP_ACTIONS.withIndex()) {
            val cx = l + cell * (i + 0.5f)
            val on = !a.needsSelection || editHasSelection
            if (on && pressed == T_EDIT_ACT && pressedIndex == i) c.drawCircle(cx, cy, minOf(theme.dp(18f), cell / 2), chipPaint)
            iconPaint.color = theme.withAlpha(theme.barInk, if (on) 0.75f else 0.3f)
            ImeIcons.draw(c, when (a) {
                EditAction.SELECT_ALL -> ImeIcons.SELECT_ALL
                EditAction.COPY -> ImeIcons.COPY
                EditAction.CUT -> ImeIcons.CUT
                else -> ImeIcons.CLIPBOARD
            }, cx, cy, theme.dp(StripGeometry.ICON_OPEN), iconPaint)
        }
    }

    /** ⌄ ẩn bàn phím canh giữa ô sát mép phải (icon bàn phím + mũi tên xuống, như phím ẩn hàng đáy tablet). */
    private fun drawDismiss(c: Canvas, w: Float, cy: Float) {
        val cx = w - dismissPx() / 2
        if (pressed == T_DISMISS) c.drawCircle(cx, cy, theme.dp(18f), chipPaint)
        iconPaint.color = theme.withAlpha(theme.barInk, 0.75f)
        ImeIcons.draw(c, ImeIcons.KB_DISMISS, cx, cy, theme.dp(StripGeometry.ICON_OPEN), iconPaint)
    }

    /**
     * Bàn emoji: dải là hàng ô tìm của bảng emoji — "🔍 Tìm emoji" (chạm = plane tìm) + 📋 dán ở mép phải
     * ([StripGeometry.emojiSearchRow], #238). Ô tìm cùng khung dọc với ô tìm đang gõ của plane EMOJI_SEARCH
     * (cũng vẽ trên dải này) ⇒ chạm vào ô không nhảy chỗ.
     */
    private val emojiRow get() = StripGeometry.emojiSearchRow(plane == Plane.EMOJI, reserved, searchBar != null)
    /** Test: dải đang là hàng ô tìm của bàn emoji. */
    @androidx.annotation.VisibleForTesting
    internal val emojiRowForTest: Boolean get() = emojiRow
    private fun drawEmojiRow(c: Canvas) {
        val bar = searchBar ?: return
        val strip = stripPx()
        val zone = theme.dp(KeyLayout.STRIP_ZONE_W)
        bar.drawResting(c, width - zone, strip)
        val cy = bar.fieldCy(strip)
        val px = width - zone / 2
        iconPaint.color = theme.withAlpha(theme.barInk, 0.75f)
        if (pressed == T_PASTE_BTN) c.drawCircle(px, cy, theme.dp(18f), chipPaint)
        ImeIcons.draw(c, ImeIcons.CLIPBOARD, px, cy, theme.dp(StripGeometry.iconDp(1f, delta = 1f)), iconPaint)
    }

    /** 😊 (Thanh trên) rồi 📋 (bấm được) từ mép phải (sau ô nhân vật, ô ⌄). Không có chỉ báo ẩn danh (Phil 27/09 bỏ). */
    private fun drawExtras(c: Canvas, w: Float, cy: Float) {
        var x = w - dismissPx() - theme.dp(buddyDp)
        if (emojiButton) {
            val cx = x - theme.dp(StripGeometry.EMOJI_W) / 2
            if (pressed == T_EMOJI_BTN) c.drawCircle(cx, cy, theme.dp(18f), chipPaint)
            iconPaint.color = theme.withAlpha(theme.barInk, 0.75f)
            ImeIcons.draw(c, if (translateButton) ImeIcons.TRANSLATE else ImeIcons.FACE, cx, cy, theme.dp(StripGeometry.ICON_OPEN), iconPaint)
            x -= theme.dp(StripGeometry.EMOJI_W)
        }
        if (clipFx && tools()) {
            val cx = x - theme.dp(CLIP_W) / 2
            if (clipOpen) c.drawCircle(cx, cy, theme.dp(18f), chipPaint)
            iconPaint.color = theme.withAlpha(theme.barInk, if (clipOpen) 1f else 0.75f)
            ImeIcons.draw(c, ImeIcons.CLIPBOARD, cx, cy, theme.dp(StripGeometry.iconDp(1f, delta = 1f)), iconPaint)
            x -= theme.dp(CLIP_W)
        }
        if (voiceFx && tools()) {
            val cx = x - theme.dp(StripGeometry.MIC_W) / 2
            if (pressed == T_MIC) c.drawCircle(cx, cy, theme.dp(18f), chipPaint)
            iconPaint.color = theme.withAlpha(theme.barInk, 0.75f)
            ImeIcons.draw(c, ImeIcons.MIC, cx, cy, theme.dp(StripGeometry.ICON_OPEN), iconPaint)
            x -= theme.dp(StripGeometry.MIC_W)
        }
        if (menuGear()) {
            // Bảng ☰ mở (#239): ⚙️ của đầu bảng lên dải, trái 🎤.
            val cx = x - theme.dp(StripGeometry.GEAR_W) / 2
            if (pressed == T_GEAR) c.drawCircle(cx, cy, theme.dp(18f), chipPaint)
            iconPaint.color = theme.withAlpha(theme.barInk, 0.75f)
            ImeIcons.draw(c, ImeIcons.SETTINGS, cx, cy, theme.dp(StripGeometry.ICON_OPEN), iconPaint)
        }
    }

    /** Pill giữa bar (cùng kiểu thẻ Dán) cho xem trước vuốt ⌫ / Khôi phục. */
    /** Chữ ô [i] giữa ô, cỡ đã co theo [slotScale] (cùng đường chân chữ với các ô khác). */
    private fun drawWord(c: Canvas, s: String, i: Int, y: Float, p: Paint) {
        val k = slotScale[i]
        val x = (slotL[i] + slotR[i]) / 2
        if (k >= 1f) { c.drawText(s, x, y, p); return }
        val full = p.textSize
        p.textSize = full * k
        c.drawText(s, x, y, p)
        p.textSize = full
    }

    private fun drawChip(c: Canvas, text: String, alpha: Int, trunc: TextUtils.TruncateAt) {
        if (!pillBox()) return
        val cy = theme.dp(barCyDp())
        val padH = theme.dp(14f); val h = theme.dp(StripGeometry.PILL_H)
        val maxW = maxOf(0f, pillR - pillL - 2 * padH)
        val t = TextUtils.ellipsize(text, chipText, maxW, trunc).toString()
        val w = chipText.measureText(t) + 2 * padH
        val mid = (pillL + pillR) / 2
        val l = mid - w / 2
        setChipOpacity(if (pressed == T_RESTORE || pressed == T_PILL) (alpha * 0.8f).toInt() else alpha)
        c.drawRoundRect(l, cy - h / 2, l + w, cy + h / 2, h / 2, h / 2, chipPaint)
        setChipOpacity(255)
        chipText.color = theme.chipInk; chipText.alpha = alpha
        c.drawText(t, mid, cy + chipTextOff, chipText)
    }

    private fun drawPaste(c: Canvas, alpha: Int) {
        setChipOpacity(if (pressed == T_PASTE) (alpha * 0.8f).toInt() else alpha)
        val r = (pasteB - pasteT) / 2
        c.drawRoundRect(pasteL, pasteT, pasteR, pasteB, r, r, chipPaint)
        setChipOpacity(255)
        iconPaint.color = theme.withAlpha(theme.chipInk, alpha / 255f)
        ImeIcons.draw(c, if (pasteImage) ImeIcons.IMAGE else ImeIcons.CLIPBOARD, pasteIconCx, pasteIconCy, theme.dp(18f), iconPaint)
        pasteTitle.color = theme.chipInk; pasteTitle.alpha = alpha
        c.drawText(pasteTitleText, pasteTextX, pasteTitleBase, pasteTitle)
        if (pasteShowSub) {
            pasteSub.color = theme.withAlpha(theme.chipInk, 0.7f * alpha / 255f)
            c.drawText(pasteSubCur, pasteSubX, pasteSubBase, pasteSub)
        }
    }

    // MARK: touch

    @SuppressLint("ClickableViewAccessibility")
    override fun onTouchEvent(e: MotionEvent): Boolean {
        if (searchHosted) {
            // Ô tìm emoji trên dải (#191): một ngón, chuyển thẳng cho EmojiSearchBar.
            val bar = searchBar ?: return true
            when (e.actionMasked) {
                MotionEvent.ACTION_DOWN -> if (e.y <= stripPx()) bar.down(0, e.x)
                MotionEvent.ACTION_MOVE -> bar.move(0, e.x)
                MotionEvent.ACTION_UP -> bar.up(0, e.x, cancelled = false)
                MotionEvent.ACTION_CANCEL -> bar.up(0, e.x, cancelled = true)
            }
            return true
        }
        when (e.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                target = findTarget(e.x, e.y)
                downX = e.x; downY = e.y
                // Nút được lọc: cú chạm bị PressGuard bỏ thì coi như chạm chỗ trống của dải — không âm, không gì cả.
                val guarded = guardName(target) != null
                if (guarded && !guardDown(e, target)) target = T_NONE
                // Cú bấm còn có thể bị bỏ lúc nhấc (trượt, chạm phớt, phím gõ giữa chừng) ⇒ không sáng nút lúc đè.
                val lit = !(guarded && guardFilters(target))
                if (lit && (target == T_SLOT || target == T_EMOJI || target == T_PASTE || target == T_RESTORE || target == T_PILL || target == T_EDIT || target == T_EMOJI_BTN || target == T_DISMISS || target == T_MIC || target == T_GEAR || target == T_CLEAR || target == T_PASTE_BTN || target == T_EDIT_ACT)) {
                    pressed = target; pressedIndex = targetIndex; invalidate()
                }
                // chốt từ đang HIỆN dưới ngón tay — gợi ý nền về trước lúc nhấc không được đổi nó
                tap.down(when (target) {
                    T_SLOT -> slotPayload[targetIndex]
                    T_EMOJI -> emojiText[targetIndex]
                    T_PILL -> actionPill?.payload
                    else -> null
                })
                longFired = false
                removeCallbacks(editLongRun)
                if (target == T_EDIT && oneHandAvailable) postDelayed(editLongRun, LONG_MS)
                emojiHoldOpen = false
                removeCallbacks(emojiLongRun)
                if (target == T_EMOJI_BTN) postDelayed(emojiLongRun, LONG_MS)
                // Vuốt xuống ẩn bàn phím: nhận cả cú chạm vào chỗ trống của dải (để còn thấy lúc nhấc).
                return target != T_NONE || swipeDownDismiss
            }
            MotionEvent.ACTION_MOVE -> if (emojiHoldOpen) listener?.onEmojiButtonHoldMove(e.x, e.y)
                else if (guardName(target) != null) {
                    pressTravel = maxOf(pressTravel, hypot(e.x - downX, e.y - downY) / theme.density)
                    pressSize = maxOf(pressSize, pressContact(e))
                }
            MotionEvent.ACTION_UP -> {
                removeCallbacks(editLongRun); removeCallbacks(emojiLongRun)
                if (emojiHoldOpen) { emojiHoldOpen = false; target = T_NONE; listener?.onEmojiButtonHoldEnd(false); return true }
                val t = if (longFired) T_NONE else target; target = T_NONE
                if (pressed != T_NONE) { pressed = T_NONE; invalidate() }
                if (swipeDownDismiss) {
                    val d = theme.dp(1f)
                    if (com.viettelex.keyboard.SwipeDownDismiss.fires(true, (e.x - downX) / d, (e.y - downY) / d)) {
                        tap.cancel()
                        feedback.click(Feedback.MODIFIER, this); listener?.onDismissKeyboard()
                        return true
                    }
                }
                // Nút được lọc: chạm gọn theo PressGuard.MAX_SLIDE (10 dp); ô gợi ý / thẻ Dán… giữ ngưỡng 40 dp cũ.
                if (guardName(t) != null) { if (!guardUp(e, t)) return true }
                else if (abs(e.x - downX) > theme.dp(40f) || abs(e.y - downY) > theme.dp(40f)) return true
                fire(t)
            }
            MotionEvent.ACTION_CANCEL -> { removeCallbacks(editLongRun); removeCallbacks(emojiLongRun)
                if (emojiHoldOpen) { emojiHoldOpen = false; listener?.onEmojiButtonHoldEnd(true) }
                target = T_NONE; tap.cancel(); if (pressed != T_NONE) { pressed = T_NONE; invalidate() } }
        }
        return true
    }

    private fun findTarget(x: Float, y: Float): Int {
        val w = width.toFloat()
        val strip = stripPx()
        val dz = dismissPx()
        // ⌄ ẩn bàn phím: trước cả kiểm tra bar (dải trống ô mật khẩu vẫn bấm được); không lấn hàng phím.
        if (dz > 0f && y <= strip && x >= w - dz) return T_DISMISS
        if (emojiRow) {
            if (y > strip) return T_NONE          // không lấn hàng emoji đầu
            return if (StripGeometry.emojiRowTarget(x / theme.density, w / theme.density) == StripGeometry.EMOJI_ROW_PASTE)
                T_PASTE_BTN else T_SEARCH
        }
        if (!barVisible) return T_NONE
        if (y > strip) return T_NONE          // không lấn hàng Q–P
        if (even()) return findEven(x, y, strip)
        val zone = theme.dp(KeyLayout.STRIP_ZONE_W)
        if (x < zone) return if (burgerShown()) T_BURGER else T_NONE
        val tools = tools()
        if (tools && x < zone + theme.dp(STRIP_TOOL_W)) return T_EDIT
        val bd = theme.dp(buddyDp)
        val r = w - dz                        // mép phải các nút (trái ô ⌄; tắt ⇒ = w)
        if (bd > 0f && com.viettelex.keyboard.BuddyTap.tickles(x.toDouble(), y.toDouble(),
                com.viettelex.keyboard.BuddyRect((r - bd).toDouble(), 0.0, bd.toDouble(), strip.toDouble()), strip.toDouble(), buddyFigure))
            return T_BUDDY
        val em = if (emojiButton) theme.dp(StripGeometry.EMOJI_W) else 0f
        if (emojiButton && x >= r - bd - em) return T_EMOJI_BTN
        val cw = if (clipFx && tools) theme.dp(CLIP_W) else 0f
        if (cw > 0f && x >= r - bd - em - cw) return T_CLIP
        val mw = if (voiceFx && tools) theme.dp(StripGeometry.MIC_W) else 0f
        if (mw > 0f && x >= r - bd - em - cw - mw) return T_MIC
        if (menuGear() && x >= r - bd - em - cw - mw - theme.dp(StripGeometry.GEAR_W)) return T_GEAR
        if (x >= w - extraW()) return T_NONE
        if (swipePreview != null || statusText != null) return T_NONE
        // Bảng ☰ mở (#239): pill chỉ nằm trong khe giữa hai cụm nút; ngoài pill và phần giữa dải không có gì để chạm.
        if (restoreOffer) return if (!menuBar || (pillBox() && x >= pillL && x < pillR)) T_RESTORE else T_NONE
        if (menuBar) return T_NONE
        if (editBar) {
            val i = EditPanel.stripIndex(x, editSpanL(), editSpanR())
            if (i < 0) return T_NONE
            targetIndex = i
            return T_EDIT_ACT
        }
        if (actionPill != null) return T_PILL
        if (paste) return T_PASTE
        for (i in 0 until emojiCount) if (x >= emojiL[i] && x < emojiR[i]) { targetIndex = i; return T_EMOJI }
        val n = if (chipCount > 0) chipCount else slotCount
        for (i in 0 until n) if (slotText[i] != null && x >= slotL[i] && x < slotR[i]) { targetIndex = i; return T_SLOT }
        return T_NONE
    }

    /** Dò chạm của dải chia đều (#239; [even] vừa tính các ô, [y] đã trong dải cao [strip]). */
    private fun findEven(x: Float, y: Float, strip: Float): Int {
        val bd = theme.dp(buddyDp)
        if (bd > 0f && com.viettelex.keyboard.BuddyTap.tickles(x.toDouble(), y.toDouble(),
                com.viettelex.keyboard.BuddyRect((evenRight() - bd).toDouble(), 0.0, bd.toDouble(), strip.toDouble()), strip.toDouble(), buddyFigure))
            return T_BUDDY
        val overlay = overlayOn()
        if (overlay && pillBox() && x >= pillL && x < pillR)
            return if (swipePreview == null && statusText == null) T_RESTORE else T_NONE
        val tools = evenTools()
        return when (StripGeometry.evenHit(x, evenCell, evenActions, evenL)) {
            StripGeometry.EVEN_MENU -> T_BURGER
            StripGeometry.EVEN_EDIT -> if (tools) T_EDIT else T_NONE
            StripGeometry.EVEN_ACTIONS -> if (overlay) T_NONE else {
                val i = EditPanel.stripIndex(x, editSpanL(), editSpanR())
                if (i < 0) T_NONE else { targetIndex = i; T_EDIT_ACT }
            }
            StripGeometry.EVEN_CLEAR -> if (tools) T_CLEAR else T_NONE
            StripGeometry.EVEN_GEAR -> if (tools) T_GEAR else T_NONE
            StripGeometry.EVEN_MIC -> if (tools) T_MIC else T_NONE
            StripGeometry.EVEN_CLIP -> if (tools) T_CLIP else T_NONE
            StripGeometry.EVEN_EMOJI -> T_EMOJI_BTN
            StripGeometry.EVEN_DISMISS -> T_DISMISS
            else -> T_NONE
        }
    }

    private fun fire(t: Int) {
        when (t) {
            T_BURGER -> { feedback.click(Feedback.MODIFIER, this); listener?.onToggleTemplates() }
            T_EDIT -> { feedback.click(Feedback.MODIFIER, this); listener?.onToggleEditPanel() }
            T_CLIP -> { feedback.click(Feedback.MODIFIER, this); listener?.onToggleClipboard() }
            T_MIC -> { feedback.click(Feedback.MODIFIER, this); listener?.onVoiceInput() }
            T_GEAR -> { feedback.click(Feedback.MODIFIER, this); listener?.onStripGear(menuBar && templatesEnabled) }
            T_CLEAR -> { feedback.click(Feedback.MODIFIER, this); listener?.onStripClear() }
            T_EMOJI_BTN -> { feedback.click(Feedback.MODIFIER, this)
                if (translateButton) listener?.onTranslateButton() else listener?.onEmojiButton() }
            T_BUDDY -> { feedback.buddyClick(); listener?.onBuddyTickle() }
            T_DISMISS -> { feedback.click(Feedback.MODIFIER, this); listener?.onDismissKeyboard() }
            T_SEARCH -> { feedback.click(Feedback.MODIFIER, this); listener?.onEmojiSearch() }
            T_PASTE_BTN -> { feedback.click(Feedback.MODIFIER, this); listener?.onSuggestion(SuggestionSet.PASTE_TOKEN) }
            T_PASTE -> { feedback.click(Feedback.MODIFIER, this)
                listener?.onSuggestion(if (pasteImage) SuggestionSet.PASTE_IMAGE_TOKEN else SuggestionSet.PASTE_TOKEN) }
            T_RESTORE -> { feedback.click(Feedback.MODIFIER, this); listener?.onRestoreDeleted() }
            T_EDIT_ACT -> EditPanel.STRIP_ACTIONS.getOrNull(targetIndex)?.let { a ->
                if (!a.needsSelection || editHasSelection) { feedback.click(Feedback.MODIFIER, this); listener?.onStripEdit(a) }
            }
            T_PILL -> tap.up()?.let { feedback.click(Feedback.MODIFIER, this); listener?.onSuggestion(it) }
            T_SLOT, T_EMOJI -> tap.up()?.let { feedback.click(Feedback.MODIFIER, this); listener?.onSuggestion(it) }
        }
    }

    private val tap = SlotTapLatch()
    private var longFired = false
    private val editLongRun = Runnable {
        if (target != T_EDIT || !guardHold(T_EDIT)) return@Runnable
        logHold(T_EDIT)
        longFired = true
        pressed = T_NONE; invalidate()
        feedback.longPress(this)
        listener?.onToggleOneHand()
    }

    /** Menu giữ 😊 strip đang mở (nhận move / nhấc). */
    private var emojiHoldOpen = false
    private val emojiLongRun = Runnable {
        if (target != T_EMOJI_BTN || !guardHold(T_EMOJI_BTN)) return@Runnable
        if (translateButton) {
            // Nút Dịch: chỉ có menu khi có ngôn ngữ chọn nhanh — không mở thì nhấc vẫn là chạm (Dịch).
            if (listener?.onTranslateButtonHold(emojiButtonCx(), 0f, stripPx(), downX, downY) != true) return@Runnable
            logHold(T_EMOJI_BTN)
            longFired = true; emojiHoldOpen = true
            pressed = T_NONE; invalidate()
            return@Runnable
        }
        logHold(T_EMOJI_BTN)
        longFired = true
        pressed = T_NONE; invalidate()
        val cx = emojiButtonCx()
        emojiHoldOpen = listener?.onEmojiButtonHold(cx, 0f, stripPx(), downX, downY) == true
    }

    /**
     * Test: hết giờ giữ lâu của nút đang đè (view trong test không gắn cửa sổ nên postDelayed không chạy) — chạy
     * đúng Runnable mà hẹn giờ sẽ chạy.
     */
    @androidx.annotation.VisibleForTesting
    internal fun longPressForTest() {
        when (target) {
            T_EDIT -> if (oneHandAvailable) editLongRun.run()
            T_EMOJI_BTN -> emojiLongRun.run()
        }
    }

    /** Tâm ngang nút 😊 (px) — cùng công thức [drawExtras]. */
    private fun emojiButtonCx(): Float = if (even()) evenCx(StripGeometry.EVEN_EMOJI) else
        width - dismissPx() - theme.dp(buddyDp) - theme.dp(StripGeometry.EMOJI_W) / 2

    fun onHidden() {
        removeCallbacks(editLongRun); removeCallbacks(emojiLongRun)
        if (emojiHoldOpen) { emojiHoldOpen = false; listener?.onEmojiButtonHoldEnd(true) }
        target = T_NONE; pressed = T_NONE; tap.cancel()
    }

    companion object {
        private const val T_NONE = 0
        private const val T_BURGER = 1
        private const val T_PASTE = 3
        private const val T_SLOT = 4
        private const val T_EMOJI = 5
        private const val T_RESTORE = 6
        private const val T_EDIT = 7
        private const val T_CLIP = 8
        private const val T_PILL = 9
        private const val T_EMOJI_BTN = 10
        private const val T_BUDDY = 11
        private const val T_DISMISS = 12
        private const val T_MIC = 13
        private const val T_SEARCH = 14
        private const val T_PASTE_BTN = 15
        private const val T_EDIT_ACT = 16
        private const val T_GEAR = 17
        private const val T_CLEAR = 18
        /** Bề ngang ô icon con trỏ (sau ô mẫu câu), dp. */
        const val STRIP_TOOL_W = StripGeometry.TOOL_W
        private const val LONG_MS = 450L
        private const val CLIP_W = StripGeometry.CLIP_W
    }
}
