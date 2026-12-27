package com.viettelex.keyboard

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertSame
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * "Gửi kèm biểu tượng" (#231, [Keys.TEMPLATES_SEND_LABEL], mặc định TẮT): chạm mẫu câu có nhãn chỉ gồm emoji
 * ⇒ chèn "nhãn + cách + câu"; nhãn chữ / không nhãn / mẫu động / công tắc tắt ⇒ y như cũ.
 * Song sinh iOS TemplatesToggleTests (testSendLabel…) — cùng ca, cùng kết quả.
 */
class TemplateSendTests {
    private fun send(label: String, text: String, on: Boolean = true) = Templates.insertText(TemplateItem(label, text), on)

    @Test fun emojiLabelGoesBeforeText() {
        assertEquals("👋 Chào buổi sáng", send("👋", "Chào buổi sáng"))
        assertEquals("📍 Số 1\nPhố A", send("📍", "Số 1\nPhố A"))             // câu nhiều dòng giữ nguyên
        assertEquals("💵❓ Tỷ giá", send("💵❓", "Tỷ giá"))                      // hai emoji liền nhau
        assertEquals("🎉 🎂 Chúc mừng", send("🎉 🎂", "Chúc mừng"))             // có dấu cách giữa hai emoji
        assertEquals("👋 Xin chào", send("  👋 ", "Xin chào"))                  // khoảng trắng hai đầu nhãn bị bỏ
    }

    @Test fun textOrEmptyLabelInsertsAsBefore() {
        for (label in listOf("", " ", "Chào", "Ig😊", "😊ok", "stk", "→", "1", "#", "*", "A1", "①", "ko 👋 nhé")) {
            assertEquals("nhãn \"$label\"", "Xin chào", send(label, "Xin chào"))
        }
    }

    @Test fun switchOffChangesNothing() {
        for (label in listOf("👋", "", "Chào", "🇻🇳")) {
            val item = TemplateItem(label, "Xin chào")
            assertSame("nhãn \"$label\"", item.text, Templates.insertText(item, false))   // đúng chuỗi cũ, không tạo chuỗi mới
        }
        assertFalse(KeyboardSettings().templatesSendLabel)
        assertFalse(KeyboardSettings.load { null }.templatesSendLabel)
        assertTrue(KeyboardSettings.load { if (it == Keys.TEMPLATES_SEND_LABEL) true else null }.templatesSendLabel)
    }

    /** Mẫu động (https://): chèn nội dung tải về hoặc chính URL như cũ — không kèm nhãn dù nhãn là emoji. */
    @Test fun dynamicSnippetNeverGetsLabel() {
        assertEquals("https://viettelex.com/api/usd", send("💵❓", "https://viettelex.com/api/usd"))
        assertEquals("https://example.com/a", send("👋", "https://example.com/a"))
        assertEquals("👋 http://example.com/a", send("👋", "http://example.com/a"))   // không phải mẫu động ⇒ câu thường
    }

    /** Emoji nhiều điểm mã: cờ, tông da, ZWJ, U+FE0F, phím số, cờ vùng (thẻ). */
    @Test fun multiCodepointEmojiLabels() {
        val labels = listOf(
            "🇻🇳",                       // cờ = 2 regional indicator
            "👍🏽",                       // tông da
            "👨‍👩‍👧‍👦",               // gia đình ZWJ
            "❤️",                        // U+2764 + U+FE0F
            "❤",                         // U+2764 trần
            "🏳️‍🌈",                    // cờ cầu vồng: FE0F + ZWJ
            "1️⃣",                       // phím số: 1 + FE0F + 20E3
            "#⃣",                        // phím # không FE0F
            "🏴\uDB40\uDC67\uDB40\uDC62\uDB40\uDC65\uDB40\uDC6E\uDB40\uDC67\uDB40\uDC7F",   // cờ vùng (thẻ)
            "⭐", "☀️", "✅", "⌚", "▶️", "↩️", "🧑🏻‍💻",
        )
        for (l in labels) {
            assertTrue("\"$l\" là emoji", Templates.isEmojiLabel(l))
            assertEquals("nhãn \"$l\"", "$l Xin chào", send(l, "Xin chào"))
        }
        // Mảnh ghép đứng lẻ / chữ số chưa thành phím số ⇒ không phải emoji.
        for (l in listOf("", "\u200D", "\uFE0F", "\u20E3", " ", "1\uFE0F", "12", "a\u20E3")) {
            assertFalse("\"$l\" không phải emoji", Templates.isEmojiLabel(l))
        }
    }

    /** Khoá, mặc định sao lưu, dòng cài đặt trong nhật ký gỡ lỗi. */
    @Test fun wiring() {
        assertEquals("templatesSendLabel", Keys.TEMPLATES_SEND_LABEL)
        val spec = BackupSettings.all.first { it.key == Keys.TEMPLATES_SEND_LABEL }
        assertEquals(SettingKind.Bool(false), spec.kind)
    }
}
