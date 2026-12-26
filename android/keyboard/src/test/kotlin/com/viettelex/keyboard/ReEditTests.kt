package com.viettelex.keyboard

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test

/** Sửa dấu từ đã gõ xong: ⌫ mở lại từ vừa chốt, phím dấu nạp lại từ trước con trỏ. */
class ReEditTests {
    @Before fun setUp() = TestAssets.install()

    private fun session(model: UserLangModel = UserLangModel(), traits: FieldTraits = FieldTraits(),
                        settings: KeyboardSettings = KeyboardSettings()) =
        KeyboardSession(model).also { it.startInput(settings, traits) }

    private fun KeyboardSession.typeKeys(p: TextProxy, keys: String) {
        for (c in keys) handle(when (c) {
            ' ' -> Key.Space
            '<' -> Key.Backspace
            '\n' -> Key.Newline
            '.' -> Key.Text(".")
            else -> Key.Letter(c)
        }, p)
    }

    // MARK: ⌫ mở lại từ

    @Test fun backspaceReopensLastWord() {
        val s = session(); val p = MockProxy()
        s.typeKeys(p, "thays ")
        assertEquals("tháy ", p.text)
        s.typeKeys(p, "<")
        assertEquals("tháy", p.text)
        assertTrue(s.bridge.isComposing)
        s.typeKeys(p, "a")
        assertEquals("thấy", p.text)
        s.typeKeys(p, " ")
        assertEquals("thấy ", p.text)
    }

    @Test fun backspaceReopensAfterPunctuation() {
        val s = session(); val p = MockProxy()
        s.typeKeys(p, "xin chao.<f")
        assertEquals("xin chào", p.text)
    }

    @Test fun reopenMidSentenceKeepsEarlierText() {
        val s = session(); val p = MockProxy()
        s.typeKeys(p, "toi thays <a ")
        assertEquals("toi thấy ", p.text)
    }

    @Test fun screenMismatchDoesNotEdit() {
        val s = session(); val p = MockProxy()
        s.typeKeys(p, "thays ")
        // App tự sửa chữ mà không báo selection.
        p.sb.setLength(0); p.sb.append("khác ")
        s.typeKeys(p, "<")
        assertEquals("khác", p.text)          // ⌫ thường
        assertFalse(s.bridge.isComposing)
        s.typeKeys(p, "n")
        assertEquals("khácn", p.text)
    }

    @Test fun boundaryMissingOnScreenDoesNotEdit() {
        val s = session(); val p = MockProxy()
        s.typeKeys(p, "thays ")
        p.sb.setLength(p.sb.length - 1)       // app nuốt space
        s.typeKeys(p, "<")
        assertEquals("thá", p.text)           // ⌫ thường, không mở lại
        assertFalse(s.bridge.isComposing)
    }

    @Test fun selectionPreventsReopenAndForgets() {
        val s = session(); val p = MockProxy()
        s.typeKeys(p, "thays ")
        p.selection = true
        s.typeKeys(p, "<")
        assertFalse(s.bridge.isComposing)
        p.selection = false
        // Snapshot đã bỏ: ⌫ tiếp không được hồi sinh từ cũ.
        s.typeKeys(p, "<")
        assertFalse(s.bridge.isComposing)
    }

    @Test fun fieldWithoutReEditIsPlainBackspace() {
        val s = session(); val p = MockProxy().also { it.reEdit = false }
        s.typeKeys(p, "thays <a")
        assertEquals("tháya", p.text)
    }

    /** #148: thanh địa chỉ (ô URI — canReEdit false, canReopen true): "go␣⌫s" phải ra "gó". */
    @Test fun uriFieldReopensButDoesNotSeed() {
        val s = session(traits = FieldTraits(urlField = true))
        val p = MockProxy().also { it.reEdit = false; it.reopen = true }
        s.typeKeys(p, "go <s")
        assertEquals("gó", p.text)
        // Seed (phím dấu sau từ có sẵn, không phải từ mình vừa chốt) vẫn TẮT ở ô URI.
        val s2 = session(traits = FieldTraits(urlField = true))
        val p2 = MockProxy().also { it.reEdit = false; it.reopen = true; it.sb.append("viet") }
        s2.typeKeys(p2, "j")
        assertEquals("vietj", p2.text)
    }

    /** Ô URI có tự hoàn tất dạng vùng chọn ngay lúc ⌫: không mở lại (⌫ chỉ làm việc của nó). */
    @Test fun uriFieldSelectionBlocksReopen() {
        val s = session(traits = FieldTraits(urlField = true))
        val p = MockProxy().also { it.reEdit = false; it.reopen = true }
        s.typeKeys(p, "go ")
        p.selection = true
        s.typeKeys(p, "<")
        assertFalse(s.bridge.isComposing)
    }

    @Test fun passthroughFieldIsPlain() {
        val s = session(traits = FieldTraits(passthrough = true)); val p = MockProxy()
        s.typeKeys(p, "thays <a")
        assertEquals("thaysa", p.text)
    }

    @Test fun newlineForgetsLastWord() {
        val s = session(); val p = MockProxy()
        s.typeKeys(p, "thays\n<")
        assertFalse(s.bridge.isComposing)
    }

    @Test fun externalSelectionChangeForgets() {
        val s = session(); val p = MockProxy()
        s.typeKeys(p, "thays ")
        s.externalSelectionChange()
        s.typeKeys(p, "<")
        assertFalse(s.bridge.isComposing)
    }

    /** Khôi phục KHÔNG đổi gì trên màn hình (eager restore đã hiện "google" từ phím thứ 4):
     *  chữ trên màn hình đúng là chữ engine giữ ⇒ ⌫ mở lại từ như mọi từ khác (07/11/2026,
     *  = TelexCore testNoOpRestoreIsReopenable); gõ tiếp vẫn ra chữ thô. */
    @Test fun noOpRestoredWordIsReopened() {
        val s = session(); val p = MockProxy()
        s.typeKeys(p, "google ")
        assertEquals("google ", p.text)
        s.typeKeys(p, "<")
        assertEquals("google", p.text)
        assertTrue(s.bridge.isComposing)
        s.typeKeys(p, "s ")
        assertEquals("googles ", p.text)
    }

    /** Từ chưa có dấu mà engine "khôi phục" y nguyên ("hoc"): ⌫ rồi thêm dấu vẫn sửa được từ đó. */
    @Test fun noOpRestoreThenToneEditsTheWord() {
        val s = session(); val p = MockProxy()
        s.typeKeys(p, "hoc <j")
        assertEquals("học", p.text)
    }

    // MARK: nạp lại từ trước con trỏ

    @Test fun seedAddsToneToWordBeforeCursor() {
        val s = session(); val p = MockProxy()
        p.sb.append("viêt")
        s.typeKeys(p, "j")
        assertEquals("việt", p.text)
        s.typeKeys(p, " ")
        assertEquals("việt ", p.text)
    }

    /** Giống hệt gõ liền "vietj" (Telex: j đặt nặng, không tự thêm mũ). */
    @Test fun seedMatchesFreshTyping() {
        val fresh = MockProxy()
        session().typeKeys(fresh, "vietj")
        val s = session(); val p = MockProxy()
        p.sb.append("viet")
        s.typeKeys(p, "j")
        assertEquals(fresh.text, p.text)
        assertEquals("viẹt", p.text)
    }

    @Test fun seedHornAndCircumflexButNotD() {
        // a/e/o thêm mũ khi còn là tiếng Việt (#169, 29/11/2026 — thay quyết định 26/09/2026
        // "to" + o = "too"); d dính sau từ không bắt đầu bằng d vẫn nối chữ.
        run { val s = session(); val p = MockProxy(); p.sb.append("ban to"); s.typeKeys(p, "o"); assertEquals("ban tô", p.text) }
        run { val s = session(); val p = MockProxy(); p.sb.append("co"); s.typeKeys(p, "d"); assertEquals("cod", p.text) }
        run { val s = session(); val p = MockProxy(); p.sb.append("tu"); s.typeKeys(p, "w"); assertEquals("tư", p.text) }
        run { val s = session(); val p = MockProxy(); p.sb.append("việt"); s.typeKeys(p, "z"); assertEquals("viêt", p.text) }
    }

    /**
     * a e o thêm dấu mũ cho từ liền trước con trỏ khi kết quả còn là tiếng Việt (bình luận
     * 29/11/2026 ở issue #169; thay quyết định 26/09/2026 "to" + o = "too"). d vẫn không nạp lại.
     */
    @Test fun vowelKeysAddTheCircumflexToAVietnameseWord() {
        fun type(keys: String, initial: String, settings: KeyboardSettings = KeyboardSettings()): String {
            val s = session(settings = settings); val p = MockProxy(); p.sb.append(initial)
            s.typeKeys(p, keys); return p.text
        }
        assertEquals("tô", type("o", "to"))
        assertEquals("viêt", type("e", "viet"))           // còn chờ dấu thanh
        assertEquals("việt", type("ej", "viet"))
        assertEquals("thâ", type("a", "tha"))
        assertEquals("mân", type("a", "man"))             // bỏ dấu tự do: với qua phụ âm cuối
        assertEquals("mối", type("o", "mới"))             // móc → mũ như khi gõ liền (lươn + o → luôn)
        assertEquals("dd", type("d", "d"))
        // Không phải tiếng Việt sau khi thêm mũ ⇒ gõ tiếp chữ thường.
        assertEquals("thê", type("e", "the"))
        assertEquals("bloo", type("o", "blo"))
        assertEquals("toa", type("a", "to"))              // phím không đặt được mũ
        // Từ tiếng Anh sửa dở vẫn được trả lại ở ranh giới như khi gõ liền.
        assertEquals("good ", type("od ", "go"))
        assertEquals("too", type("o", "to", KeyboardSettings(vniMode = true)))
    }

    /** Issue #169: `d` dính liền sau từ bắt đầu bằng d gạch đ; sau dấu cách vẫn mở từ mới. */
    @Test fun strokeKeyEditsGluedWordStartingWithD() {
        fun glued(word: String, keys: String, settings: KeyboardSettings = KeyboardSettings()): String {
            val s = session(settings = settings); val p = MockProxy(); p.sb.append(word)
            s.typeKeys(p, keys); return p.text
        }
        assertEquals("đùng", glued("dùng", "d"))
        assertEquals("đúng", glued("dùng", "ds"))
        assertEquals("Đung", glued("Dung", "d"))
        assertEquals("cod", glued("co", "d"))
        assertEquals("band", glued("ban", "d"))
        assertEquals("đúngd", glued("đúng", "d"))
        assertEquals("dùngd", glued("dùng", "d", KeyboardSettings(vniMode = true)))
        assertEquals("dùng đi", glued("dùng ", "ddi"))
    }

    /**
     * Issue #169 (báo lại sau bản sửa đầu): "Bỏ dấu tự do" TẮT thì engine không với `d` cuối từ
     * về chữ d đầu — phím d dính liền vẫn phải gạch đ, cả khi con trỏ đứng sau từ có sẵn lẫn
     * khi từ vừa được ⌫ mở lại.
     */
    @Test fun strokeKeyEditsGluedWordWithFreeMarkingOff() {
        for (spell in listOf(true, false)) {
            val st = KeyboardSettings(freeMarking = false, liveSpellCheck = spell)
            fun glued(word: String, keys: String): String {
                val s = session(settings = st); val p = MockProxy(); p.sb.append(word)
                s.typeKeys(p, keys); return p.text
            }
            assertEquals("đùng", glued("dùng", "d"))
            assertEquals("đúng", glued("dùng", "ds"))
            assertEquals("đường", glued("dường", "d"))
            // `w` khi sửa từ đã gõ xong cũng với ngược qua phụ âm cuối (chế độ chặt).
            assertEquals("đứng", glued("dùng", "dws"))
            assertEquals("dưng", glued("dung", "w"))
            assertEquals("trăng", glued("trang", "w"))
            assertEquals("đường", glued("duong", "dwf"))
            assertEquals("trăng", glued("", "trang <w"))
            assertEquals("trangw", glued("", "trangw"))      // gõ liền mạch: w cuối vẫn là chữ
            assertEquals("Đung", glued("Dung", "d"))
            assertEquals("band", glued("ban", "d"))
            assertEquals("đúngd", glued("đúng", "d"))
            assertEquals("đúng", glued("", "dungf <ds"))     // ⌫ mở lại từ rồi d s
            assertEquals("dad", glued("", "dad"))            // gõ liền mạch: d cuối vẫn là chữ
        }
    }

    /**
     * Mạng xã hội báo lỗi (12/12/2026): gõ "lam lúc ", đặt con trỏ lại sau "lam" rồi gõ dấu ⇒ "lắm".
     * (Khi IME biết con trỏ đã dời — lỗi thật nằm ở SelectionTracker nhận nhầm cú chạm, xem
     * SelectionTrackerTest.staleExpectedPositionDoesNotSwallowALaterTap.)
     */
    @Test fun toneAfterMovingBackToAnEarlierWord() {
        fun at(keys: String): String {
            val s = session(); val p = MockProxy()
            s.typeKeys(p, "lam lucs ")
            val full = p.text
            p.sb.setLength(0); p.sb.append(full.substring(0, 3)); p.after = full.substring(3)
            s.externalSelectionChange()
            s.typeKeys(p, keys); return p.text + p.after
        }
        assertEquals("lắm lúc ", at("ws"))
        assertEquals("lắm lúc ", at("sw"))
        assertEquals("lăm lúc ", at("w"))
        assertEquals("lám lúc ", at("s"))
    }

    @Test fun midWordIsLiteral() {
        val s = session(); val p = MockProxy()
        p.sb.append("viet"); p.after = "nam"
        s.typeKeys(p, "j")
        assertEquals("vietj", p.text)
    }

    // MARK: #209 — phím dấu khi con trỏ GIỮA từ

    /** Con trỏ đặt giữa [word] tại [at] (sau chạm), gõ [keys]; trả (chữ trước con trỏ, chữ sau con trỏ). */
    private fun midWord(word: String, at: Int, keys: String, prefix: String = "", suffix: String = "",
                        settings: KeyboardSettings = KeyboardSettings()): Pair<String, String> {
        val s = session(settings = settings); val p = MockProxy()
        p.sb.append(prefix + word.substring(0, at)); p.after = word.substring(at) + suffix
        s.externalSelectionChange()
        s.typeKeys(p, keys)
        return p.text to (p.after ?: "")
    }

    @Test fun midWordToneAppliesToWholeWord() {
        assertEquals("đáu" to "", midWord("đau", 2, "s"))
        assertEquals("đáu" to "", midWord("đau", 1, "s"))
        assertEquals("tôi đáu" to " lắm", midWord("đau", 2, "s", prefix = "tôi ", suffix = " lắm"))
        assertEquals("đau" to ".", midWord("đáu", 2, "z", suffix = "."))      // z gỡ dấu
        assertEquals("đạu" to "", midWord("đáu", 2, "j"))                     // đổi dấu
    }

    @Test fun midWordHornMark() {
        assertEquals("tương" to "", midWord("tuong", 2, "w"))
        assertEquals("tương" to "", midWord("tuong", 2, "w", settings = KeyboardSettings(freeMarking = false)))
    }

    @Test fun midWordCaretGoesToWordEndAndKeepsEditing() {
        val s = session(); val p = MockProxy()
        p.sb.append("đa"); p.after = "u nhé"
        s.externalSelectionChange()
        s.typeKeys(p, "s")
        assertEquals("đáu", p.text); assertEquals(" nhé", p.after)
        assertTrue(s.bridge.isComposing)
        s.typeKeys(p, "j")                                    // phím dấu kế: vẫn sửa cả từ
        assertEquals("đạu", p.text)
        s.typeKeys(p, " ")
        assertEquals("đạu ", p.text); assertEquals(" nhé", p.after)
    }

    @Test fun midWordVniDigit() {
        val s = session(settings = KeyboardSettings(vniMode = true)); val p = MockProxy()
        p.sb.append("đa"); p.after = "u"
        s.externalSelectionChange()
        s.handle(Key.Text("1"), p)                            // hàng số VNI
        assertEquals("đáu", p.text); assertEquals("", p.after)
    }

    /** VNI: gõ phím số [digit] với con trỏ giữa [word] tại [at]; trả (chữ trước, chữ sau con trỏ). */
    private fun midWordVni(word: String, at: Int, digit: Char): Pair<String, String> {
        val s = session(settings = KeyboardSettings(vniMode = true)); val p = MockProxy()
        p.sb.append(word.substring(0, at)); p.after = word.substring(at)
        s.externalSelectionChange()
        s.handle(Key.Text(digit.toString()), p)
        return p.text to (p.after ?: "")
    }

    @Test fun midWordVniCircumflexAndStroke() {
        assertEquals("đâu" to "", midWordVni("đau", 2, '6'))     // 6 (mũ) giữa từ
        assertEquals("tiên" to "", midWordVni("tien", 2, '6'))
        assertEquals("đau" to "", midWordVni("dau", 2, '9'))     // 9 (đ): từ bắt đầu bằng d
        assertEquals("đau" to "", midWordVni("dau", 1, '9'))
        assertEquals("u", midWordVni("đau", 2, '9').second)     // không có d để gạch ⇒ không sửa
        assertEquals("ng", midWordVni("bng", 1, '6').second)    // không phải tiếng Việt ⇒ không sửa
        // Cuối từ: 6 / 9 vẫn là số như cũ.
        for (d in listOf('6', '9')) {
            val s = session(settings = KeyboardSettings(vniMode = true)); val p = MockProxy()
            p.sb.append("dau")
            s.externalSelectionChange()
            assertFalse(s.bridge.vniDigit(d, p))
            assertEquals("dau", p.text)
        }
    }

    @Test fun midWordCircumflexNeedsSameVowelBeforeCaret() {
        assertEquals("đâu" to "", midWord("đau", 2, "a"))
        assertEquals("tiên" to "", midWord("tien", 3, "e"))
        assertEquals("bông" to "", midWord("bong", 2, "o"))
        assertEquals("tôi đâu" to " nhé", midWord("đau", 2, "a", prefix = "tôi ", suffix = " nhé"))
        assertEquals("ĐÂU" to "", midWord("ĐAU", 2, "A"))
        assertEquals("đấu" to "", midWord("đáu", 2, "a"))                    // "á" tính là a
        // Chữ ngay trước con trỏ không phải nguyên âm đó ⇒ chèn chữ như cũ.
        assertEquals("hoa" to "ng", midWord("hong", 2, "a"))
        assertEquals("đa" to "au", midWord("đau", 1, "a"))
        assertEquals("tie" to "n", midWord("tin", 2, "e"))
    }

    @Test fun midWordCircumflexKeepsEditing() {
        assertEquals("đấu" to " nhé", midWord("đau", 2, "as", suffix = " nhé"))
        assertEquals("đâu " to " nhé", midWord("đau", 2, "a ", suffix = " nhé"))
    }

    @Test fun midWordStrokeOnlyAfterInitialD() {
        assertEquals("đau" to "", midWord("dau", 1, "d"))
        assertEquals("Đau" to "", midWord("Dau", 1, "D"))
        assertEquals("đáu" to "", midWord("dau", 1, "ds"))                   // engine giữ từ, sửa tiếp
        assertEquals("tôi đau" to " lắm", midWord("dau", 1, "d", prefix = "tôi ", suffix = " lắm"))
        // Phần trước con trỏ không đúng là "d" ⇒ chèn chữ như cũ.
        assertEquals("dud" to "ng", midWord("dung", 2, "d"))
        assertEquals("bd" to "an", midWord("ban", 1, "d"))
        // Cuối từ không đổi: "d|" + d vẫn là "dd" (gạch đ cuối từ cần từ ≥ 2 chữ, #169).
        val s = session(); val p = MockProxy()
        p.sb.append("d")
        s.typeKeys(p, "d")
        assertEquals("dd", p.text)
    }

    @Test fun midWordPlainLetterInserts() {
        assertEquals("đan" to "u", midWord("đau", 2, "n"))
        assertEquals("ta" to "o", midWord("to", 1, "a"))     // a/e/o giữa từ = chữ chèn thêm
    }

    @Test fun midWordInvalidSyllableIsLiteral() {
        assertEquals("vietj" to "nam", midWord("vietnam", 4, "j"))      // không phải một âm tiết
        assertEquals("strs" to "eet", midWord("street", 3, "s"))        // từ tiếng Anh
        assertEquals("đas" to "u3", midWord("đau3", 2, "s"))            // dính chữ số
        assertEquals("gmas" to "il.com", midWord("gmail.com", 3, "s"))  // dính địa chỉ
    }

    @Test fun midWordRespectsExclusions() {
        val s = session(); val p = MockProxy()
        p.sb.append("đa"); p.after = "u"; p.reEdit = false          // ô URI / TYPE_NULL / key event
        s.externalSelectionChange()
        s.typeKeys(p, "s")
        assertEquals("đas", p.text); assertEquals("u", p.after)
        val s2 = session(); val p2 = MockProxy()
        p2.sb.append("đa"); p2.after = "u"; p2.selection = true
        s2.externalSelectionChange()
        s2.typeKeys(p2, "s")
        assertEquals("u", p2.after)
        val s3 = session(settings = KeyboardSettings(reEditWords = false)); val p3 = MockProxy()
        p3.sb.append("đa"); p3.after = "u"
        s3.externalSelectionChange()
        s3.typeKeys(p3, "s")
        assertEquals("đas", p3.text); assertEquals("u", p3.after)
    }

    @Test fun midWordKeyHelper() {
        assertTrue(ReEdit.isMidWordKey('s', "đa"))
        assertTrue(ReEdit.isMidWordKey('a', "đá"))
        assertTrue(ReEdit.isMidWordKey('A', "ĐA"))
        assertFalse(ReEdit.isMidWordKey('a', "đâ"))       // mũ rồi: không tính là a
        assertFalse(ReEdit.isMidWordKey('a', "ho"))
        assertTrue(ReEdit.isMidWordKey('d', "d"))
        assertFalse(ReEdit.isMidWordKey('d', "du"))
        assertTrue(ReEdit.isMidWordKey('6', "b", vni = true))
        assertTrue(ReEdit.isMidWordKey('9', "da", vni = true))
        assertFalse(ReEdit.isMidWordKey('9', "ba", vni = true))
        assertFalse(ReEdit.isMidWordKey('n', "đa"))
    }

    @Test fun leadingWordHelper() {
        assertEquals("u", ReEdit.leadingWord("u nhé"))
        assertEquals("u", ReEdit.leadingWord("u."))
        assertNull(ReEdit.leadingWord(" u"))
        assertNull(ReEdit.leadingWord("u3"))
        assertNull(ReEdit.leadingWord("il.com"))
        assertNull(ReEdit.leadingWord("a".repeat(ReEdit.MAX_WORD + 1)))
    }

    @Test fun caretAtWordStartInserts() {
        assertEquals("s" to "au", midWord("au", 0, "s"))
    }

    @Test fun endOfWordToneStillWorks() {
        assertEquals("đáu" to "", midWord("đau", 3, "s"))
        assertEquals("đáu" to " nhé", midWord("đau", 3, "s", suffix = " nhé"))
    }

    @Test fun unreadableAfterIsLiteral() {
        val s = session(); val p = MockProxy()
        p.sb.append("viet"); p.after = null
        s.typeKeys(p, "j")
        assertEquals("vietj", p.text)
    }

    @Test fun nonTransformKeyIsLiteral() {
        val s = session(); val p = MockProxy()
        p.sb.append("viet")
        s.typeKeys(p, "n")
        assertEquals("vietn", p.text)
    }

    @Test fun keyThatDoesNotTransformIsLiteral() {
        val s = session(); val p = MockProxy()
        p.sb.append("ban")                    // "band": d không có gì để lặp
        s.typeKeys(p, "d")
        assertEquals("band", p.text)
    }

    @Test fun seedSkipsGluedTokens() {
        for (ctx in listOf("mp3a", "gmail.com", "a_viet")) {
            val s = session(); val p = MockProxy()
            p.sb.append(ctx)
            s.typeKeys(p, "s")
            assertEquals(ctx + "s", p.text)
        }
    }

    @Test fun seedSkippedWithSelectionOrWithoutReEdit() {
        run { val s = session(); val p = MockProxy(); p.sb.append("viet"); p.selection = true
            s.typeKeys(p, "j"); assertEquals("vietj", p.text) }
        run { val s = session(); val p = MockProxy().also { it.reEdit = false }; p.sb.append("viet")
            s.typeKeys(p, "j"); assertEquals("vietj", p.text) }
        run { val s = session(traits = FieldTraits(passthrough = true)); val p = MockProxy(); p.sb.append("viet")
            s.typeKeys(p, "j"); assertEquals("vietj", p.text) }
    }

    @Test fun nullContextIsLiteral() {
        val s = session()
        val p = object : TextProxy {
            val sb = StringBuilder("viet")
            override val isSecure = false
            override fun insertText(text: String) { sb.append(text) }
            override fun deleteCodePoints(count: Int) { repeat(count) { sb.setLength(sb.length - 1) } }
            override fun deleteBackward() = deleteCodePoints(1)
            override fun contextBeforeInput(): String? = null
            override val canReEdit = true
            override fun contextAfterInput() = ""
        }
        s.handle(Key.Letter('j'), p)
        assertEquals("vietj", p.sb.toString())
    }

    // MARK: học từ

    @Test fun reopenAndRecommitLearnsOnce() {
        val m = UserLangModel(); val s = session(m); val p = MockProxy()
        val base = m.count("việt")
        s.typeKeys(p, "vieetj ")
        assertEquals(base + 1, m.count("việt"))
        s.typeKeys(p, "< ")
        assertEquals("việt ", p.text)
        assertEquals(base + 1, m.count("việt"))
    }

    @Test fun correctedWordReplacesWrongLearning() {
        val m = UserLangModel(); val s = session(m); val p = MockProxy()
        val wrong = m.count("tháy"); val right = m.count("thấy")
        s.typeKeys(p, "thays ")
        assertEquals(wrong + 1, m.count("tháy"))
        s.typeKeys(p, "<a ")
        assertEquals("thấy ", p.text)
        assertEquals(wrong, m.count("tháy"))
        assertEquals(right + 1, m.count("thấy"))
    }

    @Test fun reopenKeepsBigramContext() {
        val m = UserLangModel(); val s = session(m); val p = MockProxy()
        val base = m.count("chào")
        s.typeKeys(p, "xin chaof ")
        repeat(3) { s.typeKeys(p, "< ") }     // mở lại "chào" rồi chốt lại, 3 lần
        assertEquals("xin chào ", p.text)
        assertEquals(base + 1, m.count("chào"))
        // Ngữ cảnh khôi phục đúng "xin": bigram xin→chào vẫn còn.
        assertTrue("chào" in m.nextWords("xin", null, 24))
    }

    @Test fun retractRemovesCounts() {
        val m = UserLangModel()
        val l = m.record("việt", null)
        assertTrue(l != null)
        m.retract(l!!)
        assertEquals(0, m.count("việt"))
        assertNull(m.record("a1", null))      // không learnable ⇒ không biên nhận
    }

    @Test fun toggleOffDisablesReopenAndSeed() {
        val off = KeyboardSettings(reEditWords = false)
        run {   // ⌫ sau dấu cách chỉ xoá dấu cách, a gõ thành chữ mới
            val s = session(settings = off); val p = MockProxy()
            s.typeKeys(p, "thays <a"); assertEquals("tháya", p.text)
        }
        run {
            val s = session(settings = off); val p = MockProxy(); p.sb.append("xin chao")
            s.typeKeys(p, "f"); assertEquals("xin chaof", p.text)
        }
        assertTrue(KeyboardSettings().reEditWords)   // mặc định BẬT
    }

    /** ⌫ vào chữ đã chốt / dòng mới: từ Anh đứng trước không còn quyết từ sau (như macOS, Windows). */
    @Test fun englishContextEndsAtBackspaceAndEnter() {
        fun typed(keys: String): String {
            val s = session(); val p = MockProxy()
            s.typeKeys(p, keys)
            return p.text
        }
        assertEquals("he is ", typed("he is "))
        assertEquals("he is ", typed("he i<is "))           // ⌫ trong từ đang gõ: ngữ cảnh còn nguyên
        assertEquals("tôi án ", typed("tooi an d<<s "))
        run {   // "_" gõ nhầm rồi xoá: từ sau không còn dính vào đâu
            val s = session(); val p = MockProxy()
            s.handle(Key.Text("_"), p); s.typeKeys(p, "<vaf ")
            assertEquals("và ", p.text)
        }
        assertEquals("he\ní ", typed("he\nis "))
        assertEquals("he \ní ", typed("he \nis "))
        val s = session(); val p = MockProxy()
        s.typeKeys(p, "he "); s.commitComposing(p); p.sb.append("\n")   // Enter đi thẳng tới app
        s.typeKeys(p, "is ")
        assertEquals("he \ní ", p.text)
    }
}
