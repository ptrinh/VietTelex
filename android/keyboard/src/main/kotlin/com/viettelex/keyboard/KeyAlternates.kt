package com.viettelex.keyboard

import kotlin.math.hypot

/**
 * Giữ phím chữ để ra ký tự phụ (issue #98, kiểu bàn phím Android gốc): hàng trên q…p → 1…0, hàng 2–3 →
 * ký hiệu. Phần THUẦN, bản Swift song sinh iOS/Keyboard/KeyAlternates.swift — sửa ở đây thì
 * sửa y hệt bên kia (bảng khớp fixture chung iOS/KeyboardTests/Fixtures/key-alternates.txt).
 *
 * Bảng ký hiệu của bàn phím Android gốc tiếng Anh (a@ s# … m?), đổi 3 phím cho tiếng Việt: d → $, c → %,
 * b → / (tiếng Việt ít dùng ' và ;, hay dùng % và / — ngày tháng, link; ₫ nằm ở giữ "$" trên bàn 123).
 * Không trùng ký tự nào giữa các phím.
 *
 * Giữ phím "," hàng đáy (bàn chữ) ra "." như bàn phím Android gốc — bật khi có ÍT NHẤT một công tắc giữ phím
 * đang có hiệu lực (số khi hàng số tắt, hoặc ký hiệu), tức [map] không rỗng. "." chốt từ đang
 * gõ y như ",". Riêng Android: "," đã có giữ lâu = gõ giọng nói (khi có IME giọng nói) ⇒ giữ
 * nguyên hành động đó, không ra "." ([commaHold]).
 */
object KeyAlternates {
    val digits: Map<Char, String> = "qwertyuiop".toList().zip("1234567890".map { it.toString() }).toMap()
    val symbols: Map<Char, String> = linkedMapOf(
        'a' to "@", 's' to "#", 'd' to "\$", 'f' to "_", 'g' to "&", 'h' to "-", 'j' to "+", 'k' to "(", 'l' to ")",
        'z' to "*", 'x' to "\"", 'c' to "%", 'v' to ":", 'b' to "/", 'n' to "!", 'm' to "?",
    )

    /** Giữ bao lâu thì thành ký tự phụ — ngắn hơn giữ ⌫/😊 (450–500 ms), dài hơn trackpad (300 ms). */
    const val HOLD_MS = 380L
    /** Ngón trôi quá ngần này (dp) trước khi đủ giờ ⇒ không phải giữ (vuốt / trượt). */
    const val SLOP_DP = 10f

    /**
     * Bảng đang dùng. Hàng số bật ⇒ bỏ số (đã có phím riêng). TalkBack/touch exploration:
     * giữ phím là cử chỉ của trình đọc ⇒ tắt hết. Rỗng ⇒ không hẹn giờ, không vẽ nhãn.
     */
    fun map(numbers: Boolean, symbols: Boolean, numberRow: Boolean, accessibility: Boolean = false): Map<Char, String> {
        if (accessibility) return emptyMap()
        val m = LinkedHashMap<Char, String>()
        if (numbers && !numberRow) m.putAll(digits)
        if (symbols) m.putAll(this.symbols)
        return m
    }

    /**
     * Bảng cho "Giữ Shift để gõ số và ký hiệu" ([ShiftHold]): cùng ký tự với [map], nhưng số
     * q…p vẫn có khi hàng số bật (nhất quán — giữ ⇧ + q luôn ra 1). Tắt / TalkBack ⇒ rỗng.
     */
    fun shiftMap(enabled: Boolean, numbers: Boolean, symbols: Boolean, numberRow: Boolean, accessibility: Boolean = false): Map<Char, String> =
        if (!enabled) emptyMap()
        else map(numbers || numberRow, symbols, numberRow = false, accessibility = accessibility)

    /**
     * "Vuốt phím xuống ra ký tự phụ" (mặc định TẮT): cùng ký tự với giữ phím, không phải chờ
     * [HOLD_MS]. Gõ vuốt bật ⇒ tắt (kéo xuống từ một phím là đầu một nét vuốt — không phân biệt
     * được); bảng rỗng (TalkBack, hai công tắc giữ phím đều tắt) ⇒ tắt. Giống iOS.
     */
    fun flickDownEnabled(setting: Boolean, swipeTyping: Boolean, alternates: Map<Char, String>) =
        setting && !swipeTyping && alternates.isNotEmpty()
    /**
     * Cùng công tắc: phím HÀNG CHỮ TRÊN CÙNG vuốt thẳng LÊN (ra khỏi vùng phím, cử chỉ
     * [KeyCommandGesture]) cũng ra ký tự phụ. Phía trên không còn phím chữ nào nên không lẫn với
     * gõ vuốt ⇒ dùng được cả khi Gõ vuốt bật. Giống iOS.
     */
    fun flickUpEnabled(setting: Boolean, alternates: Map<Char, String>) = setting && alternates.isNotEmpty()
    /**
     * Phím có nằm ở hàng trên cùng của vùng phím không (đỉnh phím cách đỉnh vùng phím chưa tới
     * nửa chiều cao phím). Hàng số bật ⇒ hàng chữ không còn là hàng trên cùng.
     */
    fun isTopRow(keyTop: Float, keyHeight: Float, keyAreaTop: Float) =
        keyHeight > 0f && keyTop - keyAreaTop < keyHeight / 2
    /** Quãng kéo xuống tối thiểu (dp) — hơn nửa chiều cao phím: ngón trôi lúc gõ nhanh không dính. */
    const val FLICK_DOWN_DP = 24f
    /** Nhấc tay: vuốt THẲNG xuống — đủ quãng và dọc gấp đôi ngang (kéo chéo sang hàng dưới không tính). */
    fun isFlickDown(dx: Float, dy: Float) = dy >= FLICK_DOWN_DP && dy >= 2 * kotlin.math.abs(dx)
    /**
     * Ngón còn trên phím: ô xem trước phải hiện gì lúc này — ký tự phụ khi quãng kéo đã là một
     * cú vuốt xuống (nhấc tay bây giờ sẽ ra ký tự phụ), null = vẫn là chữ của phím. Cùng điều
     * kiện với lúc nhấc tay ([isFlickDown]) nên thấy gì là ra đó. Giống iOS.
     */
    fun flickPreview(enabled: Boolean, alt: String?, dx: Float, dy: Float): String? =
        if (enabled && alt != null && isFlickDown(dx, dy)) alt else null

    /**
     * Cùng công tắc: phím "," / "." cạnh dấu cách (hàng đáy bàn chữ) vuốt thẳng XUỐNG ra dấu còn
     * lại của cặp. Phía dưới không còn phím nào và phím dấu câu không mở đầu nét gõ vuốt ⇒ dùng
     * được cả khi Gõ vuốt bật. null = phím khác / đang tắt. Giống iOS.
     */
    fun punctFlick(key: String, setting: Boolean, alternates: Map<Char, String>): String? =
        if (!setting || alternates.isEmpty()) null
        else when (key) { "," -> "."; "." -> ","; else -> null }
    /** Quãng kéo xuống của phím dấu câu hàng đáy (dp) — ngắn hơn phím chữ: phím sát mép dưới màn hình. */
    const val PUNCT_FLICK_DP = 16f
    fun isPunctFlick(dx: Float, dy: Float) = dy >= PUNCT_FLICK_DP && dy >= 2 * kotlin.math.abs(dx)

    /** Ký tự phụ của phím "," hàng đáy. */
    const val COMMA_ALT = "."

    /** Giữ "," ra "." khi bảng ký tự phụ không rỗng — trừ khi "," đang là phím giọng nói. */
    fun commaHold(alternates: Map<Char, String>, voiceAvailable: Boolean) = alternates.isNotEmpty() && !voiceAvailable

    /**
     * Giữ "," đủ giờ: đổi phím đang chờ chốt thành "." — vẫn chốt lúc nhấc / khi ngón khác chạm
     * (cùng đường với ","). false nếu "," đã chốt rồi (ngón khác chạm trước khi đủ giờ).
     */
    fun holdComma(commits: KeyCommitQueue, key: Any, fire: (String) -> () -> Unit): Boolean {
        if (!commits.isArmed(key)) return false
        commits.disarm(key)
        commits.arm(key, fire(COMMA_ALT))
        return true
    }

    /** Công tắc số chỉ có nghĩa (và chỉ hiện trong app) khi hàng phím số TẮT. */
    fun numbersSettingVisible(numberRow: Boolean) = !numberRow

    /**
     * Theo dõi MỘT ngón đang giữ phím có ký tự phụ (toạ độ dp). Không đồng hồ bên trong: view
     * hẹn giờ [HOLD_MS] rồi gọi [fire]; mọi huỷ (trôi, ngón khác, thành vuốt) đi qua đây.
     */
    class Hold(val alt: String, private val x0: Float, private val y0: Float) {
        var fired = false; private set
        var cancelled = false; private set

        /** Ngón di chuyển; true nếu vừa huỷ vì trôi quá slop (trước khi bắn). */
        fun move(x: Float, y: Float): Boolean {
            if (fired || cancelled) return false
            if (hypot(x - x0, y - y0) > SLOP_DP) { cancelled = true; return true }
            return false
        }
        fun cancel() { if (!fired) cancelled = true }
        /** Hết giờ: true nếu thành ký tự phụ (chưa huỷ). */
        fun fire(): Boolean {
            if (fired || cancelled) return false
            fired = true
            return true
        }
        /** Nhấc tay: ký tự phụ phải chèn (thay chữ đã chèn lúc chạm), null = chạm thường. */
        val commit: String? get() = if (fired) alt else null
    }
}
