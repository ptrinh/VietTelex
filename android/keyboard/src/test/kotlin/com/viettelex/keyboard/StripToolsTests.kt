package com.viettelex.keyboard

import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test

/**
 * #201: "Nút emoji" = Dịch (nút dịch nhanh ở ô nút trên thanh) và "Giữ thanh công cụ" (tắt gợi ý
 * vẫn còn dải chỉ có nút). Quyết định thuần + luồng session + sao lưu.
 */
class StripToolsTests {
    @Before fun setUp() { TestAssets.install(); PlusGate.paywallEnabled = false }
    @After fun tearDown() { PlusGate.paywallEnabled = PlusConfig.PAYWALL_ENABLED }

    private val text = FieldTraits(stripTools = true)

    // --- "Nút emoji" = Dịch ---

    @Test fun translatePlacementParsesAndBacksUp() {
        assertEquals(EmojiKeyPlacement.TRANSLATE, EmojiKeyPlacement.of("translate"))   // cùng chuỗi iOS
        assertEquals(EmojiKeyPlacement.TRANSLATE,
            KeyboardSettings.load { if (it == Keys.EMOJI_KEY_PLACEMENT) "translate" else null }.emojiKeyPlacement)
        assertEquals(SettingKind.Choice("bottom", setOf("bottom", "top", "translate", "hidden")),
            BackupSettings.byKey[Keys.EMOJI_KEY_PLACEMENT]?.kind)
        assertEquals(EmojiKeyPlacement.BOTTOM, KeyboardSettings().emojiKeyPlacement)   // mặc định không đổi
    }

    @Test fun stripButtonDecision() {
        val P = EmojiKeyPlacement
        val B = EmojiKeyPlacement.StripButton
        for (ok in listOf(true, false)) {
            assertEquals(B.NONE, P.stripButton(P.BOTTOM, true, ok))
            assertEquals(B.NONE, P.stripButton(P.HIDDEN, true, ok))
            assertEquals(B.EMOJI, P.stripButton(P.TOP, true, ok))
            // Thanh không hiện ở ô này ⇒ không có ô nút, 😊 về hàng đáy.
            for (p in P.entries) assertEquals("$p", B.NONE, P.stripButton(p, false, ok))
        }
        assertEquals(B.TRANSLATE, P.stripButton(P.TRANSLATE, true, translateAvailable = true))
        // Dịch không dùng được (chưa Plus / tắt Công cụ / ô mật khẩu) ⇒ nút 😊 như "Thanh trên".
        assertEquals(B.EMOJI, P.stripButton(P.TRANSLATE, true, translateAvailable = false))
    }

    @Test fun translateDropsBottomEmojiLikeTop() {
        val P = EmojiKeyPlacement
        for (shown in listOf(true, false)) {
            assertEquals(P.dropsBottomKey(P.TOP, shown), P.dropsBottomKey(P.TRANSLATE, shown))
            assertEquals(P.inStrip(P.TOP, shown), P.inStrip(P.TRANSLATE, shown))
        }
        assertTrue(P.dropsBottomKey(P.TRANSLATE, true))
        assertFalse(P.dropsBottomKey(P.TRANSLATE, false))
    }

    @Test fun settingsChoicesHideTranslateWhenUnavailable() {
        val P = EmojiKeyPlacement
        assertEquals(listOf(P.BOTTOM, P.TOP, P.TRANSLATE, P.HIDDEN), P.choices(true))
        assertEquals(listOf(P.BOTTOM, P.TOP, P.HIDDEN), P.choices(false))
        // Đã lưu "Dịch" mà không có Dịch ⇒ tô "Thanh trên" (đúng như bàn phím vẽ nút 😊).
        assertEquals(P.TOP, P.displayed(P.TRANSLATE, false))
        assertEquals(P.TRANSLATE, P.displayed(P.TRANSLATE, true))
        for (p in listOf(P.BOTTOM, P.TOP, P.HIDDEN)) for (o in listOf(true, false)) assertEquals(p, P.displayed(p, o))
    }

    @Test fun translateQuickMenu() {
        assertFalse(TranslateLangs.hasQuickMenu(emptyList()))
        assertFalse(TranslateLangs.hasQuickMenu(listOf("en")))      // chỉ ngôn ngữ chính ⇒ giữ rồi nhấc = chạm
        val targets = TranslateLangs.allTargets("en", StringListPref.encode(listOf("ja", "ko"), TranslateLangs.MAX_EXTRAS,
            TranslateLangs.CODE_MAX_LENGTH))
        assertEquals(listOf("en", "ja", "ko"), targets)
        assertTrue(TranslateLangs.hasQuickMenu(targets))
        assertEquals(listOf("English", "Japanese", "Korean"), TranslateLangs.quickMenuLabels(targets, "en"))
    }

    // --- "Giữ thanh công cụ" ---

    @Test fun keepToolStripDefaultOffAndBackedUp() {
        assertEquals("keepToolStrip", Keys.KEEP_TOOL_STRIP)   // cùng khoá iOS
        assertFalse(KeyboardSettings().keepToolStrip)
        assertFalse(KeyboardSettings.load { null }.keepToolStrip)
        assertTrue(KeyboardSettings.load { if (it == Keys.KEEP_TOOL_STRIP) true else null }.keepToolStrip)
        assertEquals(SettingKind.Bool(false), BackupSettings.byKey[Keys.KEEP_TOOL_STRIP]?.kind)
        val a = mapOf<String, Any?>(Keys.KEEP_TOOL_STRIP to true)
        val p = BackupCodec.decode(BackupCodec.encode(BackupPrefs.snapshot({ a[it] }, emptyList(), null)))
        assertEquals(true, p.settings!![Keys.KEEP_TOOL_STRIP])
        val bad = BackupCodec.decode("""{"format":"viettelex-backup","version":1,"settings":{"keepToolStrip":"yes"}}""")
        assertNull(bad.settings!![Keys.KEEP_TOOL_STRIP])
    }

    @Test fun stripModeTable() {
        val secure = text.copy(isSecure = true)
        val nonText = FieldTraits(stripTools = false)
        val appNo = FieldTraits(suggestionsAllowed = false, stripTools = true, appNoSuggestions = true)
        for (f in listOf(text, secure, nonText, appNo)) for (inc in listOf(true, false)) {
            // Công tắc tắt ⇒ y như trước.
            assertEquals(StripMode.of(false, f, inc), StripMode.of(false, f, inc, keepToolStrip = false))
            assertEquals(StripMode.OFF, StripMode.of(false, f, inc, keepToolStrip = false))
            // Thanh gợi ý bật ⇒ công tắc vô tác dụng.
            for (any in listOf(true, false))
                assertEquals(StripMode.of(true, f, inc, any), StripMode.of(true, f, inc, any, keepToolStrip = true))
        }
        assertEquals(StripMode.BUTTONS, StripMode.of(false, text, false, keepToolStrip = true))
        assertEquals(StripMode.BUTTONS, StripMode.of(false, text, true, keepToolStrip = true))   // ẩn danh: nút vẫn có
        assertEquals(StripMode.BUTTONS, StripMode.of(false, appNo, false, keepToolStrip = true))
        // Mật khẩu / ô không phải chữ ⇒ dải trống giữ chiều cao (như khi bật gợi ý).
        assertEquals(StripMode.BLANK, StripMode.of(false, secure, false, keepToolStrip = true))
        assertEquals(StripMode.BLANK, StripMode.of(false, nonText, false, keepToolStrip = true))
        // Dải có nút (emoji/⌄/vuốt xuống… coi như thanh hiện) nhưng phần giữa không tính gì.
        assertTrue(StripMode.BUTTONS.shown)
        assertFalse(StripMode.BUTTONS.fillsMiddle)
        assertTrue(StripMode.FULL.fillsMiddle); assertTrue(StripMode.TOOLS.fillsMiddle)
        assertFalse(StripMode.OFF.fillsMiddle); assertFalse(StripMode.BLANK.fillsMiddle)
    }

    @Test fun sessionButtonsOnlyComputesNothing() {
        val s = KeyboardSession(UserLangModel(), null)
        s.startInput(KeyboardSettings(showSuggestions = false, keepToolStrip = true), text)
        assertEquals(StripMode.BUTTONS, s.stripMode)
        assertFalse(s.suggestionsActive)
        val p = MockProxy()
        for (c in "nguoi") s.handle(Key.Letter(c), p)
        // Không gợi ý, không lời mời Dán: lượt gợi ý (nếu có ai gọi) trả rỗng ngay.
        assertEquals(SuggestionPlan.Ready(null), s.requestSuggestions(p))
        // Công tắc tắt ⇒ như cũ.
        val off = KeyboardSession(UserLangModel(), null)
        off.startInput(KeyboardSettings(showSuggestions = false), text)
        assertEquals(StripMode.OFF, off.stripMode)
    }
}
