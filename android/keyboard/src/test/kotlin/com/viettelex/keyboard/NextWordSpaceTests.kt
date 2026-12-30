package com.viettelex.keyboard

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test

/**
 * Bình luận ở #191 (Android, 30/12/2026): gõ "Năng", lỡ chạm phím "6" ("Năng6"), ⌫ một lần ("Năng") — thanh gợi ý
 * hiện từ kế tiếp như vừa gõ dấu cách; chạm "lượng" ra "Nănglượng ". ⌫ xoá ngoài từ đang soạn đọc lại ngữ cảnh từ
 * màn hình ([ReEdit.contextAtCaret]: từ đứng SÁT con trỏ cũng là "từ trước") nên ô từ kế tiếp hiện ra khi chữ
 * trước con trỏ chưa có dấu cách, còn [KeyboardSession.acceptSuggestion] chèn thẳng "từ ". Luật: từ chèn THÊM
 * (không thay từ đang soạn) không bao giờ dính vào chữ đứng trước — thiếu dấu cách thì thêm trước. Song sinh iOS
 * NextWordSpaceTests (FeatureRegressionTests.swift).
 */
class NextWordSpaceTests {
    @Before fun setUp() = TestAssets.install()

    private fun session(): Pair<KeyboardSession, MockProxy> {
        val s = KeyboardSession(UserLangModel(), null) { 1_000_000L }
        s.startInput(KeyboardSettings(), FieldTraits())
        return s to MockProxy()
    }

    /** ' ' dấu cách, '<' ⌫, chữ số = phím số (ranh giới), còn lại phím chữ. */
    private fun type(s: KeyboardSession, p: MockProxy, keys: String) {
        for (c in keys) s.handle(when {
            c == ' ' -> Key.Space
            c == '<' -> Key.Backspace
            c.isDigit() -> Key.Text(c.toString())
            else -> Key.Letter(c)
        }, p)
    }

    /** Đúng các bước trong video: từ, phím số lạc, ⌫, chạm từ kế tiếp. */
    @Test fun strayDigitThenBackspaceThenNextWord() {
        val (s, p) = session()
        type(s, p, "nawng6")
        assertEquals("năng6", p.text)
        type(s, p, "<")
        assertEquals("năng", p.text)
        assertEquals("⌫ xoá phím số không mở lại từ", "", s.bridge.composedWord)
        // Thanh đang ở trạng thái "từ kế tiếp" (không phải gợi ý cho từ đang soạn) dù chưa có dấu cách.
        val shown = s.suggestionsNow(p)!!
        assertTrue(shown.toString(), shown.word == null && shown.nextWords.isNotEmpty())
        s.acceptSuggestion("lượng", p)
        assertEquals("năng lượng ", p.text)
    }

    /** Ô đang HIỆN (từ hay cả cụm) cũng vậy: chạm ô đầu không dính vào "năng". */
    @Test fun shownNextWordNeverGlues() {
        val (s, p) = session()
        type(s, p, "nawng6<")
        val first = s.suggestionsNow(p)!!.nextWords.first()
        s.acceptSuggestion(first, p)
        assertEquals("năng $first ", p.text)
    }

    /** Đường thường gặp hơn: chạm gợi ý (chèn "từ "), ⌫ xoá dấu cách, chạm từ kế tiếp. */
    @Test fun acceptThenBackspaceThenNextWord() {
        val (s, p) = session()
        type(s, p, "nang")
        s.acceptSuggestion("năng", p)
        assertEquals("năng ", p.text)
        type(s, p, "<")
        assertEquals("năng", p.text)
        assertEquals("", s.bridge.composedWord)
        s.acceptSuggestion("lượng", p)
        assertEquals("năng lượng ", p.text)
        // Dấu cách thêm trước không làm hỏng việc dấu câu hút dấu cách của gợi ý: "lượng." như cũ.
        s.handle(Key.Text("."), p)
        assertTrue(p.text, p.text.startsWith("năng lượng."))
    }

    /** Đã có dấu cách / đầu ô / xuống dòng / sau ngoặc mở: không thêm gì (không thành hai dấu cách). */
    @Test fun noExtraSpaceWhereNoneBelongs() {
        session().let { (s, p) ->
            type(s, p, "nawng ")
            s.acceptSuggestion("lượng", p)
            assertEquals("năng lượng ", p.text)
        }
        session().let { (s, p) ->
            s.acceptSuggestion("tôi", p)
            assertEquals("tôi ", p.text)
        }
        for (head in listOf("xong\n", "(", "“", "a/")) session().let { (s, p) ->
            p.sb.append(head)
            s.acceptSuggestion("tôi", p)
            assertEquals(head + "tôi ", p.text)
        }
    }

    /** Sát chữ số / dấu câu đóng (con trỏ vừa dời tới, phím số…): cũng tách ra. */
    @Test fun spaceAfterDigitAndClosingPunctuation() {
        for (head in listOf("năng6", "chào,", "(xin)", "xong.")) session().let { (s, p) ->
            p.sb.append(head)
            s.acceptSuggestion("tôi", p)
            assertEquals("$head tôi ", p.text)
        }
    }

    /** Gợi ý THAY từ đang soạn và mẩu dính liền (đuôi mail, tên miền) giữ nguyên như trước. */
    @Test fun replacingAndFragmentsUnchanged() {
        session().let { (s, p) ->
            type(s, p, "xin chao")
            s.acceptSuggestion("chào", p)
            assertEquals("xin chào ", p.text)
        }
        session().let { (s, p) ->
            type(s, p, "nang")
            s.acceptSuggestion("năng lượng", p)            // cả cụm thay chữ đang gõ
            assertEquals("năng lượng ", p.text)
        }
        session().let { (s, p) ->
            p.sb.append("ten@")
            s.acceptSuggestion("gmail.com", p)
            assertEquals("ten@gmail.com", p.text)
        }
    }
}
