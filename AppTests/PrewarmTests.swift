import XCTest
@testable import VietTelex
@testable import TelexCore

// Đợt tối ưu 24/12/2026 (macOS): nạp sẵn lúc khởi động + nhớ kết quả tìm kiếm lặp lại.
// Mỗi cache ở đây có một luật làm mới và một test khoá luật đó; phần nạp sẵn có test
// chứng minh nó không đổi một ký tự nào người dùng gõ ra.
final class PrewarmTests: XCTestCase {

    // MARK: Nạp sẵn engine — không đổi kết quả gõ

    /// Gõ `keys` qua một engine MỚI (cờ mặc định của app), dấu cách chốt từ như đường phím thật.
    private func typed(_ keys: String, flags: AppState.EngineFlags = AppState.EngineFlags()) -> String {
        var engine = TelexEngine()
        engine.apply(flags)
        var out = ""
        for ch in keys {
            if ch == " " {
                out += engine.commitText(autoRestore: flags.autoRestore, boundary: " ") + " "
                engine.noteBoundaryCharacter(" ")
            } else {
                _ = engine.feed(ch)
            }
        }
        return out + engine.composed
    }

    func testPrewarmLeavesTypingOutputUntouched() {
        // Câu thử trộn Việt–Anh, có khôi phục tiếng Anh và ngữ cảnh — đúng các nhánh
        // dùng bảng mà Prewarm dựng sẵn. Kết quả phải Y HỆT trước và sau khi nạp sẵn,
        // và y hệt sau lần nạp thứ hai (engine nạp sẵn là engine riêng, bỏ đi khi xong).
        let keys = "tooi ddang gox tieengs vieejt the windows google his list dduwowcj khoong"
        var vni = AppState.EngineFlags(); vni.vniMode = true
        let vniKeys = "to6i d9ang go4 tie61ng vie65t"

        let before = typed(keys), beforeVNI = typed(vniKeys, flags: vni)
        XCTAssertGreaterThan(Prewarm.run(), 0)
        XCTAssertEqual(typed(keys), before)
        XCTAssertEqual(typed(vniKeys, flags: vni), beforeVNI)
        _ = Prewarm.run()
        XCTAssertEqual(typed(keys), before)

        // Mốc tuyệt đối: nếu Prewarm (hay bất cứ gì) làm lệch bảng luật thì các từ này sai.
        XCTAssertTrue(before.hasPrefix("tôi đang gõ tiếng việt "), before)
        XCTAssertTrue(before.hasSuffix("được không"), before)
        XCTAssertEqual(beforeVNI, "tôi đang gõ tiếng việt")
    }

    func testPrewarmRunsEverySampleToTheEnd() {
        // Số phím trả về = độ dài các câu mẫu (ba lượt) + số lần xoá lùi từ cuối: lượt
        // nào thoát sớm (crash guard, engine từ chối) thì con số hụt đi.
        let minimum = Prewarm.telexSample.count * 2 + Prewarm.vniSample.count
        XCTAssertGreaterThanOrEqual(Prewarm.run(), minimum)
    }

    func testPrewarmIsSafeFromSeveralThreadsAtOnce() {
        // Lúc khởi động nó chạy ở luồng nền trong khi phím thật có thể tới trên luồng
        // tap/main: mọi thứ nó đụng là bảng tĩnh bất biến. Chạy chồng nhau không được
        // crash và không được làm lệch kết quả gõ.
        let expected = typed("vieetj nam ddaats nuwowcs")
        DispatchQueue.concurrentPerform(iterations: 8) { _ in _ = Prewarm.run() }
        XCTAssertEqual(typed("vieetj nam ddaats nuwowcs"), expected)
        XCTAssertEqual(expected, "việt nam đất nước")
    }

    // MARK: typing-modes.yml đọc một lần cho cả rule chính xác lẫn wildcard

    func testSplitRulesSeparatesExactFromWildcard() {
        let rules = AppState.splitRules([
            "com.example.term": "tap",
            "com.example.notes": "inPlace",
            "com.example.games.*": "passthrough",
            "com.example.auto": "auto",          // "auto" không phải rule
            "com.example.typo": "tap  # kênh dev",   // lớp lỗi 30/07/2026: comment cùng dòng
            "com.example.bad.*": "nonsense",
        ])
        XCTAssertEqual(rules.exact, ["com.example.term": .tap, "com.example.notes": .inPlace])
        XCTAssertEqual(rules.wildcard.map(\.prefix), ["com.example.games."])
        XCTAssertEqual(rules.wildcard.first?.mode, .passthrough)
        // Rule chính xác đọc không ra mode phải được nêu tên (ghi log fault), không rơi im lặng.
        XCTAssertEqual(rules.unknown.sorted(), ["com.example.auto", "com.example.typo"])
    }

    func testSplitRulesFallsBackToTerminalsWhenTheFileIsMissing() {
        // File thiếu/hỏng: lời hứa cốt lõi (tiếng Việt trong terminal) vẫn phải còn.
        let rules = AppState.splitRules(nil)
        XCTAssertEqual(rules.exact, ["com.apple.Terminal": .tap, "com.googlecode.iterm2": .tap])
        XCTAssertTrue(rules.wildcard.isEmpty)
    }

    func testWildcardOrderIsLongestPrefixFirstAndStable() {
        // Hai prefix lồng nhau: prefix cụ thể hơn phải thắng, và thứ tự không được phụ
        // thuộc thứ tự duyệt Dictionary (khác nhau giữa các lần chạy process).
        let dict = ["com.vendor.*": "passthrough", "com.vendor.editor.*": "inPlace", "com.aaa.*": "tap"]
        for _ in 0..<20 {
            let w = AppState.splitRules(dict).wildcard
            XCTAssertEqual(w.map(\.prefix), ["com.vendor.editor.", "com.vendor.", "com.aaa."])
            XCTAssertEqual(w.first { "com.vendor.editor.app".hasPrefix($0.prefix) }?.mode, .inPlace)
        }
    }

    func testBundledRulesResolveTheSameAfterPrewarm() {
        // Bảng đã ship, qua đúng đường nạp sẵn: rule chính xác, wildcard, và các Set theo mode.
        AppState.prewarmRules()
        XCTAssertEqual(AppState.exactRuleMode("com.apple.Terminal"), .tap)
        XCTAssertEqual(AppState.exactRuleMode("com.googlecode.iterm2"), .tap)
        XCTAssertTrue(AppState.builtInFallbackApps.contains("com.apple.Terminal"))
        XCTAssertNil(AppState.exactRuleMode("com.example.khong-co-rule"))
        XCTAssertEqual(AppState.wildcardMode("com.valvesoftware.steam"), .passthrough)
        XCTAssertEqual(AppState.wildcardMode("com.apple.Safari.WebApp.0123"), .inPlace)
        XCTAssertNil(AppState.wildcardMode("com.example.khong-co-rule"))
        XCTAssertTrue(AppState.isBuiltInPassthrough("com.valvesoftware.steam"))
    }

    // MARK: Bundle .lproj của ngôn ngữ giao diện — tìm một lần, đổi ngôn ngữ có hiệu lực ngay

    func testLocalizationBundleIsLookedUpOncePerLanguage() {
        let s = AppState.shared
        let saved = s.defaults.object(forKey: "uiLanguage")
        defer {
            if let saved { s.defaults.set(saved, forKey: "uiLanguage") }
            else { s.defaults.removeObject(forKey: "uiLanguage") }
        }
        s.uiLanguage = "vi"
        XCTAssertEqual(VTLocalized("General"), "Chung")
        s.uiLanguage = "en"
        XCTAssertEqual(VTLocalized("General"), "General")
        let lookups = LocalizationBundles.lookups
        // Cả hai ngôn ngữ đã được tìm: hàng trăm chuỗi tiếp theo không tìm lại bundle…
        for _ in 0..<200 {
            s.uiLanguage = "vi"; _ = VTLocalized("General")
            s.uiLanguage = "en"; _ = VTLocalized("Settings…")
        }
        XCTAssertEqual(LocalizationBundles.lookups, lookups)
        // …và cache KHÔNG làm chậm việc đổi ngôn ngữ: chuỗi ngay sau khi đổi đã theo ngôn ngữ mới.
        s.uiLanguage = "vi"
        XCTAssertEqual(VTLocalized("Settings…"), "Cài đặt…")
        s.uiLanguage = "en"
        XCTAssertEqual(VTLocalized("Settings…"), "Settings…")
        s.uiLanguage = "system"   // "Theo hệ thống": đi qua bundle chính, không qua cache
        XCTAssertFalse(VTLocalized("Settings…").isEmpty)
        XCTAssertEqual(LocalizationBundles.lookups, lookups)
    }

    func testMissingLocalizationIsRememberedAndFallsBackToTheKey() {
        let lang = "zz-khong-co"
        XCTAssertNil(LocalizationBundles.bundle(for: lang))
        let lookups = LocalizationBundles.lookups
        XCTAssertNil(LocalizationBundles.bundle(for: lang))
        XCTAssertEqual(LocalizationBundles.lookups, lookups, "ngôn ngữ không có .lproj cũng không tìm lại")

        let s = AppState.shared
        let saved = s.defaults.object(forKey: "uiLanguage")
        defer {
            if let saved { s.defaults.set(saved, forKey: "uiLanguage") }
            else { s.defaults.removeObject(forKey: "uiLanguage") }
        }
        s.uiLanguage = lang
        // Như trước khi có cache: không có .lproj ⇒ bundle chính quyết (không crash, không rỗng).
        XCTAssertFalse(VTLocalized("Settings…").isEmpty)
    }
}
