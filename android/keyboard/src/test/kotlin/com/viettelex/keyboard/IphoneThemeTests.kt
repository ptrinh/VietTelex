package com.viettelex.keyboard

import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test

/**
 * Issue #193 (12/2026): theme miễn phí "Kiểu iPhone" (iOS ≡ Android — bảng theme JSON chung) cho người chuyển từ iPhone
 * sang: nền xám nhạt, phím chữ trắng, phím chức năng xám, bo góc nhỏ, phông hệ thống; bản tối xám than. Chỉ màu + bo góc.
 * iOS testIphoneThemeFreeFollowsSystem y hệt (palette chung qua theme-palettes.tsv).
 */
class IphoneThemeTests {
    private val c = ThemeColor
    private var savedPaywall = false

    @Before fun setUp() { savedPaywall = PlusGate.paywallEnabled }
    @After fun tearDown() {
        PlusGate.paywallEnabled = savedPaywall
        PlusGate.install({ null }, debugBuild = false)
        L10n.lang = "vi"
    }

    @Test fun iphoneIsFreeAppendedAndTitled() {
        val t = KeyboardTheme.IPHONE
        assertEquals("iphone", t.id)
        assertEquals(KeyboardTheme.CAFE, KeyboardTheme.entries[KeyboardTheme.entries.indexOf(t) - 1])   // thêm cuối — id lưu không đổi thứ tự
        assertFalse(t.isPlus)
        assertEquals(t, KeyboardTheme.of("iphone"))
        assertEquals("Kiểu iPhone", t.spec?.nameVi)
        assertEquals("iPhone style", t.spec?.nameEn)
        assertFalse(t.isInteractive)
        L10n.lang = "en"
        assertEquals("iPhone style", t.title)
        L10n.lang = "vi"
        assertEquals("Kiểu iPhone", t.title)
        // Chưa mua Plus vẫn dùng được, nằm trong nhóm "Miễn phí" ngay sau Xám trung tính.
        PlusGate.paywallEnabled = true
        PlusGate.install({ null }, debugBuild = false)
        assertTrue(ThemeGate.allows(t))
        assertEquals(t, ThemeSettings(theme = t).effectiveTheme)
        val free = ThemePicker.sections.first { it.title == "Miễn phí" }.themes
        assertEquals(KeyboardTheme.NEUTRAL, free[free.indexOf(t) - 1])
        // Bo góc nhỏ của theme áp cả khi chưa mua Plus; phông hệ thống, không âm / hiệu ứng / hình kèm.
        val st = ThemeSettings(theme = t).effectiveKeyStyle
        assertEquals(30, st.corner)
        assertEquals(KeyLabelFont.DEFAULT, st.font)
        assertNull(st.sound); assertNull(st.effect); assertNull(st.keyShape)
        assertTrue(st.assets.isEmpty)
        // Thẻ "Chọn giao diện" lưu / đọc lại đúng id.
        assertEquals(t, ThemeSettings.load { ThemeSettings(theme = t).toMap()[it] }.theme)
    }

    @Test fun iphonePaletteLightDark() {
        val l = KeyboardTheme.IPHONE.palette(false)!!
        assertEquals(c.rgb(0xD1D4DB), l.bg); assertEquals(c.WHITE, l.keyFill)
        assertEquals(c.rgb(0xABB1BA), l.specialFill); assertEquals(c.BLACK, l.ink)
        assertEquals(c.rgb(0x007AFF), l.action); assertEquals(c.WHITE, l.actionInk)
        assertFalse(l.isDark)
        val d = KeyboardTheme.IPHONE.palette(true)!!
        assertEquals(c.rgb(0x2B2B2D), d.bg); assertEquals(c.rgb(0x6B6B6E), d.keyFill)
        assertEquals(c.rgb(0x464648), d.specialFill); assertEquals(c.WHITE, d.ink)
        assertEquals(c.rgb(0x007AFF), d.action); assertEquals(c.WHITE, d.actionInk)
        assertTrue(d.isDark)
        for (p in listOf(l, d)) {
            // Màu phẳng như theme màu thường: không viền, không hoạ tiết, không gradient / hiệu ứng viền ⇒ 0 chi phí thêm.
            assertNull(p.keyBorder); assertNull(p.decoration); assertNull(p.bgBottom)
            assertNull(p.functionFill); assertNull(p.functionInk); assertNull(p.barInk)
            assertFalse(p.rainbowBorder || p.auroraBorder || p.hueFlow || p.spaceSoundhole)
            // Phím cách cùng màu phím chữ, phím chức năng (⇧ ⌫ 123 🌐) màu riêng; balloon / popup cùng màu phím chữ.
            assertEquals(p.keyFill, p.spaceFill); assertEquals(p.specialFill, p.fnFill)
            assertEquals(p.keyFill, p.balloon); assertEquals(p.keyFill, p.popup)
            // Đọc được: chữ phím / phím chức năng ≥ 4,5:1, chữ Enter trên nhấn ≥ 3:1, thanh gợi ý đọc được trên nền.
            assertTrue(c.contrast(p.ink, p.keyFill) >= 4.5)
            assertTrue(c.contrast(p.fnInk, p.fnFill) >= 4.5)
            assertTrue(c.contrast(p.actionInk, p.action) >= 3.0)
            assertEquals(p.ink, KeyboardTransparency.readable(p.ink, p.bg))
            // Phím phân biệt được với nền (không chìm).
            assertTrue(c.contrast(p.keyFill, p.bg) >= 1.4)
        }
    }

    @Test fun iphoneSpecParsesCleanly() {
        val spec = KeyboardTheme.IPHONE.spec!!
        val r = ThemeSpecParser.parse(spec.canonical)
        assertTrue(r.issues.toString(), r.issues.isEmpty())
        assertEquals(spec.canonical, r.spec?.canonical)
    }

    @Test fun iphoneWorksWithTransparencyAndWallpaperLikeOtherFreeThemes() {
        for (dark in listOf(false, true)) {
            val p = KeyboardTheme.IPHONE.palette(dark)!!
            val w = p.overWallpaper()
            assertTrue(w.wallpaper)
            val worst = if (dark) c.WHITE else c.BLACK
            assertTrue(c.contrast(w.ink, c.over(w.keyFill, worst)) >= 4.5)
            val t = p.withTransparency(60, 20, dark)
            assertEquals(0.8f, t.labelAlpha, 1e-4f)
            assertTrue(c.alpha(t.keyFill) < 255)
            for (my in listOf(true, false)) for (sdk in listOf(30, 34))
                assertEquals(p, ThemeSettings(theme = KeyboardTheme.IPHONE, materialYou = my).basePalette(dark, sdk))
        }
    }
}
