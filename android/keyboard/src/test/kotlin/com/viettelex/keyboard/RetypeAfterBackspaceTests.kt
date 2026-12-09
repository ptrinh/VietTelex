package com.viettelex.keyboard

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test

/**
 * #191: muốn "học sinh" — gõ "học", ⌫ một chữ ("họ"), gõ lại "c" ⇒ phải như gõ liền: "c" nối vào "họ" (không
 * thành từ mới), ngữ cảnh từ trước giữ nguyên, sau dấu cách vẫn gợi ý "sinh". Song sinh iOS
 * RetypeAfterBackspace (FeatureRegressionTests.swift) + CompositionSyncTests.testContextBefore.
 */
class RetypeAfterBackspaceTests {
    @Before fun setUp() = TestAssets.install()

    private fun session(): Pair<KeyboardSession, MockProxy> {
        val s = KeyboardSession(UserLangModel(), null) { 1_000_000L }
        s.startInput(KeyboardSettings(), FieldTraits())
        return s to MockProxy()
    }

    /** ' ' dấu cách, '<' ⌫, còn lại phím chữ. */
    private fun type(s: KeyboardSession, p: MockProxy, keys: String) {
        for (c in keys) s.handle(when (c) { ' ' -> Key.Space; '<' -> Key.Backspace; else -> Key.Letter(c) }, p)
    }

    private fun words(set: SuggestionSet) = listOfNotNull(set.word, set.word2) + set.moreWords

    /** Gõ liền "chúng học" (đối chứng): gợi ý đang gõ + từ kế tiếp sau dấu cách. */
    private fun straight(): Pair<SuggestionSet, SuggestionSet> {
        val (s, p) = session()
        type(s, p, "chungs hocj")
        val composing = s.suggestionsNow(p)!!
        type(s, p, " ")
        return composing to s.suggestionsNow(p)!!
    }

    /** Chạm gợi ý "học" (chèn "học ") rồi ⌫ ⌫ + "c": từ đang soạn "học", ngữ cảnh "chúng" như gõ liền. */
    @Test fun acceptedSuggestionThenRetype() {
        val (ref, refNext) = straight()
        val (s, p) = session()
        type(s, p, "chungs hoc")
        s.acceptSuggestion("học", p)
        assertEquals("chúng học ", p.text)
        type(s, p, "<<")
        assertEquals("chúng họ", p.text)
        type(s, p, "c")
        assertEquals("chúng học", p.text)
        assertEquals("học", s.bridge.composedWord)                    // nối vào "họ", không phải từ mới "c"
        assertEquals(words(ref), words(s.suggestionsNow(p)!!))       // cùng ngữ cảnh "chúng" như gõ liền
        type(s, p, " ")
        assertEquals("chúng học ", p.text)
        val next = s.suggestionsNow(p)!!.nextWords
        assertTrue(next.toString(), "sinh" in next)
        assertEquals(refNext.nextWords, next)
    }

    /** Con trỏ vừa tới cuối một mẩu từ có sẵn (engine trống, không phải dấu cách mình gõ): phím chữ nối tiếp từ đó. */
    @Test fun continueExistingFragment() {
        val (ref, _) = straight()
        val (s, p) = session()
        p.sb.append("chúng họ")
        type(s, p, "c")
        assertEquals("chúng học", p.text)
        assertEquals("học", s.bridge.composedWord)
        assertEquals(words(ref), words(s.suggestionsNow(p)!!))
        type(s, p, " ")
        assertTrue("sinh" in s.suggestionsNow(p)!!.nextWords)
    }

    /** Không nối khi chỉ nối thêm được bằng cách đổi chữ ("to" + o vẫn là phím mới), hay sau dấu cách mình gõ (0 đọc). */
    @Test fun noContinueAfterOwnSpace() {
        val (s, p) = session()
        type(s, p, "hocj ")
        val reads = p.contextReads
        s.handle(Key.Letter('s'), p)
        assertEquals("s", s.bridge.composedWord)
        assertEquals("phím chữ sau dấu cách mình gõ không đọc context", reads, p.contextReads)
    }

    @Test fun contextBefore() {
        assertEquals("tôi" to "chúng", ReEdit.contextBefore("chúng tôi họ", "họ"))
        assertEquals("chúng" to null, ReEdit.contextBefore("chúng họ", "họ"))
        assertEquals("tôi" to null, ReEdit.contextBefore("Xong. tôi họ", "họ"))
        assertEquals(null to null, ReEdit.contextBefore("Tôi. họ", "họ"))       // dấu câu cắt ngữ cảnh
        assertEquals(null to null, ReEdit.contextBefore("chúng  họ", "họ"))     // hai dấu cách
        assertEquals(null to null, ReEdit.contextBefore("2026 họ", "họ"))
        assertEquals(null to null, ReEdit.contextBefore("gmail.com họ", "họ"))
        assertEquals(null to null, ReEdit.contextBefore("họ", "họ"))
        assertEquals(null to null, ReEdit.contextBefore("chúng họ", "ta"))
    }

    /** #191 (2): "chúng học sinh" ⌫ hết "sinh" ⇒ còn "chúng học " — gợi ý từ kế tiếp như vừa gõ "học ". */
    @Test fun deleteWholeNextWordKeepsContext() {
        val (_, refNext) = straight()
        val (s, p) = session()
        type(s, p, "chungs hocj sinh<<<<")
        assertEquals("chúng học ", p.text)
        val next = s.suggestionsNow(p)!!.nextWords
        assertTrue(next.toString(), "sinh" in next)
        assertEquals(refNext.nextWords, next)
    }

    /** #191 (2): xoá cả dấu cách ("chúng học") rồi gõ dấu cách lại ⇒ vẫn gợi ý "sinh". */
    @Test fun deleteSpaceThenSpaceAgain() {
        val (_, refNext) = straight()
        val (s, p) = session()
        type(s, p, "chungs hocj sinh <<<<<<")
        assertEquals("chúng học", p.text)
        type(s, p, " ")
        assertEquals("chúng học ", p.text)
        assertEquals(refNext.nextWords, s.suggestionsNow(p)!!.nextWords)
    }

    @Test fun contextAtCaret() {
        assertEquals("học" to "chúng", ReEdit.contextAtCaret("chúng học "))
        assertEquals("học" to "chúng", ReEdit.contextAtCaret("chúng học"))
        assertEquals("học" to null, ReEdit.contextAtCaret("xong. học "))
        assertEquals(null to null, ReEdit.contextAtCaret("học  "))
        assertEquals(null to null, ReEdit.contextAtCaret("học."))
        assertEquals(null to null, ReEdit.contextAtCaret(""))
    }
}
