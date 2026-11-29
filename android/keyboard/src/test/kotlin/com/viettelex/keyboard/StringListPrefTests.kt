package com.viettelex.keyboard

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull

/**
 * Danh sách chuỗi ngắn (29/11/2026, song sinh iOS StringListPref / CustomSymbols / TranslatePrefs.extras):
 * "Ký tự của tôi" trong bảng emoji và ngôn ngữ dịch chọn nhanh — luật làm sạch, nhóm "Của tôi",
 * luật ngôn ngữ chọn nhanh, khứ hồi sao lưu / đồng bộ.
 */
class StringListPrefTests {
    // MARK: StringListPref

    @Test fun cleanTrimsDropsEmptyDuplicateTooLongAndCaps() {
        val long = "x".repeat(41)
        assertEquals(listOf("★", "→", "(◕‿◕)"),
            StringListPref.clean(listOf("  ★ ", "", "   ", "→", "★", long, "(◕‿◕)\n"), maxItems = 60, maxLength = 40))
        assertEquals(listOf("a", "b"), StringListPref.clean(listOf("a", "a", "b", "c"), maxItems = 2, maxLength = 40))
        assertEquals(listOf("x".repeat(40)), StringListPref.clean(listOf("x".repeat(40)), 60, 40))
    }

    /** Độ dài theo ký tự người dùng thấy (như Swift String.count): emoji ghép = 1. */
    @Test fun lengthCountsGraphemes() {
        val family = "👨‍👩‍👧"
        assertEquals(1, StringListPref.length(family))
        assertEquals(1, StringListPref.length("👍🏽"))
        assertEquals(3, StringListPref.length("a😀b"))
        assertEquals(listOf(family.repeat(40)), StringListPref.clean(listOf(family.repeat(40)), 60, 40))
    }

    @Test fun decodeEncodeNormalize() {
        assertEquals(emptyList(), StringListPref.decode(null, 60, 40))
        assertEquals(emptyList(), StringListPref.decode("not json", 60, 40))
        assertEquals(emptyList(), StringListPref.decode("{\"a\":1}", 60, 40))
        assertEquals(listOf("★", "a/b"), StringListPref.decode("[\" ★\", 3, null, \"a/b\", \"★\"]", 60, 40))
        assertEquals("[\"★\",\"a/b\",\"\\\"q\\\"\"]", StringListPref.encode(listOf("★", "a/b", "\"q\""), 60, 40))
        assertEquals("[]", StringListPref.encode(emptyList(), 60, 40))
        assertEquals("[\"★\"]", StringListPref.normalize("[\"★\", \"★\", \"\"]", 60, 40))
        assertEquals("[]", StringListPref.normalize("[]", 60, 40))
        assertNull(StringListPref.normalize("\"★\"", 60, 40))
        assertNull(StringListPref.normalize("[", 60, 40))
    }

    // MARK: CustomSymbols

    @Test fun customSymbolsRules() {
        assertEquals(60, CustomSymbols.MAX_ITEMS); assertEquals(40, CustomSymbols.MAX_LENGTH)
        assertEquals("customSymbols", CustomSymbols.KEY)
        assertEquals(listOf("★", "→"), CustomSymbols.adding(" → ", listOf("★")))
        assertNull(CustomSymbols.adding("★", listOf("★")))                       // đã có
        assertNull(CustomSymbols.adding("  ", listOf("★")))                      // rỗng
        assertNull(CustomSymbols.adding("x".repeat(41), listOf("★")))            // dài quá
        val full = List(60) { "s$it" }
        assertNull(CustomSymbols.adding("new", full))                            // đầy
        assertEquals(full.take(60), CustomSymbols.load(CustomSymbols.encode(full + "s60")))
        assertEquals(listOf("b", "a", "c"), CustomSymbols.moving(listOf("a", "b", "c"), 1, 0))
        assertEquals(listOf("a", "c", "b"), CustomSymbols.moving(listOf("a", "b", "c"), 1, 2))
        assertEquals(listOf("a", "b"), CustomSymbols.moving(listOf("a", "b"), 1, 2))   // ngoài phạm vi
    }

    /** Nhóm "Của tôi" đứng ĐẦU tab ký tự đặc biệt chỉ khi danh sách có mục; nhóm sẵn có giữ nguyên thứ tự. */
    @Test fun mineGroupFirstOnlyWhenNonEmpty() {
        val base = listOf(EmojiData.KaomojiGroup("Vui", listOf("(^_^)")), EmojiData.KaomojiGroup("Ký hiệu", listOf("★")))
        assertEquals(base, CustomSymbols.groups(emptyList(), base))
        L10n.lang = "vi"
        val g = CustomSymbols.groups(listOf("🫶", "→"), base)
        assertEquals(listOf("Của tôi", "Vui", "Ký hiệu"), g.map { it.name })
        assertEquals(listOf("🫶", "→"), g.first().items)
        L10n.lang = "en"
        assertEquals("Mine", CustomSymbols.groups(listOf("🫶"), base).first().name)
        L10n.lang = L10n.DEFAULT
    }

    // MARK: ngôn ngữ dịch chọn nhanh

    @Test fun extrasRule() {
        assertEquals(3, TranslateLangs.MAX_EXTRAS)
        // Bỏ tiếng Việt, bỏ trùng ngôn ngữ chính / trùng nhau, tối đa 3, giữ thứ tự.
        assertEquals(listOf("ja", "ko", "fr"), TranslateLangs.extras(listOf("vi", "en", "ja", "ja", "ko", "fr", "de"), main = "en"))
        assertEquals(listOf("en"), TranslateLangs.extras(listOf("ja", "en"), main = "ja"))
        // Mã vùng (sao lưu iOS) ⇒ mã gốc; mã ML Kit không có ⇒ bỏ.
        assertEquals(listOf("zh", "pt"), TranslateLangs.extras(listOf("zh-TW", "pt_PT", "xx", "vi-VN"), main = "en"))
        assertEquals(emptyList(), TranslateLangs.extras(listOf("en-GB"), main = "en"))
    }

    @Test fun allTargetsMainFirst() {
        assertEquals(listOf("en"), TranslateLangs.allTargets(null, null))
        assertEquals(listOf("en"), TranslateLangs.allTargets("vi", "garbage"))
        assertEquals(listOf("ja", "en", "ko"), TranslateLangs.allTargets("ja", "[\"ja\",\"en\",\"ko\"]"))
        assertEquals(listOf("ko", "fr"), TranslateLangs.extraTargets("[\"ko\",\"fr\"]", "en"))
        assertEquals("[\"ko\",\"fr\",\"de\"]", TranslateLangs.encodeExtras(listOf("en", "ko", "vi", "fr", "de", "it"), "en"))
    }

    // MARK: sao lưu / đồng bộ

    private fun spec(k: String) = BackupSettings.byKey.getValue(k).kind as SettingKind.StringList

    @Test fun backupSpecs() {
        assertEquals(SettingKind.StringList(60, 40), spec(Keys.CUSTOM_SYMBOLS))
        assertEquals(SettingKind.StringList(3, 12), spec(Keys.TRANSLATE_EXTRA_TARGETS))
        assertEquals("customSymbols", Keys.CUSTOM_SYMBOLS)
        assertEquals("translateExtraTargets", Keys.TRANSLATE_EXTRA_TARGETS)
    }

    @Test fun backupRoundTripNormalises() {
        val prefs = mapOf<String, Any>(Keys.CUSTOM_SYMBOLS to "[\" ★ \",\"★\",\"🫶\"]",
            Keys.TRANSLATE_EXTRA_TARGETS to "[\"ja\",\"ko\",\"fr\",\"de\"]")
        val snap = BackupPrefs.snapshot({ prefs[it] }, emptyList(), null)
        assertEquals("[\"★\",\"🫶\"]", snap.settings!![Keys.CUSTOM_SYMBOLS])
        assertEquals("[\"ja\",\"ko\",\"fr\"]", snap.settings!![Keys.TRANSLATE_EXTRA_TARGETS])
        val back = BackupCodec.decode(BackupCodec.encode(snap))
        assertEquals(snap.settings!![Keys.CUSTOM_SYMBOLS], back.settings!![Keys.CUSTOM_SYMBOLS])
        assertEquals(snap.settings!![Keys.TRANSLATE_EXTRA_TARGETS], back.settings!![Keys.TRANSLATE_EXTRA_TARGETS])
        // Nhập: ghi chuỗi chuẩn vào pref.
        val plan = BackupPrefs.plan(back, { null }, emptyList())
        assertEquals("[\"★\",\"🫶\"]", plan.writes[Keys.CUSTOM_SYMBOLS])
        // Thiếu ⇒ mặc định "[]".
        val empty = BackupPrefs.snapshot({ null }, emptyList(), null)
        assertEquals("[]", empty.settings!![Keys.CUSTOM_SYMBOLS])
        assertEquals("[]", empty.settings!![Keys.TRANSLATE_EXTRA_TARGETS])
    }

    @Test fun backupImportRejectsNonArrayAndCleans() {
        fun read(v: String) = BackupCodec.decode("""{"format":"viettelex-backup","version":1,"minReaderVersion":1,"platform":"ios","settings":{"customSymbols":$v}}""")
            .settings?.get(Keys.CUSTOM_SYMBOLS)
        assertEquals("[\"→\"]", read("\"[\\\"→\\\",\\\"→\\\",\\\"\\\"]\""))   // chuỗi JSON mảng ⇒ làm sạch
        assertNull(read("\"★\""))                                             // không phải mảng ⇒ bỏ
        assertNull(read("[\"★\"]"))                                           // mảng thật (không phải chuỗi) ⇒ bỏ, như iOS
        assertNull(read("true"))
    }

    @Test fun cloudSyncRoundTrip() {
        val d = SyncMerge.settingsToDomain(mapOf(Keys.CUSTOM_SYMBOLS to "[\"★\"]", Keys.TRANSLATE_EXTRA_TARGETS to "[\"ja\"]"))
        assertEquals(mapOf(Keys.CUSTOM_SYMBOLS to "[\"★\"]", Keys.TRANSLATE_EXTRA_TARGETS to "[\"ja\"]"), SyncMerge.settingsFromDomain(d))
        assertEquals(mapOf(Keys.TRANSLATE_EXTRA_TARGETS to "[\"a\",\"b\",\"c\"]"),
            SyncMerge.settingsFromDomain(mapOf(Keys.TRANSLATE_EXTRA_TARGETS to "[\"a\",\"b\",\"c\",\"d\"]", Keys.CUSTOM_SYMBOLS to "nope")))
    }
}
