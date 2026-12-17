// #201: nút Dịch trên thanh ("Nút emoji" = Dịch) + "Giữ thanh công cụ" khi tắt gợi ý.
// Song sinh Android (cùng khoá App Group: `keepToolStrip`, giá trị `translate`).
import XCTest

final class StripToolsTests: XCTestCase {

    // MARK: phần thuần

    func testKeepToolStripPure() {
        XCTAssertEqual(KeepToolStrip.key, "keepToolStrip")   // cùng khoá Android
        XCTAssertFalse(KeepToolStrip.defaultValue, "mặc định tắt")
        XCTAssertFalse(KeepToolStrip.load(nil))
        let d = UserDefaults(suiteName: "vt.keepToolStrip.\(UUID().uuidString)")!
        XCTAssertFalse(KeepToolStrip.load(d), "chưa đặt ⇒ tắt")
        d.set(true, forKey: KeepToolStrip.key)
        XCTAssertTrue(KeepToolStrip.load(d))

        // Công tắc tắt ⇒ y như cũ: dải theo "Thanh gợi ý", không bao giờ có thanh công cụ.
        for blank in [false, true] {
            for sugg in [false, true] {
                XCTAssertEqual(KeepToolStrip.reservesStrip(showSuggestions: sugg, keep: false), sugg)
                XCTAssertFalse(KeepToolStrip.toolsOnly(showSuggestions: sugg, keep: false, blankField: blank))
            }
            // Gợi ý bật ⇒ công tắc không làm gì.
            XCTAssertTrue(KeepToolStrip.reservesStrip(showSuggestions: true, keep: true))
            XCTAssertFalse(KeepToolStrip.toolsOnly(showSuggestions: true, keep: true, blankField: blank))
        }
        // Gợi ý tắt + bật: dải giữ chỗ; ô thường có nút, ô nhạy cảm dải trống.
        XCTAssertTrue(KeepToolStrip.reservesStrip(showSuggestions: false, keep: true))
        XCTAssertTrue(KeepToolStrip.toolsOnly(showSuggestions: false, keep: true, blankField: false))
        XCTAssertFalse(KeepToolStrip.toolsOnly(showSuggestions: false, keep: true, blankField: true))
        // Mục trong app chỉ hiện khi tắt Thanh gợi ý.
        XCTAssertTrue(KeepToolStrip.settingVisible(showSuggestions: false))
        XCTAssertFalse(KeepToolStrip.settingVisible(showSuggestions: true))

        let spec = BackupSettings.all.first { $0.key == KeepToolStrip.key }
        if case .bool(let def)? = spec?.kind { XCTAssertFalse(def) } else { XCTFail("keepToolStrip phải là .bool trong sao lưu") }
        XCTAssertEqual(SettingsIndex.all.filter { $0.key == KeepToolStrip.key }.count, 1)
        XCTAssertEqual(SettingsIndex.entry(forKey: KeepToolStrip.key)?.location, .page(.suaLoi))
        XCTAssertNotNil(L10n.en[SettingCaption.keepToolStrip])
        XCTAssertTrue(SettingCaption.all.contains(SettingCaption.keepToolStrip))
    }

    func testEmojiPlacementTranslatePure() {
        XCTAssertEqual(EmojiKeyPlacement.parse("translate"), .translate)   // cùng giá trị Android
        XCTAssertEqual(EmojiKeyPlacement.translate.rawValue, "translate")
        // Như Thanh trên: rời hàng đáy khi thanh hiện; iPad giữ hàng stock; thanh ẩn ⇒ 😊 ở hàng đáy.
        XCTAssertTrue(EmojiKeyPlacement.emojiInBar(.translate, barShown: true, pad: false))
        XCTAssertTrue(EmojiKeyPlacement.dropsBottomKey(.translate, barShown: true, pad: false))
        XCTAssertFalse(EmojiKeyPlacement.dropsBottomKey(.translate, barShown: false, pad: false))
        XCTAssertFalse(EmojiKeyPlacement.dropsBottomKey(.translate, barShown: true, pad: true))

        // Ô trên thanh: Dịch khi dịch dùng được, không thì lùi về 😊.
        XCTAssertEqual(EmojiKeyPlacement.stripButton(.translate, barShown: true, pad: false, translateAvailable: true), .translate)
        XCTAssertEqual(EmojiKeyPlacement.stripButton(.translate, barShown: true, pad: false, translateAvailable: false), .emoji)
        XCTAssertNil(EmojiKeyPlacement.stripButton(.translate, barShown: false, pad: false, translateAvailable: true))
        XCTAssertNil(EmojiKeyPlacement.stripButton(.translate, barShown: true, pad: true, translateAvailable: true))
        for avail in [false, true] {
            XCTAssertEqual(EmojiKeyPlacement.stripButton(.top, barShown: true, pad: false, translateAvailable: avail), .emoji)
            XCTAssertNil(EmojiKeyPlacement.stripButton(.bottom, barShown: true, pad: false, translateAvailable: avail))
            XCTAssertNil(EmojiKeyPlacement.stripButton(.hidden, barShown: true, pad: false, translateAvailable: avail))
        }

        // Bộ chọn trong app: "Dịch" chỉ khi dịch dùng được; giá trị lưu hiện như "Thanh trên" nếu không.
        XCTAssertEqual(EmojiKeyPlacement.choices(translateAvailable: true), [.bottom, .top, .translate, .hidden])
        XCTAssertEqual(EmojiKeyPlacement.choices(translateAvailable: false), [.bottom, .top, .hidden])
        XCTAssertEqual(EmojiKeyPlacement.displayed(.translate, translateAvailable: false), .top)
        XCTAssertEqual(EmojiKeyPlacement.displayed(.translate, translateAvailable: true), .translate)
        for p in [EmojiKeyPlacement.bottom, .top, .hidden] {
            XCTAssertEqual(EmojiKeyPlacement.displayed(p, translateAvailable: false), p)
        }
        for p in EmojiKeyPlacement.allCases { XCTAssertNotNil(L10n.en[p.label], p.label) }

        let spec = BackupSettings.all.first { $0.key == EmojiKeyPlacement.key }
        if case .string(_, let allowed)? = spec?.kind {
            XCTAssertTrue(allowed.contains("translate"))
        } else { XCTFail("emojiKeyPlacement phải là .string") }
    }

    func testTranslatePopupFrame() {
        let anchor = CGRect(x: 310, y: 0, width: 40, height: 36)
        let f = KeyboardView.translatePopupFrame(anchor: anchor, rows: 3, width: 160, viewWidth: 390, rowHeight: 40)
        XCTAssertEqual(f.maxX, anchor.maxX, "mép phải canh nút")
        XCTAssertGreaterThan(f.minY, anchor.maxY, "thả xuống dưới nút (dải ở đỉnh bàn phím)")
        XCTAssertEqual(f.height, 120)
        // Bảng rộng hơn chỗ trống bên trái ⇒ kẹp trong bàn phím.
        let wide = KeyboardView.translatePopupFrame(anchor: CGRect(x: 10, y: 0, width: 40, height: 36), rows: 1,
                                                    width: 200, viewWidth: 390)
        XCTAssertGreaterThanOrEqual(wide.minX, 4)
        let huge = KeyboardView.translatePopupFrame(anchor: anchor, rows: 1, width: 900, viewWidth: 390)
        XCTAssertLessThanOrEqual(huge.maxX, 390)
        XCTAssertGreaterThanOrEqual(huge.minX, 0)
    }

    // MARK: bố cục thật

    @MainActor private func makeKeyboard() -> (KeyboardView, UIView) {
        let kb = KeyboardView(needsGlobe: false, inputController: nil) { _ in }
        let host = UIView(frame: CGRect(x: 0, y: 0, width: 390, height: 320))
        host.addSubview(kb)
        kb.frame = host.bounds
        kb.layoutIfNeeded()
        return (kb, host)
    }

    /// Gợi ý tắt + "Giữ thanh công cụ": dải cao như khi bật gợi ý, có nút, không gợi ý.
    /// Công tắc tắt (toolStrip false / dải không giữ chỗ) ⇒ y như cũ: dải 0, không nút.
    @MainActor func testToolStripKeepsHeightAndButtons() throws {
        let (on, hostOn) = makeKeyboard()
        on.setClipboardButton(visible: true)
        on.setSuggestionsEnabled(true)
        on.layoutIfNeeded()
        let heightOn = on.requestedHeight

        let (off, hostOff) = makeKeyboard()
        off.setClipboardButton(visible: true)
        off.setSuggestionsEnabled(false, reserveStrip: false)
        off.layoutIfNeeded()
        let heightOff = off.requestedHeight
        XCTAssertLessThan(heightOff, heightOn)
        XCTAssertNil(off.debugStripLayout().clip)

        // toolStrip mà dải không giữ chỗ (công tắc tắt) ⇒ không đổi gì.
        off.setSuggestionsEnabled(false, reserveStrip: false, toolStrip: true)
        off.layoutIfNeeded()
        XCTAssertEqual(off.requestedHeight, heightOff)
        XCTAssertNil(off.debugStripLayout().clip)

        let (kb, host) = makeKeyboard()
        kb.setClipboardButton(visible: true)
        kb.setSuggestionsEnabled(false, reserveStrip: true, toolStrip: true)
        kb.layoutIfNeeded()
        XCTAssertEqual(kb.requestedHeight, heightOn, "giữ đúng chiều cao dải")
        XCTAssertFalse(kb.suggestionsShownState, "thanh gợi ý vẫn tắt ⇒ không tính gợi ý")
        XCTAssertNotNil(kb.debugStripLayout().clip, "📋 vẫn có")
        XCTAssertTrue(kb.clipboardToggleOnStrip, "bảng clipboard coi dải công cụ là dải đang hiện")
        if UIDevice.current.userInterfaceIdiom != .pad {
            XCTAssertTrue(kb.debugBurgerVisible, "ô mép trái (☰ / một tay) vẫn có")
        }
        kb.dismissButtonEnabled = true; kb.layoutIfNeeded()
        XCTAssertNotNil(kb.debugDismissButton, "⌄ có khi bật")

        // Ô nhạy cảm (dải trống): không nút trừ ⌄ — như khi bật gợi ý.
        kb.setSuggestionsEnabled(false, reserveStrip: true, toolStrip: false)
        kb.layoutIfNeeded()
        XCTAssertNil(kb.debugStripLayout().clip)
        XCTAssertFalse(kb.clipboardToggleOnStrip)
        XCTAssertNotNil(kb.debugDismissButton)
        withExtendedLifetime((hostOn, hostOff, host)) {}
    }

    /// "Nút emoji" = Thanh trên / Dịch cũng lên dải công cụ (gợi ý tắt).
    @MainActor func testEmojiButtonOnToolStrip() throws {
        try XCTSkipIf(UIDevice.current.userInterfaceIdiom == .pad, "iPad giữ hàng đáy stock")
        let (kb, host) = makeKeyboard()
        kb.emojiKeyPlacement = .top
        kb.setSuggestionsEnabled(false, reserveStrip: true, toolStrip: true)
        kb.layoutIfNeeded()
        XCTAssertNil(kb.debugControl("Emoji"), "😊 rời hàng đáy")
        XCTAssertEqual(kb.debugEmojiBarButton?.accessibilityLabel, "Emoji")
        kb.setSuggestionsEnabled(false, reserveStrip: false)
        kb.layoutIfNeeded()
        XCTAssertNil(kb.debugEmojiBarButton)
        XCTAssertNotNil(kb.debugControl("Emoji"), "không có dải ⇒ 😊 về hàng đáy")
        withExtendedLifetime(host) {}
    }

    /// Nút Dịch: chạm = chip "Dịch ↔ …"; giữ = bảng ngôn ngữ chọn nhanh; dịch không dùng được ⇒ 😊.
    @MainActor func testTranslateStripButton() throws {
        try XCTSkipIf(UIDevice.current.userInterfaceIdiom == .pad, "iPad giữ hàng đáy stock")
        let (kb, host) = makeKeyboard()
        var calls: [String] = []
        kb.onTranslate = { calls.append("main") }
        kb.onTranslateTo = { calls.append($0) }
        kb.emojiKeyPlacement = .translate
        kb.setSuggestionsEnabled(true)
        kb.layoutIfNeeded()

        // Chip Dịch ẩn (chưa Plus / iOS < 26) ⇒ 😊 như Thanh trên.
        kb.translateChipLabel = nil
        kb.layoutIfNeeded()
        let emoji = try XCTUnwrap(kb.debugEmojiBarButton)
        XCTAssertEqual(emoji.accessibilityLabel, "Emoji")
        XCTAssertTrue(kb.debugHoldStripTranslate().isEmpty)

        kb.translateChipLabel = "Dịch ↔ English"
        kb.layoutIfNeeded()
        let btn = try XCTUnwrap(kb.debugEmojiBarButton)
        XCTAssertEqual(btn.accessibilityLabel, L("Dịch"))
        XCTAssertNil(kb.debugControl("Emoji"), "không có 😊 ở hàng đáy")
        btn.sendActions(for: .touchUpInside)
        XCTAssertEqual(calls, ["main"])
        XCTAssertEqual(kb.debugPlaneName, "letters", "không mở bảng emoji")

        // Không có ngôn ngữ chọn nhanh ⇒ giữ không làm gì.
        XCTAssertTrue(kb.debugHoldStripTranslate().isEmpty)
        XCTAssertFalse(kb.debugTranslatePopupOpen)

        kb.translateExtraChips = [("Dịch ↔ 日本語", "ja"), ("Dịch ↔ Français", "fr")]
        let items = kb.debugHoldStripTranslate()
        XCTAssertEqual(items.map { $0.title(for: .normal) }, ["Dịch ↔ 日本語", "Dịch ↔ Français"])
        XCTAssertTrue(kb.debugTranslatePopupOpen)
        items[1].sendActions(for: .touchUpInside)
        XCTAssertEqual(calls, ["main", "fr"])
        XCTAssertFalse(kb.debugTranslatePopupOpen, "chọn xong ⇒ đóng bảng")

        // Bảng đang mở mà thanh tắt ⇒ đóng.
        _ = kb.debugHoldStripTranslate()
        kb.setSuggestionsEnabled(false, reserveStrip: false)
        XCTAssertFalse(kb.debugTranslatePopupOpen)
        withExtendedLifetime(host) {}
    }

    // MARK: chip phản hồi giữa thanh công cụ (câu báo Dịch / hoàn tác)

    func testToolStripChipPure() {
        // Không phải thanh công cụ ⇒ không bao giờ có chip (thanh gợi ý tự lo / không có dải).
        XCTAssertNil(KeepToolStrip.chip(toolStrip: false, composing: false, notice: "Đang dịch…", toolUndo: true))
        // Không có gì ⇒ giữa trống.
        XCTAssertNil(KeepToolStrip.chip(toolStrip: true, composing: false, notice: nil, toolUndo: false))
        XCTAssertEqual(KeepToolStrip.chip(toolStrip: true, composing: false, notice: "Đang dịch…", toolUndo: false),
                       .notice("Đang dịch…"))
        XCTAssertEqual(KeepToolStrip.chip(toolStrip: true, composing: false, notice: nil, toolUndo: true), .toolUndo)
        // Câu báo thắng hoàn tác (như thanh gợi ý: chip thông báo Dịch đứng đầu).
        XCTAssertEqual(KeepToolStrip.chip(toolStrip: true, composing: false, notice: "Không dịch được", toolUndo: true),
                       .notice("Không dịch được"))
        // Đang gõ dở ⇒ không chip (như thanh gợi ý: chỉ khi composed rỗng).
        XCTAssertNil(KeepToolStrip.chip(toolStrip: true, composing: true, notice: "Đang dịch…", toolUndo: true))
    }

    /// View: chip chỉ hiện trên thanh công cụ, chỉ đúng chip đó; bỏ chip ⇒ giữa trống lại.
    @MainActor func testToolStripChipView() throws {
        let (kb, host) = makeKeyboard()
        var notice = KeyboardView.SuggestionSet()
        notice.actionLabel = "Đang dịch…"; notice.actionPayload = KeyboardView.translateNoticeToken

        // Gợi ý tắt hẳn (không giữ thanh) ⇒ bỏ qua.
        kb.setSuggestionsEnabled(false, reserveStrip: false)
        kb.showToolStripChip(notice); kb.layoutIfNeeded()
        XCTAssertEqual(kb.debugVisibleSlotTexts, [])

        kb.setSuggestionsEnabled(false, reserveStrip: true, toolStrip: true)
        kb.layoutIfNeeded()
        XCTAssertEqual(kb.debugVisibleSlotTexts, [], "giữa thanh công cụ trống")
        // showSuggestions thường vẫn bị chặn (gợi ý tắt).
        kb.showSuggestions(.init(nextWords: ["một", "hai", "ba"]))
        XCTAssertEqual(kb.debugVisibleSlotTexts, [])

        var tapped: [String] = []
        kb.onSuggestion = { tapped.append($0) }
        kb.showToolStripChip(notice); kb.layoutIfNeeded()
        XCTAssertEqual(kb.debugVisibleSlotTexts, ["Đang dịch…"])
        let i = try XCTUnwrap(kb.debugSlotPayloads().firstIndex(of: KeyboardView.translateNoticeToken))
        kb.debugSlotControl(i).sendActions(for: .touchUpInside)
        XCTAssertEqual(tapped, [KeyboardView.translateNoticeToken], "chạm như chip thường")

        var undo = KeyboardView.SuggestionSet()
        undo.restoreLabel = "\u{21A9}\u{FE0E} Hoàn tác"; undo.restorePayload = KeyboardView.toolUndoToken
        kb.showToolStripChip(undo); kb.layoutIfNeeded()
        XCTAssertEqual(kb.debugVisibleSlotTexts, ["\u{21A9}\u{FE0E} Hoàn tác"])

        kb.showToolStripChip(nil); kb.layoutIfNeeded()
        XCTAssertEqual(kb.debugVisibleSlotTexts, [])
        // Đổi ô / hiện lại ⇒ chip cũ không sót.
        kb.showToolStripChip(notice)
        kb.setSuggestionsEnabled(false, reserveStrip: true, toolStrip: true); kb.layoutIfNeeded()
        XCTAssertEqual(kb.debugVisibleSlotTexts, [])
        withExtendedLifetime(host) {}
    }

    /// Controller thật: gợi ý tắt + "Giữ thanh công cụ" ⇒ câu báo lên giữa thanh, mất ở phím kế.
    @MainActor func testControllerNoticeOnToolStripClearsOnNextKey() throws {
        let saved = UserDefaultsProvider.shared
        defer { UserDefaultsProvider.shared = saved }
        if let u = ClipboardHistory.defaultFileURL { try? FileManager.default.removeItem(at: u) }
        let d = KeyboardBenchTests.makeDefaults("TOOLSTRIP")
        d.set(false, forKey: "showSuggestions")
        d.set(true, forKey: KeepToolStrip.key)
        UserDefaultsProvider.shared = d
        let rig = KeyboardBenchTests.Rig()
        rig.vc.debugFullAccess = true
        defer {
            rig.close()
            d.removePersistentDomain(forName: "vt-bench-TOOLSTRIP")
        }
        let kb = rig.vc.debugKeyboard
        kb.layoutIfNeeded()
        XCTAssertFalse(kb.suggestionsShownState, "gợi ý tắt")
        XCTAssertEqual(kb.debugVisibleSlotTexts, [], "giữa thanh trống")
        // Câu báo qua đường thật (ô "+" của ☰, không có gì để thêm) — cùng chip với câu báo Dịch.
        rig.vc.debugAddTemplate()
        let n = try XCTUnwrap(rig.vc.debugBarNotice)
        kb.layoutIfNeeded()
        XCTAssertEqual(kb.debugVisibleSlotTexts, [n])
        // Phím kế ⇒ câu báo mất, giữa thanh trống lại.
        kb.benchSpace()
        kb.layoutIfNeeded()
        XCTAssertNil(rig.vc.debugBarNotice)
        XCTAssertEqual(kb.debugVisibleSlotTexts, [])
    }
}
