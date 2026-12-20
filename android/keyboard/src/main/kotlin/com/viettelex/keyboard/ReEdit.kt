package com.viettelex.keyboard

/**
 * Hàm thuần cho SỬA LẠI từ đã gõ xong (port ý tưởng macOS `tryReopenLastCommit` /
 * `tryReEditWord`). Mọi nghi ngờ ⇒ không làm: sửa sai chữ user không yêu cầu tệ hơn
 * nhiều so với gõ literal.
 */
object ReEdit {
    /** Từ dài hơn một âm tiết thì engine cũng từ chối seed — đọc thêm vô ích. */
    const val MAX_WORD = 12

    /**
     * Phím được phép NẠP LẠI từ trước con trỏ: dấu thanh s f r x j z và móc w. a/e/o đi
     * riêng qua [isVowelKey] (chỉ khi kết quả còn là tiếng Việt); `d` qua [isStrokeKey].
     */
    fun isTransformKey(ch: Char, vni: Boolean = false): Boolean =
        if (vni) when (ch) {
            // VNI ≙ Telex: 1–5 thanh, 0 huỷ thanh, 7/8 móc/trăng (≙ w). KHÔNG 6/9 (≙ a e o d) —
            // hai phím đó chỉ sửa khi con trỏ GIỮA từ (#209, [isMidWordKey]).
            '1', '2', '3', '4', '5', '0', '7', '8' -> true
            else -> false
        } else when (ch.lowercaseChar()) {
            's', 'f', 'r', 'x', 'j', 'z', 'w' -> true
            else -> false
        }

    /**
     * a / e / o (Telex) ngay sau một từ đã gõ xong: phím thêm dấu mũ cho từ đó ("to" + o → "tô",
     * "man" + a → "mân") — nhưng CHỈ khi kết quả còn là tiếng Việt (xem `trySeed`,
     * `vietnameseOnly`). Bình luận 29/11/2026 ở issue #169; thay quyết định 26/09/2026
     * ("to" + o = "too"). Từ tiếng Anh gõ tiếp vẫn được tự khôi phục ở ranh giới như khi gõ liền.
     */
    fun isVowelKey(ch: Char, vni: Boolean = false): Boolean =
        !vni && when (ch) {
            'a', 'e', 'o', 'A', 'E', 'O' -> true
            else -> false
        }

    /**
     * Phím `d` (Telex) khi con trỏ DÍNH LIỀN sau một từ bắt đầu bằng d: gạch đ cho từ đó
     * ("dùng|" + d → "đùng", issue #169). Không ai mở từ mới dính vào từ trước nên, khác
     * a/e/o, phím này gần như chắc chắn là sửa; sau dấu cách `d` vẫn mở từ mới ("dùng đi").
     */
    fun isStrokeKey(ch: Char, word: String, vni: Boolean = false): Boolean =
        !vni && (ch == 'd' || ch == 'D') && word.length >= 2 && (word[0] == 'd' || word[0] == 'D')

    /**
     * #209: phím được SỬA từ khi con trỏ nằm GIỮA từ; [head] = phần từ trước con trỏ. Dấu thanh / móc
     * ([isTransformKey]) luôn được. Telex a / e / o: chỉ khi chữ NGAY TRƯỚC con trỏ là đúng nguyên âm đó
     * (bỏ qua dấu thanh và hoa/thường — "á" tính là a): "đa|u" + a → "đâu", "tie|n" + e → "tiên",
     * "bo|ng" + o → "bông"; "ho|ng" + a, "đ|au" + a vẫn chèn chữ. Telex d: chỉ khi [head] đúng là "d"
     * ("d|au" + d → "đau"). VNI: 6 (mũ) được, 9 (đ) khi từ bắt đầu bằng d. Điều kiện âm tiết (cả từ,
     * kết quả) vẫn ở `seedMidWord`. Song sinh iOS EngineBridge.midWordReEditApplies.
     */
    fun isMidWordKey(ch: Char, head: String, vni: Boolean = false): Boolean {
        if (head.isEmpty()) return false
        if (isTransformKey(ch, vni)) return true
        if (vni) return ch == '6' || (ch == '9' && (head[0] == 'd' || head[0] == 'D'))
        if (ch == 'd' || ch == 'D') return head == "d" || head == "D"
        if (!isVowelKey(ch)) return false
        val row = TONED_VOWELS[ch.lowercaseChar()] ?: return false
        return head[head.length - 1].lowercaseChar() in row
    }

    /** #209: phím gạch đ khi con trỏ giữa từ (Telex d, VNI 9) — kết quả tính thẳng d → đ, không qua engine. */
    fun isMidWordStrokeKey(ch: Char, vni: Boolean = false): Boolean =
        if (vni) ch == '9' else ch == 'd' || ch == 'D'

    /** Nguyên âm a / e / o cùng 5 dấu thanh (chữ thường, dựng sẵn). */
    private val TONED_VOWELS = mapOf('a' to "aàáảãạ", 'e' to "eèéẻẽẹ", 'o' to "oòóỏõọ")

    /**
     * Từ (toàn chữ cái) ngay trước con trỏ trong [before]; null nếu không có, dài quá
     * [MAX_WORD], hoặc dính vào thứ không phải từ tiếng Việt đứng riêng (chữ số, `@ . _ - /`…:
     * "mp3", "gmail.com", "a_b").
     */
    fun trailingWord(before: String): String? {
        var start = before.length
        var n = 0
        while (start > 0) {
            val cp = before.codePointBefore(start)
            if (!Character.isLetter(cp)) break
            start -= Character.charCount(cp)
            if (++n > MAX_WORD) return null
        }
        if (n == 0) return null
        if (start > 0) {
            val prev = before.codePointBefore(start)
            if (Character.isLetterOrDigit(prev) || prev in GLUE) return null
        }
        return before.substring(start)
    }

    /**
     * Phần còn lại của từ (toàn chữ cái) ngay SAU con trỏ trong [after] (#209, con trỏ giữa từ); null nếu
     * không có, dài quá [MAX_WORD], hoặc dính tiếp vào chữ số / ký tự nối rồi chữ ("đau3", "dau.com",
     * "a_b"). Dấu câu cuối câu ("đau.", "đau,") thì được.
     */
    fun leadingWord(after: String): String? {
        var end = 0
        var n = 0
        while (end < after.length) {
            val cp = after.codePointAt(end)
            if (!Character.isLetter(cp)) break
            end += Character.charCount(cp)
            if (++n > MAX_WORD) return null
        }
        if (n == 0) return null
        if (end < after.length) {
            val next = after.codePointAt(end)
            if (Character.isDigit(next)) return null
            if (next in GLUE) {
                val k = end + Character.charCount(next)
                if (k < after.length && Character.isLetterOrDigit(after.codePointAt(k))) return null
            }
        }
        return after.substring(0, end)
    }

    /** Ký tự ngay sau con trỏ không phải chữ/số (hoặc cuối ô) — tức con trỏ ở CUỐI từ. */
    fun atWordEnd(after: String): Boolean =
        after.isEmpty() || !Character.isLetterOrDigit(after.codePointAt(0))

    /**
     * [before] (chữ trước con trỏ, TRƯỚC khi ⌫ xoá) kết thúc bằng đúng [word] + MỘT ký tự
     * ranh giới (không phải chữ/số) — thứ ⌫ sắp xoá.
     */
    fun endsWithWordThenBoundary(before: String, word: String): Boolean {
        if (word.isEmpty() || before.isEmpty()) return false
        val last = before.codePointBefore(before.length)
        if (Character.isLetterOrDigit(last)) return false
        val head = before.substring(0, before.length - Character.charCount(last))
        return head.endsWith(word)
    }

    /**
     * Ngữ cảnh (từ trước, từ trước nữa) của mẩu từ [word] nằm cuối [before] — gõ tiếp một từ cũ (⌫ lùi vào
     * chữ rồi gõ lại, #191 "học" ⌫ c) phải có ngữ cảnh như gõ liền. Chỉ nhận từ cách nhau đúng MỘT dấu cách;
     * dấu câu, xuống dòng, chữ số… cắt ngữ cảnh (null) như lúc gõ. Song sinh iOS CompositionSync.contextBefore.
     */
    fun contextBefore(before: String, word: String): Pair<String?, String?> {
        if (word.isEmpty() || !before.endsWith(word)) return null to null
        val head = before.substring(0, before.length - word.length)
        val p1 = wordBeforeSpace(head) ?: return null to null
        return p1 to wordBeforeSpace(head.substring(0, head.length - 1 - p1.length))
    }

    /**
     * Ngữ cảnh (từ trước, từ trước nữa) tại con trỏ sau khi ⌫ xoá ngoài từ đang soạn: [before] kết thúc bằng
     * một từ (có hoặc không có MỘT dấu cách theo sau) ⇒ từ đó là "từ trước". Luật cắt như [contextBefore].
     * Song sinh iOS CompositionSync.contextAtCaret.
     */
    fun contextAtCaret(before: String): Pair<String?, String?> {
        val head = if (before.endsWith(" ")) before else "$before "
        val p1 = wordBeforeSpace(head) ?: return null to null
        return p1 to wordBeforeSpace(head.substring(0, head.length - 1 - p1.length))
    }

    private fun wordBeforeSpace(s: String): String? =
        if (s.length < 2 || s[s.length - 1] != ' ') null else trailingWord(s.substring(0, s.length - 1))

    private val GLUE = "@._-/\\#&=+%~:".map { it.code }.toSet()
}
