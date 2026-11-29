import XCTest

// Góp ý người dùng 29/11/2026: tự thêm emoji / ký tự đặc biệt của riêng mình vào bảng emoji,
// và chọn nhanh giữa vài ngôn ngữ dịch đã lưu.
final class CustomSymbolsTests: XCTestCase {
    private func defaults() -> UserDefaults {
        let name = "CustomSymbolsTests-\(UUID().uuidString)"
        let d = UserDefaults(suiteName: name)!
        addTeardownBlock { d.removePersistentDomain(forName: name) }
        return d
    }

    func testCleanTrimsDropsEmptyDuplicateAndTooLong() {
        let long = String(repeating: "x", count: 41)
        XCTAssertEqual(StringListPref.clean([" ★ ", "", "★", long, "→\n", "(╯°□°)╯"], maxItems: 60, maxLength: 40),
                       ["★", "→", "(╯°□°)╯"])
        XCTAssertEqual(StringListPref.clean(["a", "b", "c"], maxItems: 2, maxLength: 40), ["a", "b"])
    }

    func testEncodeDecodeRoundTripAndBadInput() {
        let items = ["★", "\"quote\"", "a/b", "👨‍👩‍👧"]
        let json = StringListPref.encode(items, maxItems: 60, maxLength: 40)
        XCTAssertEqual(StringListPref.decode(json, maxItems: 60, maxLength: 40), items)
        XCTAssertEqual(StringListPref.decode(nil, maxItems: 60, maxLength: 40), [])
        XCTAssertEqual(StringListPref.decode("not json", maxItems: 60, maxLength: 40), [])
        XCTAssertEqual(StringListPref.decode("{\"a\":1}", maxItems: 60, maxLength: 40), [])
        XCTAssertEqual(StringListPref.decode("[1,\"ok\",null]", maxItems: 60, maxLength: 40), ["ok"])
        XCTAssertNil(StringListPref.normalize("{}", maxItems: 60, maxLength: 40))
        XCTAssertEqual(StringListPref.normalize("[\" a \",\"a\"]", maxItems: 60, maxLength: 40), "[\"a\"]")
    }

    func testSaveLoadAndAdding() {
        let d = defaults()
        XCTAssertEqual(CustomSymbols.load(d), [])
        CustomSymbols.save(["★", "→"], d)
        XCTAssertEqual(CustomSymbols.load(d), ["★", "→"])
        XCTAssertEqual(CustomSymbols.adding(" ✓ ", to: ["★"]), ["★", "✓"])
        XCTAssertNil(CustomSymbols.adding("★", to: ["★"]))          // đã có
        XCTAssertNil(CustomSymbols.adding("   ", to: ["★"]))        // rỗng
        XCTAssertNil(CustomSymbols.adding("x", to: (0..<CustomSymbols.maxItems).map { "i\($0)" }))   // đầy
    }

    /// Nhóm "Của tôi" đứng đầu tab ký tự đặc biệt, và chỉ khi có mục.
    func testOwnGroupComesFirstOnlyWhenNotEmpty() {
        let builtIn = EmojiData.kaomoji.map(\.name)
        XCTAssertEqual(EmojiPlane.kaomojiGroups(custom: []).map(\.name), builtIn)
        let g = EmojiPlane.kaomojiGroups(custom: ["★", "→"])
        XCTAssertEqual(g.map(\.name), [L("Của tôi")] + builtIn)
        XCTAssertEqual(g[0].items, ["★", "→"])
    }

    func testBackupKeepsBothLists() throws {
        XCTAssertEqual(BackupSettings.byKey[CustomSymbols.key]?.kind,
                       .stringList(maxItems: CustomSymbols.maxItems, maxLength: CustomSymbols.maxLength))
        XCTAssertEqual(SettingValue.fromSyncString("[\"★\",\" → \"]", key: CustomSymbols.key), .string("[\"★\",\"→\"]"))
        XCTAssertNil(SettingValue.fromSyncString("oops", key: CustomSymbols.key))
        let p = BackupPayload(createdAt: nil, platform: "ios",
                              settings: [CustomSymbols.key: .string("[\"★\"]"),
                                         TranslatePrefs.extraKey: .string("[\"ja\",\"ko\"]")],
                              shortcuts: [:], templates: nil, learnedWords: nil)
        XCTAssertEqual(try BackupCodec.decode(BackupCodec.encode(p)), p)
    }

    // MARK: ngôn ngữ dịch chọn nhanh

    func testExtraTargetsRule() {
        // Bỏ tiếng Việt, bỏ ngôn ngữ chính, bỏ trùng, tối đa 3.
        XCTAssertEqual(TranslatePrefs.extras(["ja", "vi", "en", "ja", "ko", "fr", "de"], main: "en"), ["ja", "ko", "fr"])
        let d = defaults()
        XCTAssertEqual(TranslatePrefs.allTargets(d), ["en"])
        TranslatePrefs.setTarget("ja", d)
        TranslatePrefs.setExtraTargets(["en", "ja", "ko"], d)
        XCTAssertEqual(TranslatePrefs.extraTargets(d), ["en", "ko"])
        XCTAssertEqual(TranslatePrefs.allTargets(d), ["ja", "en", "ko"])
        // Đổi ngôn ngữ chính sang một ngôn ngữ đang ở danh sách chọn nhanh: không lặp chip.
        TranslatePrefs.setTarget("ko", d)
        XCTAssertEqual(TranslatePrefs.allTargets(d), ["ko", "en"])
    }

    func testToolItemsShowOneChipPerLanguage() {
        let items = KeyboardView.toolItems(addTones: false, translateLabel: "Dịch ↔ JA",
                                           extraTranslations: [("Dịch ↔ EN", "en"), ("Dịch ↔ KO", "ko")])
        XCTAssertEqual(items.suffix(3).map(\.display), ["Dịch ↔ JA", "Dịch ↔ EN", "Dịch ↔ KO"])
        XCTAssertEqual(items.suffix(2).map { KeyboardView.translateLang(id: $0.id) }, ["en", "ko"])
        XCTAssertNil(KeyboardView.translateLang(id: items[items.count - 3].id))   // chip chính
        XCTAssertNil(KeyboardView.translateLang(id: TextTool.allCases[0].rawValue))
        // Chip chính ẩn (không Plus / máy không hỗ trợ) ⇒ không chip chọn nhanh nào.
        XCTAssertEqual(KeyboardView.toolItems(addTones: false, translateLabel: nil,
                                              extraTranslations: [("Dịch ↔ EN", "en")]).count,
                       TextTool.allCases.count)
    }
}
