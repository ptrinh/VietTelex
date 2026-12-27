// EngineBridge — pure glue between TelexEngine and an abstract text proxy.
// No UIKit: fully unit-testable with a mock proxy. The keyboard view calls
// press(_:); the bridge feeds the engine and applies the minimal diff
// (deleteBackward × N + insertText) — the exact edit model iOS gives us.
import Foundation
import TelexCore

/// The slice of UITextDocumentProxy the bridge needs.
protocol TextProxyLike {
    func insertText(_ text: String)
    func deleteBackward()
    var isSecure: Bool { get }
    /// Chữ trước con trỏ (UITextDocumentProxy.documentContextBeforeInput). nil =
    /// host không cho biết. Chỉ đọc trước lệnh xoá ≥ CompositionSync.verifyThreshold.
    var contextBeforeInput: String? { get }
    /// Chữ SAU con trỏ (documentContextAfterInput). nil = không biết / hết văn bản.
    /// Chỉ đọc ở đường sửa dấu từ đã gõ (không phải hot path).
    var contextAfterInput: String? { get }
    /// Đang có vùng chọn khác rỗng (selectedText, iOS 16+).
    var hasSelection: Bool { get }
    /// Dời con trỏ `utf16Offset` đơn vị (adjustTextPosition) — #209: sửa dấu khi con trỏ GIỮA từ dời
    /// con trỏ về cuối từ rồi thay cả từ. false = proxy không dời được (caller không sửa gì).
    func moveCaret(by utf16Offset: Int) -> Bool
}

extension TextProxyLike {
    func moveCaret(by utf16Offset: Int) -> Bool { false }
}

/// Shared settings (App Group on device; in-memory defaults in tests).
struct KeyboardSettings {
    // Defaults iOS (user 2026-07-24): Telex đơn giản BẬT + bỏ dấu tự do BẬT +
    // tự khôi phục tiếng Anh BẬT. (Khác macOS: simpleTelex mặc định tắt.)
    var freeMarking = true
    var simpleTelex = true
    var liveSpellCheck = true
    var autoRestore = true
    var quickTelex = false
    /// Gõ tắt phụ âm (issue #183) — xem `TelexEngine.consonantShorthand`. Mặc định TẮT.
    var consonantShorthand = false
    var modernTone = false
    /// Chính tả teencode (wá, zui, kó, bíe, thík, gòy, ừk) — mặc định TẮT như macOS
    /// 1.7.11 (maintainer 25/09/2026, issue #94).
    var teencode = false
    /// "Tự thêm dấu mũ" (issue #166): vietj → việt, benhj → bệnh khi vần không mũ không tồn tại.
    /// Mặc định TẮT (cùng macOS/Linux).
    var autoCircumflex = false
    var showSuggestions = true
    var learnWords = true      // đi theo showSuggestions (không còn toggle riêng)
    var filterSensitive = true
    var hapticFeedback = false // rung phím — chỉ hoạt động khi có Full Access
    /// Độ mạnh rung 10…100 (%), mặc định KeyHaptics.defaultPercent (30; trước 45) khi key vắng.
    var hapticStrength = KeyHaptics.defaultPercent
    /// Âm thanh phím riêng (KeySound) — mặc định TẮT (= click hệ thống như cũ). Cần Full Access.
    var keySound = false
    /// Âm lượng âm phím 0…100 (%), mặc định 50.
    var keySoundVolume = 50
    /// Kiểu âm phím (KeySoundStyle.rawValue): system ("iOS", click hệ thống)|subtle|wood|mechanical|typewriter|bubble|rock|pop|water|vintage|phao|jingle|piano|dantranh|trong|boo|guitar|custom.
    var keySoundStyle = KeySoundStyle.defaultStyle.rawValue
    /// Gợi ý sửa lỗi chạm trượt phím kề (AdjacentKeyFixer) — mặc định BẬT (25/09/2026).
    var autoFixAdjacent = true
    /// Quyết định theo ngữ cảnh (như macOS, mặc định BẬT): sau một từ tiếng Anh, từ
    /// mơ hồ kế tiếp giữ tiếng Anh ("he is" → he is, không phải "he í").
    var contextualEnglish = true
    /// "Tự sửa từ phía trước" (thử nghiệm, mặc định TẮT; chỉ hiện khi contextualEnglish
    /// bật): engine luôn quyết định sửa ngược tiếng Anh khi contextualEnglish bật
    /// (docs/DESIGN.md "Sửa ngược tiếng Anh"); công tắc này chọn TỰ ÁP (+ chip "Khôi
    /// phục", ⌫ ngay sau trả lại) thay vì chỉ MỜI qua chip trên thanh gợi ý.
    var retroEnglishAuto = false
    /// "Đoán từ trùng theo tần suất" (thử nghiệm, mặc định TẮT): engine `englishByFrequency`
    /// (đầu cụm "his" → His khi âm tiết Việt hiếm; từ kế cho thấy tiếng Việt ⇒ LẬT LẠI). Phép lật
    /// lại luôn tự áp (kể cả công tắc sửa ngược tắt, kể cả Enter — áp trước khi chèn ký tự).
    var englishByFrequency = false
    /// Sửa dấu từ đã gõ xong (mặc định BẬT, user 26/09/2026): ⌫ ngay sau space/dấu
    /// câu mở lại từ vừa chốt, và phím dấu thanh ngay sau một từ nạp lại từ đó.
    var reEditWord = true
    /// Gõ vuốt (thử nghiệm, mặc định TẮT): tắt ⇒ không dựng template, không theo dõi
    /// touchesMoved thêm — 0 RAM/CPU.
    var swipeTyping = false
    /// Vuốt ra từ tiếng Anh (công tắc con của Gõ vuốt) — mặc định BẬT: câu Việt chen từ
    /// Anh rất thường (check mail, gửi file); decoder nghiêng Việt + biên độ nên chỉ ra
    /// tiếng Anh khi hình vuốt thắng rõ / đang trong mạch Anh, từ điển chỉ nạp khi gõ vuốt
    /// bật. Giống Android.
    var swipeEnglish = true
    /// Giải mã vuốt bằng mô hình FUTO Swipe (thử nghiệm, mặc định TẮT — FutoSwipe.swift):
    /// tắt ⇒ không tải model. Giống Android Keys.SWIPE_FUTO.
    var swipeFuto = false
    /// Kiểu gõ VNI (mặc định TẮT = Telex): số 1–9/0 mang dấu KHI ĐANG SOẠN TỪ (hoặc sửa
    /// dấu từ ngay trước con trỏ); ngoài từ vẫn là số. Engine giống macOS (`vniMode`).
    var vniMode = false
    /// Chọn phím theo ngữ cảnh lúc chạm vùng biên 2 phím (TouchTarget) — thử nghiệm, mặc
    /// định BẬT (mô phỏng: lỗi phím giảm ~55%, người gõ chuẩn không tệ hơn). Giống Android.
    var smartTouch = true
    /// Gõ tắt (mặc định BẬT, bảng mặc định RỖNG như macOS — người dùng tự thêm hoặc bấm
    /// "Thêm bộ gợi ý" trong app). Bảng lưu App Group key "shortcuts" ([khoá: nội dung]).
    var shortcutsEnabled = true
    /// "Gõ tắt ở thanh địa chỉ" (#196) — mặc định TẮT: thanh địa chỉ (.webSearch) tự hoàn tất chữ.
    var shortcutsInAddressBar = false
    var shortcuts = ShortcutTable()
    /// Dùng Thay thế văn bản của iOS làm gõ tắt (SystemTextReplacement) — mặc định BẬT (chỉ
    /// đọc dữ liệu người dùng tự tạo). Tắt (hoặc tắt Gõ tắt) ⇒ không gọi UILexicon.
    var useSystemTextReplacement = true
    /// Chip "Thêm dấu" tự hiện sau dấu cách khi câu trước con trỏ gõ không dấu (Plus) —
    /// mặc định TẮT (27/09/2026, ưu tiên hiệu năng): tắt ⇒ không đọc context / không chạy
    /// AddTones ở mỗi dấu cách.
    var addTonesChip = false
    /// Chip số (đọc số thành chữ / định dạng tiền / máy tính) — mặc định BẬT; tắt ⇒ không
    /// đọc context sau chữ số.
    var numberChips = true
    /// "Gợi ý cả cụm từ" (#191, PhraseSuggest; cả ô từ kế tiếp) — mặc định TẮT; tắt ⇒ không tra thêm gì
    /// mỗi phím / mỗi dấu cách.
    var phraseSuggestions = false
    /// "Gợi ý tên riêng" (#191, ProperNames) — mặc định BẬT (dữ liệu nạp lười; tắt ⇒ không nạp, không tra).
    var properNameSuggestions = true
    /// "Gợi ý chữ gõ thô" (#191) — mặc định BẬT; tắt ⇒ khi đang gõ không có ô phím thô ("vieetj"),
    /// ứng viên dời trái (SuggestionSlots.literalSlot).
    var rawKeysSuggestion = true
    /// "Hiện kết quả phép tính": gõ "12*3=" → chip "36" ở slot đầu — mặc định BẬT; chỉ đọc
    /// context ngay sau phím "=", tắt ⇒ không làm gì.
    var mathResults = true
    /// Công cụ văn bản (Plus — thẻ "Công cụ" của bảng ☰) — mặc định BẬT;
    /// người dùng tắt được ở màn Plus / Gõ tắt & mẫu câu. Tắt ⇒ không chip, không làm gì.
    /// Giống Android Keys.TEXT_TOOLS_ENABLED.
    var textToolsEnabled = true
    /// "Sửa lỗi bằng Apple Intelligence" (Plus, iOS 26+ — AIAssist.swift) — mặc định TẮT; tắt ⇒
    /// không đọc vùng chọn, không nạp VTIntelligence, không prewarm model (0 chi phí).
    var aiProofread = false
    /// "Gợi ý cả khi ứng dụng tắt gợi ý" (#113, như nhiều bàn phím khác) — mặc định BẬT: ô
    /// autocorrection = .no không nhạy cảm vẫn gợi ý chữ (không tự sửa, không học). Tắt ⇒
    /// như cũ: chỉ thanh công cụ (StripMode.tools). Song sinh Android `suggestInNoSuggestFields`.
    var suggestInNoSuggestFields = true
    /// Emoji trên thanh gợi ý khi đang gõ — mặc định BẬT; tắt ⇒ không tra bảng emoji mỗi phím.
    var emojiSuggest = true
    /// "Số từ gợi ý" (SuggestionCount): 0 = Tự động (3 ô), 1…5. Song sinh Android.
    var suggestionCount = SuggestionCount.auto
    /// Nút "Dán" nội dung vừa copy trên thanh gợi ý — mặc định BẬT; tắt ⇒ không hỏi
    /// UIPasteboard (XPC) ở đầu từ.
    var pasteButton = true
    /// Tự động viết hoa đầu câu (auto-shift) — mặc định BẬT. Bàn phím bên thứ ba không đọc
    /// được công tắc Tự động viết hoa của iOS nên có công tắc riêng; tắt ⇒ không đọc context.
    var autoCapitalize = true
    /// Vuốt phím cách đổi Tiếng Việt ↔ Tiếng Anh (mặc định TẮT ⇒ luôn Tiếng Việt).
    var spaceSwipeLanguage = false
    /// "Độ nhạy con trỏ" khi giữ phím cách (TrackpadSpeed, mặc định Vừa). Song sinh Android.
    var trackpadSpeed = TrackpadSpeed.defaultValue
    /// Tự thêm dấu cách sau . , ? ! ; : (AutoSpace) — mặc định TẮT; tắt ⇒ không đọc context.
    var autoSpaceAfterPunct = false
    /// "Bấm cách 2 lần ra dấu chấm" (DoubleSpacePeriod, #216) — mặc định BẬT. Bàn phím bên thứ ba không
    /// đọc được công tắc "." của iOS nên có công tắc riêng. Giống Android.
    var doubleSpacePeriod = DoubleSpacePeriod.defaultValue
    /// "Vuốt phím để sao chép/dán" (KeyCommandGesture) — mặc định TẮT ⇒ router không theo dõi gì thêm.
    var swipeKeyCommands = false
    /// Tự sửa từ gõ sai ở dấu cách (AutoCorrect) — thử nghiệm, mặc định TẮT. Giống Android.
    var autoCorrect = false
    /// Giữ q…p ra 1…0 (chỉ khi hàng phím số TẮT) — mặc định BẬT. KeyAlternates.
    var longPressNumbers = true
    /// Giữ a–l, z–m ra ký hiệu — mặc định TẮT. KeyAlternates.
    var longPressSymbols = false
    /// Vuốt phím xuống ra ký tự phụ (cùng bảng với giữ phím; tắt khi Gõ vuốt bật) — mặc định TẮT.
    var flickDownAlternates = false
    /// "Giữ Shift để gõ số và ký hiệu" (ShiftHold) — mặc định BẬT. Giống Android.
    var holdShiftSymbols = true
    /// "Gửi kèm biểu tượng" (TemplateSend, #231) — mặc định TẮT ⇒ chèn mẫu câu y như cũ. Giống Android.
    var templatesSendLabel = false

    #if DEBUG
    /// Test: số lần load() (mỗi lần hiện bàn phím đúng MỘT lần — KeyboardStartupTests).
    nonisolated(unsafe) static var debugLoadCount = 0
    #endif
    /// Dấu hiệu "app / bàn phím đã từng chạy" bàn phím thấy được (app dùng tập rộng hơn, kèm key sao lưu).
    static let keySoundMigrationMarkers: Set<String> = KeyGeometry.StockSize.userStateKeys
        .union(OnboardingFlow.appLaunchMarkers).union(["keySoundVolume", "keySoundStyle"])
    /// Kết quả migration khi bàn phím KHÔNG ghi được App Group (thiếu Toàn quyền): áp trong bộ nhớ, tính một
    /// lần mỗi process (không quét App Group mỗi lần hiện). App chạy là ghi thật.
    nonisolated(unsafe) private static var keySoundMigrationMemo: (id: ObjectIdentifier, writes: [String: Any])?
    /// #210 phía bàn phím (KeySoundMigration): bàn phím có thể chạy bản mới TRƯỚC khi app được mở.
    static func keySoundMigration(_ d: UserDefaults) -> [String: Any]? {
        if d.bool(forKey: KeySoundMigration.flagKey) { return nil }
        if let m = keySoundMigrationMemo, m.id == ObjectIdentifier(d) { return m.writes }
        guard let w = KeySoundMigration.migrateIfNeeded(d, markers: keySoundMigrationMarkers) else { return nil }
        if !d.bool(forKey: KeySoundMigration.flagKey) { keySoundMigrationMemo = (ObjectIdentifier(d), w) }
        return w
    }

    static func load() -> KeyboardSettings {
        #if DEBUG
        debugLoadCount += 1
        #endif
        var s = KeyboardSettings()
        guard let d = UserDefaultsProvider.shared else { return s }
        if d.object(forKey: "freeMarking") != nil { s.freeMarking = d.bool(forKey: "freeMarking") }
        if d.object(forKey: "simpleTelex") != nil { s.simpleTelex = d.bool(forKey: "simpleTelex") }
        if d.object(forKey: "liveSpellCheck") != nil { s.liveSpellCheck = d.bool(forKey: "liveSpellCheck") }
        if d.object(forKey: "autoRestore") != nil { s.autoRestore = d.bool(forKey: "autoRestore") }
        if d.object(forKey: "quickTelex") != nil { s.quickTelex = d.bool(forKey: "quickTelex") }
        if d.object(forKey: "consonantShorthand") != nil { s.consonantShorthand = d.bool(forKey: "consonantShorthand") }
        if d.object(forKey: "modernTone") != nil { s.modernTone = d.bool(forKey: "modernTone") }
        if d.object(forKey: "teencode") != nil { s.teencode = d.bool(forKey: "teencode") }
        if d.object(forKey: "autoCircumflex") != nil { s.autoCircumflex = d.bool(forKey: "autoCircumflex") }
        if d.object(forKey: "showSuggestions") != nil { s.showSuggestions = d.bool(forKey: "showSuggestions") }
        if d.object(forKey: "filterSensitive") != nil { s.filterSensitive = d.bool(forKey: "filterSensitive") }
        if d.object(forKey: "hapticFeedback") != nil { s.hapticFeedback = d.bool(forKey: "hapticFeedback") }
        if d.object(forKey: "hapticStrength") != nil { s.hapticStrength = max(10, min(100, d.integer(forKey: "hapticStrength"))) }
        if d.object(forKey: "keySound") != nil { s.keySound = d.bool(forKey: "keySound") }
        if d.object(forKey: "keySoundVolume") != nil { s.keySoundVolume = max(0, min(100, d.integer(forKey: "keySoundVolume"))) }
        if let v = d.string(forKey: "keySoundStyle"), KeySoundStyle(rawValue: v) != nil { s.keySoundStyle = v }
        if let w = keySoundMigration(d) {   // #210: một lần; đã chạy ⇒ chỉ một lần đọc bool
            if let v = w["keySound"] as? Bool { s.keySound = v }
            if let v = w["keySoundStyle"] as? String { s.keySoundStyle = v }
        }
        if d.object(forKey: "autoFixAdjacent") != nil { s.autoFixAdjacent = d.bool(forKey: "autoFixAdjacent") }
        if d.object(forKey: "contextualEnglish") != nil { s.contextualEnglish = d.bool(forKey: "contextualEnglish") }
        if d.object(forKey: RetroEnglishUI.autoKey) != nil { s.retroEnglishAuto = d.bool(forKey: RetroEnglishUI.autoKey) }
        if d.object(forKey: RetroEnglishUI.frequencyKey) != nil { s.englishByFrequency = d.bool(forKey: RetroEnglishUI.frequencyKey) }
        if d.object(forKey: "reEditWord") != nil { s.reEditWord = d.bool(forKey: "reEditWord") }
        if d.object(forKey: "swipeTyping") != nil { s.swipeTyping = d.bool(forKey: "swipeTyping") }
        if d.object(forKey: "swipeEnglish") != nil { s.swipeEnglish = d.bool(forKey: "swipeEnglish") }
        if d.object(forKey: "swipeFuto") != nil { s.swipeFuto = d.bool(forKey: "swipeFuto") }
        if d.object(forKey: "vniMode") != nil { s.vniMode = d.bool(forKey: "vniMode") }
        if d.object(forKey: "smartTouch") != nil { s.smartTouch = d.bool(forKey: "smartTouch") }
        if d.object(forKey: ShortcutFile.enabledKey) != nil { s.shortcutsEnabled = d.bool(forKey: ShortcutFile.enabledKey) }
        if s.shortcutsEnabled, let dict = d.dictionary(forKey: ShortcutFile.storeKey) as? [String: String] {
            s.shortcuts = ShortcutTable(dict)
        }
        if d.object(forKey: SystemTextReplacement.enabledKey) != nil {
            s.useSystemTextReplacement = d.bool(forKey: SystemTextReplacement.enabledKey)
        }
        let flags: [(String, WritableKeyPath<KeyboardSettings, Bool>)] = [
            ("addTonesChip", \.addTonesChip), ("numberChips", \.numberChips),
            ("phraseSuggestions", \.phraseSuggestions), ("properNameSuggestions", \.properNameSuggestions),
            ("rawKeysSuggestion", \.rawKeysSuggestion),
            ("shortcutsInAddressBar", \.shortcutsInAddressBar),
            ("mathResults", \.mathResults), ("textToolsEnabled", \.textToolsEnabled),
            (PlusFeature.aiProofreadKey, \.aiProofread),
            ("suggestInNoSuggestFields", \.suggestInNoSuggestFields),
            ("emojiSuggest", \.emojiSuggest), ("pasteButton", \.pasteButton),
            ("autoCapitalize", \.autoCapitalize), ("spaceSwipeLanguage", \.spaceSwipeLanguage),
            ("longPressNumbers", \.longPressNumbers), ("longPressSymbols", \.longPressSymbols),
            ("holdShiftSymbols", \.holdShiftSymbols), ("flickDownAlternates", \.flickDownAlternates),
            ("autoCorrect", \.autoCorrect), ("autoSpaceAfterPunct", \.autoSpaceAfterPunct),
            (DoubleSpacePeriod.key, \.doubleSpacePeriod),
            ("swipeKeyCommands", \.swipeKeyCommands), (TemplateSend.key, \.templatesSendLabel)]
        for (k, kp) in flags where d.object(forKey: k) != nil { s[keyPath: kp] = d.bool(forKey: k) }
        s.suggestionCount = SuggestionCount.load(d)
        s.trackpadSpeed = TrackpadSpeed.load(d)
        s.learnWords = s.showSuggestions   // bật gợi ý = bật học (quyết định 2026-07-24)
        return s
    }

    /// Công cụ văn bản hiện thật: đã mở khoá Plus VÀ công tắc người dùng bật.
    func textToolsActive(unlocked: Bool = PlusGate.isUnlocked(.textTools)) -> Bool {
        unlocked && textToolsEnabled
    }
}

/// Indirection so tests never touch the real App Group.
enum UserDefaultsProvider {
    nonisolated(unsafe) static var shared: UserDefaults? =
        UserDefaults(suiteName: AppFlavor.appGroup)
}

final class EngineBridge {
    private var engine = TelexEngine()
    private let settings: KeyboardSettings

    /// Field không autocorrect (mã/username, autocorrectionType == .no): gõ
    /// LITERAL, bỏ qua engine Telex — như field mật khẩu. (Tắt autoRestore thôi
    /// thì diacritic lại DÍNH, ngược ý.) Set theo field ở viewWillAppear.
    var passthrough = false

    /// Ô email (FieldTraits.emailCompose): Telex/VNI BẬT để tìm người nhận theo tên ("Sown" →
    /// "Sơn"), nhưng token có "@"/"." được trả về đúng phím thô và gõ thô tới hết token
    /// (EmailTokenGuard). Không gõ tắt / không với lại từ đã chốt (không viết lại chữ app chèn).
    var emailField = false { didSet { email.invalidate() } }
    private var email = EmailTokenGuard()
    private var emailActive: Bool { emailField && !englishMode }

    /// Cho phép "với" lại chữ CÓ SẴN trước con trỏ: phím dấu/mũ nạp lại từ ngay trước con
    /// trỏ (seed), nối tiếp mẩu từ, tự sửa. Controller TẮT ở omnibox (keyboardType
    /// .webSearch): inline autocomplete tự sửa chữ bên dưới mình. KHÔNG chặn ⌫ mở lại từ
    /// VỪA CHỐT (#148: thanh địa chỉ "go␣⌫s" phải ra "gó") — xem `canReopen`.
    var reachBackAllowed = true
    /// Engine đang giữ một từ ĐÃ GÕ XONG được lấy lại để sửa (⌫ mở lại, nạp từ trước con
    /// trỏ, gạch đ): phím `d` / `w` kế tiếp là SỬA từ đó chứ không phải gõ liền mạch, nên
    /// với ngược được cả khi "Bỏ dấu tự do" tắt (#169). Sống qua các phím còn biến đổi từ;
    /// phím nối chữ, ranh giới, ⌫, reset ⇒ tắt. Xem letterCore.
    private var editingFinishedWord = false

    /// Cho phép gõ tắt ở ô này. Controller TẮT ở omnibox (.webSearch: inline autocomplete
    /// tự viết lại chữ bên dưới). Ô URL/email/mật khẩu đã là passthrough.
    var shortcutsAllowed = true

    /// Lần bung gõ tắt gần nhất — ⌫ NGAY SAU đó trả lại đúng chữ đã gõ (một lần).
    private struct ExpansionUndo {
        let typed: String
        let expansion: String
        let boundary: String
        var autoCorrect = false
        /// Sửa ngược tiếng Anh vừa TỰ ÁP: typed = chữ cũ (kể cả ký tự ranh giới),
        /// expansion = chữ mới, boundary rỗng.
        var retro = false
    }
    /// Mọi thao tác đổi hoàn tác này (phím kế, reset…) cũng bỏ lời mời sửa ngược.
    private var expansionUndo: ExpansionUndo? { didSet { retroOffer = nil } }

    // MARK: sửa ngược tiếng Anh (RetroCorrection) — docs/DESIGN.md "Sửa ngược tiếng Anh"
    /// Phép sửa engine vừa đề xuất, công tắc "Tự sửa từ phía trước" TẮT ⇒ controller hiện
    /// chip (chữ đã sửa) tới phím kế; chạm ⇒ `applyRetroOffer`.
    private(set) var retroOffer: RetroCorrection?
    /// Phép sửa vừa TỰ ÁP còn hoàn tác được (chip "Khôi phục" / ⌫ ngay sau).
    var retroUndoAvailable: Bool { expansionUndo?.retro == true }
    /// ⌫ / chip vừa trả lại chữ trước lần tự sửa ngược (một lần — controller đọc rồi xoá).
    var revertedRetro = false
    /// boundary() vừa rồi đã bung gõ tắt / tự sửa (controller: không mời "hoàn tác khôi
    /// phục", học nội dung đã bung thay vì chữ tắt).
    private(set) var expandedAtLastBoundary = false

    /// Tự sửa từ gõ sai (AutoCorrect): phím thô của từ vừa gõ → từ sửa hoặc nil. Controller
    /// chỉ gắn khi công tắc BẬT và ô cho phép; nil ⇒ boundary không tốn thêm gì.
    var autoCorrector: ((String) -> String?)?
    /// ⌫ / chip vừa trả lại chữ gốc của một lần tự sửa: chữ gốc (một lần — controller đọc rồi xoá).
    var revertedAutoCorrect: String?
    /// Lần tự sửa còn hoàn tác được (chữ gốc, từ đã sửa) — chip "↩︎ chữ gốc" trên thanh gợi ý.
    var autoCorrectUndo: (original: String, fixed: String)? {
        guard let u = expansionUndo, u.autoCorrect else { return nil }
        return (u.typed, u.expansion)
    }

    /// Thao tác cuối của bridge là chèn ký tự ranh giới → chắc chắn ký tự trước con
    /// trỏ KHÔNG phải chữ: phím đầu từ mới khỏi phải đọc context (XPC) để thử seed.
    private var lastWasOwnBoundary = false

    /// Checkpoint của phím CHỮ gần nhất — để HUỶ đúng phím đó khi nó hoá ra là cử chỉ
    /// (iPad vuốt xuống / giữ phím ra ký tự phụ, vuốt phím lên ra lệnh; gõ vuốt thì chữ đầu
    /// được hoãn tới lúc nhấc nên không cần huỷ — #172). KHÔNG dùng ⌫: engine.backspace()
    /// xoá chữ cuối ĐANG HIỆN, không gỡ phím vừa gõ — "tieng" + vuốt s từng ra "tiến#"
    /// (26/09/2026). Mọi thao tác khác ngoài letter() đều xoá checkpoint.
    private struct LetterUndo {
        let engine: TelexEngine
        let removed: String      // chữ phím đó đã xoá khỏi màn hình
        let inserted: String     // chữ phím đó đã chèn
        let ownBoundary: Bool
        var swipe: SwipeOpen? = nil
        var settled: SettledCommit? = nil
        var enWord = ""
    }
    private var letterUndo: LetterUndo?
    /// Có ghi checkpoint huỷ phím chữ không. Controller chỉ bật khi có người dùng nó
    /// (iPad vuốt xuống / giữ phím ra ký tự phụ, vuốt phím lên ra lệnh); tắt ⇒ 0 copy engine
    /// mỗi phím.
    var letterUndoEnabled = true

    // MARK: gõ vuốt — từ vuốt là composition ĐANG MỞ (seed)
    /// Từ vuốt vừa chèn vẫn đang mở trong engine: phím dấu Telex sửa được, gợi ý thay
    /// được, ⌫ ĐẦU TIÊN (`fresh`) xoá cả từ. `accepted` = user đã chọn từ này trên thanh
    /// gợi ý (học weight 2 khi chốt).
    struct SwipeOpen: Equatable {
        var fresh = true
        var accepted = false
        /// Từ tiếng Anh chèn NGUYÊN VĂN (giai đoạn 3): engine trống, phím dấu Telex không
        /// sửa nó (phím chữ kế = dấu cách treo), ⌫ đầu xoá cả từ, chốt ⇒ học + ngữ cảnh Anh.
        var literal: String? = nil
        /// Vuốt KHOÁ gõ tắt ("vn"): `literal` là nội dung đã bung, đây là khoá (đúng hoa/thường
        /// như vuốt) — ⌫ đầu trả lại khoá như hoàn tác gõ tắt khi gõ tay.
        var shortcutKey: String? = nil
    }
    struct SettledCommit: Equatable {
        let word: String
        let accepted: Bool
    }
    private var swipeOpen: SwipeOpen?
    /// Từ vuốt đã chốt bởi phím chữ gõ tiếp (dấu cách treo) nhưng CHƯA giao cho caller
    /// học: phím đó có thể còn bị huỷ (nó là chữ đầu của một cú vuốt mới) — khi đó từ
    /// vuốt mở lại, học sớm là học hai lần. Caller lấy bằng `takeSettledCommit()` ở
    /// thao tác kế tiếp (lúc đó phím chữ kia không còn huỷ được).
    private var settledCommit: SettledCommit?

    /// Chế độ Tiếng Anh (vuốt phím cách): phím chữ chèn NGUYÊN VĂN (không Telex/VNI), từ đang
    /// gõ nằm ở `enWord` — gợi ý tiếng Anh, gõ tắt vẫn bung. Đổi giữa chừng qua `setEnglish`.
    private(set) var englishMode = false
    private var enWord = ""

    /// Bảng gõ tắt hiệu lực = settings.shortcuts (+ Thay thế văn bản iOS khi nạp xong).
    private var shortcutTable: ShortcutTable

    /// Bảng gõ tắt hiệu lực (từ vựng vuốt: SwipeVocab.setShortcuts) — rỗng khi tắt Gõ tắt.
    var effectiveShortcuts: ShortcutTable {
        settings.shortcutsEnabled ? shortcutTable : ShortcutTable()
    }

    /// Nội dung sẽ chèn khi VUỐT ra `word` (đã áp Shift: "vn" / "Vn" / "VN") — đúng như gõ
    /// `word` + dấu cách: chỉ khoá thuần chữ, theo công tắc Gõ tắt + ô cho phép (không ở ô
    /// passthrough / omnibox / email). nil = không phải khoá.
    func swipeShortcutExpansion(for word: String) -> String? {
        guard settings.shortcutsEnabled, shortcutsAllowed, !passthrough, !emailField,
              !shortcutTable.isEmpty, ShortcutTable.isWordKey(word) else { return nil }
        return shortcutTable.expansion(for: word)
    }

    /// Gộp Thay thế văn bản của iOS vào bảng gõ tắt (bảng VietTelex thắng khi trùng). Chỉ
    /// khi Gõ tắt + công tắc bật; controller gọi bất đồng bộ sau khi UILexicon trả về.
    func setSystemReplacements(_ system: [String: String]) {
        guard settings.shortcutsEnabled, settings.useSystemTextReplacement else { return }
        shortcutTable = SystemTextReplacement.merged(own: settings.shortcuts.entries, system: system)
        onShortcutsChanged?(shortcutTable)
    }

    /// Bảng gõ tắt hiệu lực vừa đổi (Thay thế văn bản iOS nạp xong) — controller nối vào từ vựng vuốt
    /// khi gõ vuốt bật; nil = không ai cần (0 việc).
    var onShortcutsChanged: ((ShortcutTable) -> Void)?

    init(settings: KeyboardSettings = .load()) {
        self.settings = settings
        self.shortcutTable = settings.shortcuts
        engine = EngineBridge.configuredEngine(settings)
    }

    /// Engine trống mang đúng cài đặt gõ của `settings` (bridge thật + làm ấm bảng tĩnh dùng chung một chỗ).
    static func configuredEngine(_ settings: KeyboardSettings) -> TelexEngine {
        var engine = TelexEngine()
        engine.freeMarking = settings.freeMarking
        engine.simpleTelex = settings.simpleTelex
        engine.liveSpellCheck = settings.liveSpellCheck
        // "goog" thay vì "gôg" giữa từ — chỉ khi tự khôi phục bật (boundary giữ nguyên).
        engine.eagerEnglishRestore = settings.autoRestore
        engine.quickTelex = settings.quickTelex
        engine.consonantShorthand = settings.consonantShorthand
        engine.modernTone = settings.modernTone
        engine.teencode = settings.teencode
        engine.autoCircumflex = settings.autoCircumflex
        engine.contextualEnglish = settings.contextualEnglish
        engine.vniMode = settings.vniMode
        // Cả hai chế độ (mời / tự áp) cần quyết định của engine; contextualEnglish tắt ⇒ không gì cả.
        engine.retroactiveEnglish = settings.contextualEnglish
        engine.englishByFrequency = settings.englishByFrequency
        return engine
    }

    /// A letter key ("a"…"z", already cased by the shift state).
    /// Phím chữ vừa rồi nối vào mẩu từ có sẵn trước con trỏ (continueWordBeforeCaret): (chữ trước con trỏ lúc
    /// đó, mẩu từ) — controller đọc lại ngữ cảnh từ trước (CompositionSync.contextBefore). nil = phím chữ thường.
    private(set) var continued: (before: String, word: String)?

    func letter(_ ch: Character, proxy: TextProxyLike) {
        letterUndo = nil
        expansionUndo = nil
        continued = nil
        guard !proxy.isSecure, !passthrough else {
            proxy.insertText(String(ch))
            letterUndo = LetterUndo(engine: engine, removed: "", inserted: String(ch),
                                    ownBoundary: lastWasOwnBoundary)
            return
        }
        if emailActive {
            if !email.synced { email.sync(context: proxy.contextBeforeInput) }
            if email.literal {                        // token địa chỉ: phím thô, ⌫ thường
                proxy.insertText(String(ch))
                email.appended(shown: String(ch), raw: String(ch))
                lastWasOwnBoundary = false
                return
            }
        }
        if swipeOpen != nil {
            letterAfterSwipe(ch, proxy: proxy)
            return
        }
        letterCore(ch, proxy: proxy)
        letterUndo?.settled = settledCommit
    }

    /// Đổi Tiếng Việt ↔ Tiếng Anh: chốt từ đang gõ như ranh giới rỗng (auto-restore, không
    /// gõ tắt, không chèn ký tự nào) rồi đổi chế độ. Trả từ đã chốt (caller học).
    @discardableResult
    func setEnglish(_ on: Bool, proxy: TextProxyLike) -> String {
        guard on != englishMode else { return "" }
        let final = isComposing ? boundary("", proxy: proxy, expand: false) : ""
        englishMode = on
        engine.reset(); engine.forgetLastCommit()
        // phím kế là đầu từ MỚI của ngôn ngữ kia — không nạp lại / nối vào từ vừa chốt
        enWord = ""; letterUndo = nil; swipeOpen = nil; lastWasOwnBoundary = true
        email.invalidate()
        return final
    }

    /// Vuốt phím cách khi đang gõ dở một từ (ONBOARDING-SPEC §7): đổi chế độ VÀ chuyển luôn
    /// từ đang soạn sang ngôn ngữ đích, từ vẫn mở. Sang EN ⇒ thay bằng đúng phím gốc đã gõ
    /// ("Hí" → "His", "vẻy" → "very"); sang VI ⇒ chạy lại phím gốc qua Telex/VNI ("His" →
    /// "Hí") — kể cả khi engine đã đóng băng tiếng Anh giữa từ. Khứ hồi trả đúng như cũ. Chỉ
    /// xoá/chèn đúng từ đó (CompositionSync.canDelete). Không có từ gõ tay đang soạn / từ vuốt
    /// còn mở (từ từ điển, phím gốc là phím tổng hợp) / ô email / chữ lệch / phím ngoài engine
    /// ⇒ false, KHÔNG đổi gì (caller dùng `setEnglish` như cũ). Port 1:1 Android.
    func convertComposing(toEnglish: Bool, proxy: TextProxyLike) -> Bool {
        guard toEnglish != englishMode, swipeOpen == nil, isComposing, !proxy.isSecure,
              !passthrough, !emailField else { return false }
        let shown = typedWord
        // Vuốt hiếm ⇒ luôn đối chiếu chữ trước con trỏ (threshold 1), không như hot path.
        guard CompositionSync.canDelete(shown.count, expected: shown,
                                        context: { proxy.contextBeforeInput }, threshold: 1) else { return false }
        let target: String
        if toEnglish {
            target = engine.rawKeystrokes
            guard !target.isEmpty else { return false }
            engine.reset(); engine.forgetLastCommit()
            enWord = target
        } else {
            let raw = enWord
            let snapshot = engine
            for ch in raw { _ = engine.feed(ch) }
            guard engine.rawKeystrokes == raw else { engine = snapshot; return false }  // phím engine không nhận / tràn
            target = engine.composed
            enWord = ""
        }
        englishMode = toEnglish
        letterUndo = nil; expansionUndo = nil; lastWasOwnBoundary = false
        email.invalidate()
        if target != shown {
            for _ in 0..<shown.count { proxy.deleteBackward() }
            proxy.insertText(target)
        }
        TouchLog.write("lang flick: convert word → \(toEnglish ? "en" : "vi")")
        return true
    }

    /// Vuốt phím cách đổi ngôn ngữ: `convertWord` (đang ở bảng chữ) và chuyển được ⇒ từ đang
    /// soạn đổi sang ngôn ngữ đích, vẫn mở (`convertComposing`); không thì như cũ — chốt từ rồi
    /// đổi (`setEnglish`). Trả từ đã chốt cho caller học ("" khi đã chuyển / không có từ).
    @discardableResult
    func flickLanguage(toEnglish: Bool, convertWord: Bool, proxy: TextProxyLike) -> String {
        if convertWord, convertComposing(toEnglish: toEnglish, proxy: proxy) { return "" }
        return setEnglish(toEnglish, proxy: proxy)
    }

    /// Kiểu gõ đang là VNI (controller định tuyến phím số qua `vniDigit`).
    var vniMode: Bool { settings.vniMode }

    /// Phím SỐ ở kiểu gõ VNI (hàng số hoặc plane 123). true = đã xử lý như phím của từ:
    /// đang soạn từ ⇒ feed engine (áp dấu khi áp được, không thì số nằm trong từ — "mp3",
    /// như macOS); engine trống ⇒ chỉ thử sửa dấu từ ngay trước con trỏ (1–5/0/7/8; 6/9 khi con
    /// trỏ GIỮA từ, #209).
    /// false = ngoài từ ⇒ caller chèn số như ký hiệu (boundary) — "2026" vẫn là số.
    func vniDigit(_ ch: Character, proxy: TextProxyLike) -> Bool {
        guard settings.vniMode, !englishMode, ch.isASCII, ch.isNumber, !proxy.isSecure, !passthrough else { return false }
        if emailActive, email.literal { return false }  // token địa chỉ: số là số
        if let open = swipeOpen {
            // Từ vuốt đang mở: số chỉ SỬA từ (dấu) — không sửa được ⇒ ranh giới (chốt từ +
            // số liền sau, không chèn dấu cách treo như phím chữ).
            guard open.literal == nil, !engine.isEmpty else { return false }
            let snapshot = engine
            let before = engine.composed
            let action = engine.feed(ch)
            if case .replace(let bs, let insert) = action, bs > 0,
               engine.composed != before + String(ch),
               safeToApply(action, expected: before, proxy: proxy) {
                letterUndo = nil
                apply(action, literal: String(ch), proxy: proxy)
                letterUndo = LetterUndo(engine: snapshot, removed: String(before.suffix(bs)),
                                        inserted: insert, ownBoundary: false,
                                        swipe: open, settled: settledCommit)
                swipeOpen = SwipeOpen(fresh: false, accepted: open.accepted)
                lastWasOwnBoundary = false
                return true
            }
            engine = snapshot
            return false
        }
        if !engine.isEmpty {
            letter(ch, proxy: proxy)
            return true
        }
        // 6 / 9 (mũ / đ) chỉ sửa khi con trỏ GIỮA từ (#209); cuối từ vẫn là số như cũ.
        let midOnly = ch == "6" || ch == "9"
        guard !lastWasOwnBoundary, settings.reEditWord, canReachBack,
              isReEditKey(ch) || isVowelReEditKey(ch) || midOnly else {
            return false
        }
        if midOnly, !(proxy.contextAfterInput?.first?.isLetter ?? false) { return false }
        letterUndo = nil
        return seedWordBeforeCaret(then: ch, proxy: proxy, vietnameseOnly: !isReEditKey(ch))
    }

    /// Phím chữ ngay sau từ vuốt đang mở: phím dấu Telex (s f r x j z w) BIẾN ĐỔI từ ⇒
    /// sửa từ đó (viet vuốt → việt, + s → viết). Phím khác (hoặc phím dấu không đổi
    /// gì) ⇒ dấu cách treo: chốt từ vuốt + " " rồi phím này mở từ mới. Cả hai huỷ được
    /// trọn vẹn bằng undoLastLetter (phím đó hoá ra là giữ ra ký tự phụ / vuốt-lên-lệnh).
    private func letterAfterSwipe(_ ch: Character, proxy: TextProxyLike) {
        guard var open = swipeOpen else { return }
        let stroked = swipeStroke
        swipeStroke = nil
        var again = false
        if open.literal == nil, !settings.vniMode, ch == "d" || ch == "D" {
            if let u = stroked, engine.composed == u.new,
               CompositionSync.canDelete(u.new.count, expected: u.new, context: { proxy.contextBeforeInput }) {
                // `d` lần hai: phím d đầu hoá ra là mở từ mới bắt đầu bằng đ ("dùng" + ddi → "dùng đi")
                // ⇒ trả từ vuốt về như cũ, rồi cả hai phím d đi tiếp như phím của từ mới.
                for _ in 0..<u.new.count { proxy.deleteBackward() }
                proxy.insertText(u.old)
                engine = u.engine
                open = u.open
                swipeOpen = open
                editingFinishedWord = false
                again = true
            } else if Self.strokeReEditApplies(to: engine.composed) {
                // `d` ngay sau từ vuốt bắt đầu bằng d: gạch đ cho từ đó ("Dừng" + d → "Đừng"), như `d`
                // dính liền sau một từ đã gõ (#169) và như Android. Từ vẫn mở: phím dấu sửa tiếp được.
                let snapshot = engine
                let old = engine.composed
                if strokeWord(old, proxy: proxy) {
                    letterUndo = LetterUndo(engine: snapshot, removed: old, inserted: engine.composed,
                                            ownBoundary: false, swipe: open, settled: settledCommit)
                    swipeStroke = SwipeStroke(old: old, new: engine.composed, engine: snapshot, open: open)
                    swipeOpen = SwipeOpen(fresh: false, accepted: open.accepted)
                    lastWasOwnBoundary = false
                    return
                }
            }
        }
        defer { if again { letterCore(ch, proxy: proxy); letterUndo = nil } }
        let snapshot = engine
        let before = open.literal ?? engine.composed
        if open.literal == nil, isReEditKey(ch) {
            let action = engine.feed(ch)
            if case .replace(let bs, let insert) = action, bs > 0,
               engine.composed != before + String(ch),
               safeToApply(action, expected: before, proxy: proxy) {
                apply(action, literal: String(ch), proxy: proxy)
                letterUndo = LetterUndo(engine: snapshot, removed: String(before.suffix(bs)),
                                        inserted: insert, ownBoundary: false,
                                        swipe: open, settled: settledCommit)
                swipeOpen = SwipeOpen(fresh: false, accepted: open.accepted)
                lastWasOwnBoundary = false
                return
            }
            engine = snapshot
            if freeMarkWord(before, key: ch, proxy: proxy) {   // chế độ chặt: w vẫn sửa từ vuốt
                swipeOpen = SwipeOpen(fresh: false, accepted: open.accepted)
                lastWasOwnBoundary = false
                return
            }
        }
        let settledBefore = settledCommit
        let final = boundary(" ", proxy: proxy)      // xoá swipeOpen + letterUndo
        settledCommit = SettledCommit(word: final, accepted: open.accepted)
        letterCore(ch, proxy: proxy)
        guard let u = letterUndo, u.removed.isEmpty else { letterUndo = nil; return }
        // Huỷ gộp: màn hình "before" → "final" + " " + chữ phím này.
        letterUndo = LetterUndo(engine: snapshot, removed: before, inserted: final + " " + u.inserted,
                                ownBoundary: false, swipe: open, settled: settledBefore)
    }

    /// Lấy (một lần) từ vuốt đã chốt bởi dấu cách treo — gọi ở đầu thao tác kế tiếp.
    func takeSettledCommit() -> SettledCommit? {
        defer { settledCommit = nil }
        return settledCommit
    }

    /// Từ vuốt đang mở (chưa chốt) — controller hiện thanh biến thể / học weight.
    var isSwipeWordOpen: Bool { swipeOpen != nil }
    /// Từ vuốt đang mở còn NGUYÊN như lúc chèn (chưa phím dấu nào sửa).
    var isFreshSwipeWord: Bool { swipeOpen?.fresh == true }
    /// Từ đang mở là từ user chọn trên thanh gợi ý (học weight 2 khi chốt).
    var openWordAccepted: Bool { swipeOpen?.accepted ?? false }

    /// Chèn từ vuốt. Đang gõ dở một từ (kể cả từ vuốt trước) ⇒ chốt nó + " " (trả về
    /// để caller học); không thì thêm " " nếu ngay trước con trỏ là chữ/dấu câu (dấu
    /// cách treo). Sau đó chèn `word` và SEED engine bằng nó để từ vẫn là composition
    /// đang mở. Seed không round-trip, hoặc boundary sẽ auto-restore nó ⇒ chữ thường
    /// (không mở), vẫn chèn.
    /// `literal` = từ tiếng Anh: chèn nguyên văn, KHÔNG seed engine (xem SwipeOpen.literal).
    @discardableResult
    func insertSwipeWord(_ word: String, accepted: Bool = false, literal: Bool = false,
                         shortcutKey: String? = nil, proxy: TextProxyLike) -> SettledCommit? {
        letterUndo = nil
        expansionUndo = nil
        var committed = settledCommit
        settledCommit = nil
        if !engine.isEmpty || swipeOpen?.literal != nil || !enWord.isEmpty {
            let wasAccepted = swipeOpen?.accepted ?? false
            // dấu cách tự chèn trước từ vuốt: không phải ranh giới người dùng gõ → không gõ tắt
            let final = boundary(" ", proxy: proxy, expand: false)
            if !final.isEmpty { committed = SettledCommit(word: final, accepted: wasAccepted) }
        } else if SwipeSpacing.needsLeadingSpace(before: proxy.contextBeforeInput) {
            engine.forgetLastCommit()                  // ⌫ không mở lại từ cũ qua " " của mình
            proxy.insertText(" ")
        }
        proxy.insertText(word)
        openSwipeWord(word, accepted: accepted, literal: literal || shortcutKey != nil)
        if let shortcutKey, swipeOpen != nil { swipeOpen?.shortcutKey = shortcutKey }
        return committed
    }

    /// Thay từ vuốt đang mở bằng `word` (biến thể trên thanh gợi ý). false = không còn
    /// mở / màn hình lệch (caller xử lý như gợi ý thường).
    func replaceSwipeWord(with word: String, literal: Bool = false, accepted: Bool = true,
                          proxy: TextProxyLike) -> Bool {
        guard let open = swipeOpen, open.literal != nil || !engine.isEmpty else { return false }
        let composed = open.literal ?? engine.composed
        guard CompositionSync.canDelete(composed.count, expected: composed,
                                        context: { proxy.contextBeforeInput }) else {
            reset()
            return false
        }
        letterUndo = nil
        for _ in 0..<composed.count { proxy.deleteBackward() }
        proxy.insertText(word)
        openSwipeWord(word, accepted: accepted, literal: literal)
        return true
    }

    /// Chip "↩︎ từ cũ" (SwipeRevise): trả từ đã chốt ngay trước từ vuốt đang mở từ `new` về
    /// `old`. Đuôi màn hình phải ĐÚNG "new + ␠ + từ đang mở" (đọc được) — lệch ⇒ không đụng.
    func restoreRevisedWord(old: String, new: String, proxy: TextProxyLike) -> Bool {
        guard let open = swipeOpen, open.literal != nil || !engine.isEmpty else { return false }
        let tail = new + " " + (open.literal ?? engine.composed)
        guard let ctx = proxy.contextBeforeInput, ctx.hasSuffix(tail) else { return false }
        letterUndo = nil
        expansionUndo = nil
        for _ in 0..<tail.count { proxy.deleteBackward() }
        proxy.insertText(old + String(tail.dropFirst(new.count)))
        engine.forgetLastCommit()            // ⌫ không mở lại "new" đã rời màn hình
        return true
    }

    /// Phím `d` vừa gạch đ cho từ vuốt đang mở (letterAfterSwipe) — `d` kế tiếp trả lại được.
    private struct SwipeStroke {
        let old: String, new: String
        let engine: TelexEngine
        let open: SwipeOpen
    }
    private var swipeStroke: SwipeStroke?

    private func openSwipeWord(_ word: String, accepted: Bool, literal: Bool = false) {
        lastWasOwnBoundary = false
        swipeStroke = nil
        if literal {
            engine.reset()
            engine.forgetLastCommit()                 // ⌫ không mở lại từ trước qua từ Anh
            swipeOpen = passthrough ? nil : SwipeOpen(fresh: true, accepted: accepted, literal: word)
            return
        }
        if !passthrough, engine.seed(word),
           engine.peekCommitText(autoRestore: settings.autoRestore) == word {
            swipeOpen = SwipeOpen(fresh: true, accepted: accepted)
        } else {
            engine.reset()
            swipeOpen = nil
        }
    }

    private func letterCore(_ ch: Character, proxy: TextProxyLike) {
        let ownBoundary = lastWasOwnBoundary
        lastWasOwnBoundary = false
        if englishMode {
            letterUndo = letterUndoEnabled ? LetterUndo(engine: engine, removed: "", inserted: String(ch),
                                                        ownBoundary: ownBoundary, enWord: enWord) : nil
            enWord.append(ch)
            proxy.insertText(String(ch))
            return
        }
        // Đang sửa một từ đã gõ xong (engine đang giữ nó): `d` gạch đ, `w` thêm móc/trăng —
        // kể cả khi "Bỏ dấu tự do" tắt (engine khi đó không với ngược qua phụ âm, #169).
        let editing = editingFinishedWord
        editingFinishedWord = false
        if editing, !engine.isEmpty, !settings.vniMode, canReachBack {
            let word = engine.composed
            if ch == "d" || ch == "D", Self.strokeReEditApplies(to: word),
               strokeWord(word, proxy: proxy) { return }
            if freeMarkWord(word, key: ch, proxy: proxy) { return }
        }
        if engine.isEmpty, !ownBoundary, settings.reEditWord, canReachBack {
            if isStrokeReEdit(ch, proxy: proxy) {
                if strokeWordBeforeCaret(proxy: proxy) { return }
            } else if isReEditKey(ch) {
                // sửa từ trên màn hình: không huỷ được
                if seedWordBeforeCaret(then: ch, proxy: proxy) { return }
                if freeMarkWordBeforeCaret(key: ch, proxy: proxy) { return }
            } else if isVowelReEditKey(ch) {
                if seedWordBeforeCaret(then: ch, proxy: proxy, vietnameseOnly: true) { return }
            } else if Self.isMidWordStrokeKey(ch, vni: settings.vniMode) {
                // d chỉ nạp lại khi con trỏ GIỮA từ ("d|au" + d → "đau", #209); cuối từ đi isStrokeReEdit.
                if seedWordBeforeCaret(then: ch, proxy: proxy, vietnameseOnly: true) { return }
            }
            if continueWordBeforeCaret(ch, proxy: proxy) { return }
        }
        let before = engine.composed
        defer {   // phím dấu còn biến đổi từ ⇒ vẫn đang sửa; phím nối chữ ⇒ thôi
            if editing, engine.composed != before + String(ch) { editingFinishedWord = true }
        }
        // Chụp engine CHỈ khi cần huỷ phím (iPad vuốt xuống / gõ vuốt): giữ bản copy qua
        // feed() làm COW nhân đôi buffer engine MỖI PHÍM (cấp phát trên đường nóng).
        let snapshot: TelexEngine? = letterUndoEnabled ? engine : nil
        let action = engine.feed(ch)
        guard safeToApply(action, expected: before, proxy: proxy) else {
            // Chữ trước con trỏ không còn là từ đang gõ → bỏ từ cũ, phím này mở từ MỚI
            // (engine trống + 1 phím = chèn literal, không xoá gì).
            reset()
            apply(engine.feed(ch), literal: String(ch), proxy: proxy)
            return
        }
        apply(action, literal: String(ch), proxy: proxy)
        guard let snapshot else { letterUndo = nil; return }
        switch action {
        case .replace(let bs, let insert):
            letterUndo = LetterUndo(engine: snapshot, removed: String(before.suffix(bs)),
                                    inserted: insert, ownBoundary: ownBoundary)
        case .passthrough:
            letterUndo = LetterUndo(engine: snapshot, removed: "", inserted: String(ch),
                                    ownBoundary: ownBoundary)
        case .none:
            letterUndo = LetterUndo(engine: snapshot, removed: "", inserted: "",
                                    ownBoundary: ownBoundary)
        }
    }

    /// Huỷ phím chữ vừa gõ (chỉ khi chưa có thao tác nào khác xen vào): trả màn hình và
    /// engine về đúng trước phím đó. false = không huỷ được (caller tự xử lý).
    func undoLastLetter(proxy: TextProxyLike) -> Bool {
        expansionUndo = nil
        guard let u = letterUndo else { return false }
        letterUndo = nil
        if let ctx = proxy.contextBeforeInput, !ctx.hasSuffix(u.inserted) { return false }
        for _ in 0..<u.inserted.count { proxy.deleteBackward() }
        if !u.removed.isEmpty { proxy.insertText(u.removed) }
        engine = u.engine
        lastWasOwnBoundary = u.ownBoundary
        swipeOpen = u.swipe
        settledCommit = u.settled
        enWord = u.enWord
        return true
    }

    /// Phím số/ký hiệu (không phải dấu cách / Enter): ranh giới chèn `text`. Ngay sau từ vuốt
    /// còn nguyên (chưa phím nào xen vào — kể cả phím chữ vừa bị giữ ra số rồi gỡ) mà `text`
    /// mở từ mới (số / emoji / ngoặc mở) ⇒ dấu cách treo trước: "mua 2", không "mua2". ⌫ xoá
    /// số rồi dấu cách như gõ tay. Chỉ đọc context khi đúng trường hợp đó.
    @discardableResult
    func symbolBoundary(_ text: String, proxy: TextProxyLike) -> String {
        let spaced = swipeOpen?.fresh == true && SwipeSpacing.startsWord(text)
            && SwipeSpacing.spaceBefore(text, afterSwipe: true, before: proxy.contextBeforeInput)
        return boundary(spaced ? " " + text : text, proxy: proxy)
    }

    /// Space / return / punctuation: word boundary → auto-restore, then the char.
    /// Returns the FINAL committed word (post auto-restore) — the
    /// personalization model must learn what actually landed on screen.
    @discardableResult
    func boundary(_ text: String, proxy: TextProxyLike, expand: Bool = true) -> String {
        letterUndo = nil
        editingFinishedWord = false
        expansionUndo = nil
        expandedAtLastBoundary = false
        let literal = swipeOpen?.literal
        let wasSwipe = swipeOpen != nil
        swipeOpen = nil
        guard !proxy.isSecure, !passthrough else { if !text.isEmpty { proxy.insertText(text) }; return "" }
        // Dòng mới không có từ đứng trước: "he⏎is" → "í" như macOS. Sau khi từ này đã chốt.
        defer { if text.contains("\n") { engine.resetContext() } }
        if let literal, engine.isEmpty {
            // từ tiếng Anh nguyên văn: chốt như đã gõ, ngữ cảnh Anh cho từ gõ tiếp
            engine.noteExternalWord(literal, english: true)   // chức năng mở mạch, nội dung thì chờ từ Anh thứ hai
            if !text.isEmpty { proxy.insertText(text) }
            lastWasOwnBoundary = text.last.map { !$0.isLetter } ?? false
            return literal
        }
        if emailActive { return emailBoundary(text, proxy: proxy) }
        if englishMode {
            if expand, !wasSwipe, let expanded = tryExpandShortcut(text, proxy: proxy) { return expanded }
            let word = enWord
            enWord = ""
            if !text.isEmpty { proxy.insertText(text) }
            lastWasOwnBoundary = text.last.map { !$0.isLetter } ?? false
            return word
        }
        // Gõ tắt TRƯỚC tự khôi phục tiếng Anh. Không bung từ vuốt (từ vuốt là từ từ điển).
        if expand, !wasSwipe, let expanded = tryExpandShortcut(text, proxy: proxy) { return expanded }
        if expand, !wasSwipe, let ac = autoCorrector, let fixed = tryAutoCorrect(ac, text, proxy: proxy) { return fixed }
        let before = engine.composed
        // The character that ends the word: an apostrophe keeps an English contraction stem.
        var action = engine.commitBoundary(autoRestore: settings.autoRestore, boundary: text.first)
        if !safeToApply(action, expected: before, proxy: proxy) {
            // Lệch: KHÔNG auto-restore (sẽ xoá nhầm chữ khác) — chỉ chèn ký tự ngắt.
            reset()
            action = .none
        }
        var final = before
        if case let .replace(bs, insert) = action {
            final = String(before.dropLast(bs)) + insert
        }
        apply(action, literal: "", proxy: proxy)
        // Lật lại (englishByFrequency): sửa đoán của chính engine ("His hửng" → "hí hửng") ⇒ tự áp
        // TRƯỚC khi ký tự ranh giới vào — kể cả Enter (chưa gửi) và khi sửa ngược chỉ mời.
        if let c = engine.pendingRetroCorrection, c.flipBack { applyFlipBack(c, proxy: proxy) }
        if !text.isEmpty { proxy.insertText(text) }
        lastWasOwnBoundary = text.last.map { !$0.isLetter } ?? false
        // Engine cần MỌI ký tự ranh giới (dính "my_var" / "100W"), có sửa ngược hay không.
        // (⌫ sau khôi phục phím thô: controller mời chữ Việt trên thanh gợi ý — restoreUndo.)
        if engine.retroactiveEnglish { retroAfterBoundary(text, proxy: proxy) }
        else { for ch in text { engine.noteBoundaryCharacter(ch) } }
        return final
    }

    /// Bước 2–3 của luồng tích hợp sửa ngược: báo MỌI ký tự ranh giới vừa chèn, rồi mời
    /// (công tắc tắt) hoặc tự áp (bật) phép sửa — chỉ khi chữ trước con trỏ đúng `expected`.
    /// Enter không sửa (có thể đã gửi tin; chèn lại "\n" là phím Return của host).
    private func retroAfterBoundary(_ text: String, proxy: TextProxyLike) {
        for ch in text { engine.noteBoundaryCharacter(ch) }
        guard let c = engine.pendingRetroCorrection else { return }
        guard !text.contains("\n"), !proxy.hasSelection else { return }
        guard settings.retroEnglishAuto else { retroOffer = c; return }
        guard Self.retroMatches(c.expected, proxy.contextBeforeInput) else {
            TouchLog.write("retro: context lệch → không sửa")
            return
        }
        _ = engine.takeRetroCorrection()
        TouchLog.edit(bs: c.backspaces, insertLen: c.insert.count, insert: c.insert)
        for _ in 0..<c.backspaces { proxy.deleteBackward() }
        proxy.insertText(c.insert)
        expansionUndo = ExpansionUndo(typed: c.expected, expansion: c.insert, boundary: "", retro: true)
    }

    /// Áp phép LẬT LẠI ngay sau khi chốt từ (chưa chèn ranh giới): cùng kiểm chữ trước con trỏ
    /// như sửa ngược; lệch / có vùng chọn ⇒ bỏ (phép sửa hết hạn ở lệnh engine kế tiếp).
    private func applyFlipBack(_ c: RetroCorrection, proxy: TextProxyLike) {
        guard !proxy.hasSelection, Self.retroMatches(c.expected, proxy.contextBeforeInput) else {
            TouchLog.write("flip-back: context lệch → không sửa")
            return
        }
        _ = engine.takeRetroCorrection()
        TouchLog.edit(bs: c.backspaces, insertLen: c.insert.count, insert: c.insert)
        for _ in 0..<c.backspaces { proxy.deleteBackward() }
        proxy.insertText(c.insert)
    }

    /// Chữ trước con trỏ kết thúc ĐÚNG (từng scalar) bằng `expected`. nil (host không cho
    /// biết) ⇒ không sửa: phép sửa viết lại nhiều từ, không đoán.
    static func retroMatches(_ expected: String, _ ctx: String?) -> Bool {
        guard let ctx, !expected.isEmpty else { return false }
        let e = Array(expected.unicodeScalars), c = Array(ctx.unicodeScalars.suffix(e.count))
        return c == e
    }

    /// Nhãn chip mời: các từ ĐỔI sau khi sửa, trọn từ ("Hí cả í very fast " → "His car is").
    /// `context` = chữ trước con trỏ (lấy phần đầu từ không nằm trong phép sửa); nil/lệch ⇒
    /// chỉ dựa vào `insert`.
    static func retroLabel(_ c: RetroCorrection, context: String?) -> String {
        let exp = Array(c.expected.unicodeScalars), ins = Array(c.insert.unicodeScalars)
        var suf = 0
        while suf < exp.count, suf < ins.count, exp[exp.count - 1 - suf] == ins[ins.count - 1 - suf] { suf += 1 }
        var pre: [Unicode.Scalar] = []
        if let context, retroMatches(c.expected, context) {
            pre = Array(context.unicodeScalars.dropLast(exp.count).suffix(64))
        }
        let full = pre + ins
        func inWord(_ s: Unicode.Scalar) -> Bool { CharacterSet.alphanumerics.contains(s) || s == "'" || s == "\u{2019}" }
        var start = pre.count, end = max(start, full.count - suf)
        while start > 0, inWord(full[start - 1]) { start -= 1 }
        while end < full.count, inWord(full[end]) { end += 1 }
        var out = String.UnicodeScalarView()
        out.append(contentsOf: full[start..<end])
        let label = String(out).trimmingCharacters(in: .whitespacesAndNewlines)
        return label.isEmpty ? c.insert.trimmingCharacters(in: .whitespacesAndNewlines) : label
    }

    /// Chạm chip sửa ngược (công tắc tắt): áp phép sửa đang mời. false = không còn mời /
    /// chữ trước con trỏ đã khác ⇒ không sửa gì.
    @discardableResult
    func applyRetroOffer(proxy: TextProxyLike) -> Bool {
        guard let c = retroOffer else { return false }
        retroOffer = nil
        guard !proxy.isSecure, !passthrough, !proxy.hasSelection,
              Self.retroMatches(c.expected, proxy.contextBeforeInput) else {
            TouchLog.write("retro offer: context lệch → không sửa")
            return false
        }
        // Còn trong engine (chưa có lệnh nào khác) ⇒ lấy để lịch sử ghi các từ là tiếng Anh;
        // không thì quên lịch sử (màn hình đã khác cái engine nhớ).
        if engine.pendingRetroCorrection == c { _ = engine.takeRetroCorrection() } else { engine.resetContext() }
        TouchLog.edit(bs: c.backspaces, insertLen: c.insert.count, insert: c.insert)
        for _ in 0..<c.backspaces { proxy.deleteBackward() }
        proxy.insertText(c.insert)
        return true
    }

    /// Chip "Khôi phục" (công tắc bật): trả lại đúng chữ trước lần tự sửa ngược (như ⌫ ngay sau).
    @discardableResult
    func revertRetro(proxy: TextProxyLike) -> Bool {
        guard let u = expansionUndo, u.retro else { return false }
        expansionUndo = nil
        return undoExpansion(u, proxy: proxy)
    }

    /// Backspace. Trả true khi ⌫ này MỞ LẠI từ vừa chốt (engine lại đang gõ từ đó).
    @discardableResult
    func backspace(proxy: TextProxyLike) -> Bool {
        letterUndo = nil
        editingFinishedWord = false
        retroOffer = nil
        if let u = expansionUndo {
            expansionUndo = nil
            if undoExpansion(u, proxy: proxy) { return false }
        }
        lastWasOwnBoundary = false
        let open = swipeOpen
        swipeOpen = nil
        guard !proxy.isSecure, !passthrough else { proxy.deleteBackward(); return false }
        if let key = open?.shortcutKey, let lit = open?.literal, open?.fresh == true, engine.isEmpty {
            // ⌫ đầu ngay sau vuốt khoá gõ tắt: trả lại khoá (như hoàn tác gõ tắt gõ tay), khoá
            // vẫn mở như từ vuốt nguyên văn (⌫ kế xoá thường). Lệch ⇒ ⌫ thường.
            if CompositionSync.canDelete(lit.count, expected: lit, context: { proxy.contextBeforeInput }) {
                for _ in 0..<lit.count { proxy.deleteBackward() }
                proxy.insertText(key)
                swipeOpen = SwipeOpen(fresh: false, accepted: true, literal: key)
                TouchLog.write("shortcut undo (vuốt): -\(lit.count) +\(key.count)")
            } else {
                proxy.deleteBackward()
            }
            return false
        }
        if let lit = open?.literal, open?.fresh == true, engine.isEmpty {
            // ⌫ đầu ngay sau vuốt từ tiếng Anh: xoá cả từ. Lệch ⇒ ⌫ thường.
            if CompositionSync.canDelete(lit.count, expected: lit, context: { proxy.contextBeforeInput }) {
                for _ in 0..<lit.count { proxy.deleteBackward() }
            } else {
                TouchLog.write("failsafe: swipe-word ⌫ len=\(lit.count) → ⌫ thường")
                proxy.deleteBackward()
            }
            return false
        }
        if open?.fresh == true, !engine.isEmpty {
            // ⌫ đầu tiên ngay sau vuốt: xoá cả từ (như QuickPath). Lệch ⇒ ⌫ thường.
            let composed = engine.composed
            engine.reset()
            if CompositionSync.canDelete(composed.count, expected: composed,
                                         context: { proxy.contextBeforeInput }) {
                for _ in 0..<composed.count { proxy.deleteBackward() }
            } else {
                TouchLog.write("failsafe: swipe-word ⌫ len=\(composed.count) → ⌫ thường")
                proxy.deleteBackward()
            }
            return false
        }
        if englishMode {
            if !enWord.isEmpty { enWord.removeLast() }
            proxy.deleteBackward()
            return false
        }
        guard !engine.isEmpty else {
            if emailActive { email.deletedOne() }
            if engine.canReopenLastCommit {
                if reopenLastCommit(proxy: proxy) { return true }
            } else {
                proxy.deleteBackward()
            }
            // ⌫ vào chữ đã chốt: không còn biết từ nào đứng trước ⇒ hết ngữ cảnh tiếng Anh (như macOS).
            engine.resetContext()
            return false
        }
        let before = engine.composed
        let action = engine.backspace()
        guard safeToApply(action, expected: before, proxy: proxy) else {
            reset()                    // lệch → xoá thường 1 ký tự, không vẽ lại từ
            proxy.deleteBackward()
            return false
        }
        switch action {
        case .replace(let bs, let insert):
            for _ in 0..<bs { proxy.deleteBackward() }
            if !insert.isEmpty { proxy.insertText(insert) }
        case .passthrough, .none:
            proxy.deleteBackward()
        }
        return false
    }

    /// Với lại từ đã chốt (⌫ mở lại, phím dấu nạp lại từ trước con trỏ): không ở ô email.
    private var canReachBack: Bool { reachBackAllowed && !emailField }
    /// ⌫ mở lại từ VỪA CHỐT: được cả ở omnibox (.webSearch) — chỉ đụng chữ chính mình vừa
    /// gõ + ranh giới của mình, context xác nhận trước VÀ sau khi xoá, có vùng chọn (inline
    /// autocomplete) ⇒ bỏ; sau đó là đường soạn từ thường (safeToApply trước mỗi lần xoá),
    /// vốn đã chạy ở omnibox (#148). Không ở ô email.
    private var canReopen: Bool { !emailField }

    // MARK: - Ô email (EmailTokenGuard)

    /// Ranh giới ở ô email. Token chưa là địa chỉ + phím không phải "@"/"." ⇒ chốt như thường
    /// (auto-restore). Phím "@"/"." ⇒ phần token mình gõ + từ đang soạn trả về ĐÚNG phím thô
    /// (fail-safe: chỉ khi chữ trước con trỏ đúng là nó; không thì chỉ từ đang soạn; không nữa thì
    /// không sửa gì), chèn ranh giới, gõ thô tới hết token. Không gõ tắt / tự sửa ở ô email.
    private func emailBoundary(_ text: String, proxy: TextProxyLike) -> String {
        if !email.synced { email.sync(context: proxy.contextBeforeInput) }
        lastWasOwnBoundary = text.last.map { !$0.isLetter } ?? false
        guard email.needsRestore(text) else {
            let before = engine.composed, raw = engine.rawKeystrokes
            let action = engine.commitBoundary(autoRestore: settings.autoRestore)
            guard safeToApply(action, expected: before, proxy: proxy) else {
                // Lệch: không sửa chữ trên màn hình; token đọc lại ở phím kế.
                reset()
                if !text.isEmpty { proxy.insertText(text) }
                lastWasOwnBoundary = text.last.map { !$0.isLetter } ?? false
                return before
            }
            var final = before
            if case let .replace(bs, insert) = action { final = String(before.dropLast(bs)) + insert }
            apply(action, literal: "", proxy: proxy)
            if !text.isEmpty { proxy.insertText(text) }
            email.appended(shown: final, raw: raw, text: text)
            return final
        }
        let composed = engine.composed, composedRaw = engine.rawKeystrokes
        engine.reset()
        engine.forgetLastCommit()
        if let plan = email.restorePlan(composed: composed, composedRaw: composedRaw) {
            if CompositionSync.canDelete(plan.shown.count, expected: plan.shown,
                                         context: { proxy.contextBeforeInput }, threshold: 1) {
                TouchLog.write("email: restore raw -\(plan.shown.count) +\(plan.raw.count)")
                for _ in 0..<plan.shown.count { proxy.deleteBackward() }
                proxy.insertText(plan.raw)
                if !text.isEmpty { proxy.insertText(text) }
                email.restored(to: plan.raw, text: text)
                return ""
            }
            if composed != composedRaw,
               CompositionSync.canDelete(composed.count, expected: composed,
                                         context: { proxy.contextBeforeInput }, threshold: 1) {
                TouchLog.write("email: restore word only -\(composed.count) +\(composedRaw.count)")
                for _ in 0..<composed.count { proxy.deleteBackward() }
                proxy.insertText(composedRaw)
                if !text.isEmpty { proxy.insertText(text) }
                email.appended(shown: composedRaw, raw: composedRaw, text: text)
                return ""
            }
            TouchLog.write("email: context lệch → không sửa")
            if !text.isEmpty { proxy.insertText(text) }
            email.appended(shown: composed, raw: composedRaw, text: text)
            return ""
        }
        if !text.isEmpty { proxy.insertText(text) }
        email.appended(shown: composed, raw: composedRaw, text: text)
        return ""
    }

    // MARK: - Gõ tắt

    /// Bung gõ tắt ở ký tự ranh giới `text` nếu khớp (xem ShortcutTable): xoá chữ đã gõ
    /// (fail-safe CompositionSync: chỉ khi chữ trước con trỏ đúng là nó), chèn nội dung +
    /// ranh giới. Trả nội dung đã bung, nil = không bung (boundary chạy tiếp như thường).
    private func tryExpandShortcut(_ text: String, proxy: TextProxyLike) -> String? {
        let table = shortcutTable
        guard settings.shortcutsEnabled, shortcutsAllowed, !table.isEmpty else { return nil }
        if !typedEmpty, ShortcutTable.triggersWord(text),
           let e = table.wordExpansion(composed: typedWord, raw: typedRaw) {
            let composed = typedWord
            let ctx = proxy.contextBeforeInput
            let glued = ShortcutTable.isGlued(word: composed, context: ctx)
            if !glued, CompositionSync.canDelete(composed.count, expected: composed, context: { ctx }) {
                return applyExpansion(typed: composed, expansion: e, boundary: text, proxy: proxy)
            }
            // Dính trước ("2fa": "fa" sau số) — cả cụm có thể là khoá chữ+số (#109).
            if !glued { return nil }
        }
        // Khoá ký hiệu/số: khoảng trắng/Enter. Khoá chữ+số (#109): cả dấu câu, như khoá chữ.
        let tokenTrigger = ShortcutTable.triggersToken(text)
        if table.hasTokenKeys, tokenTrigger || ShortcutTable.triggersAlnum(text),
           let ctx = proxy.contextBeforeInput, !proxy.hasSelection,
           let m = table.tokenExpansion(context: ctx),
           tokenTrigger || ShortcutTable.isAlnumKey(m.token),
           typedEmpty || m.token.hasSuffix(typedWord) {
            return applyExpansion(typed: m.token, expansion: m.expansion, boundary: text, proxy: proxy)
        }
        return nil
    }

    private func applyExpansion(typed: String, expansion: String, boundary text: String,
                                proxy: TextProxyLike) -> String {
        engine.reset()
        enWord = ""
        engine.forgetLastCommit()                    // ⌫ không mở lại chữ tắt qua engine
        engine.noteExternalWord(english: false)
        TouchLog.edit(bs: typed.count, insertLen: expansion.count, insert: expansion)
        for _ in 0..<typed.count { proxy.deleteBackward() }
        proxy.insertText(expansion)
        proxy.insertText(text)                       // tách riêng: "\n" là phím Return của host
        lastWasOwnBoundary = text.last.map { !$0.isLetter } ?? false
        expandedAtLastBoundary = true
        // Enter có thể đã gửi tin — không hứa hoàn tác qua nó.
        if !text.contains("\n") {
            expansionUndo = ExpansionUndo(typed: typed, expansion: expansion, boundary: text)
        }
        return expansion
    }

    /// Tự sửa ở ranh giới `text`: chỉ khi ô sửa lại được, chữ trước con trỏ đúng là từ đang
    /// soạn (không dính URL/email/số — ShortcutTable.isGlued), chữ hoa hợp lệ
    /// (AutoCorrect.caseAllows). Thay từ + ranh giới; ⌫ ngay sau trả lại đúng chữ boundary
    /// lẽ ra đã chốt (như hoàn tác gõ tắt).
    private func tryAutoCorrect(_ ac: (String) -> String?, _ text: String, proxy: TextProxyLike) -> String? {
        guard !engine.isEmpty, AutoCorrect.triggers(text), reachBackAllowed, !proxy.hasSelection,
              let fix = ac(engine.rawKeystrokes),
              let original = autoCorrectOriginal(fix, context: proxy.contextBeforeInput) else { return nil }
        let shown = engine.composed
        engine.reset()
        engine.forgetLastCommit()
        engine.noteExternalWord(english: false)
        TouchLog.write("autocorrect: -\(shown.count) +\(fix.count)")
        for _ in 0..<shown.count { proxy.deleteBackward() }
        proxy.insertText(fix)
        proxy.insertText(text)
        lastWasOwnBoundary = text.last.map { !$0.isLetter } ?? false
        expandedAtLastBoundary = true
        expansionUndo = ExpansionUndo(typed: original, expansion: fix, boundary: text, autoCorrect: true)
        return fix
    }

    /// Điều kiện theo CHỮ TRÊN MÀN HÌNH để thay từ đang soạn bằng `fix` ở ranh giới: không dính
    /// URL/email/số (ShortcutTable.isGlued), chữ trước con trỏ đúng là từ đang soạn, chữ hoa hợp lệ
    /// (AutoCorrect.caseAllows), `fix` khác chữ ranh giới sẽ chốt. Trả chữ đó (chữ gốc) hoặc nil.
    private func autoCorrectOriginal(_ fix: String, context: String?) -> String? {
        let raw = engine.rawKeystrokes, shown = engine.composed
        guard let ctx = context, !ShortcutTable.isGlued(word: shown, context: ctx),
              CompositionSync.canDelete(shown.count, expected: shown, context: { ctx }),
              AutoCorrect.caseAllows(raw, sentenceStart: AutoCorrect.isSentenceStart(String(ctx.dropLast(shown.count))))
        else { return nil }
        let original = engine.peekCommitText(autoRestore: settings.autoRestore)
        return fix == original ? nil : original
    }

    /// ONBOARDING-SPEC §8 — dấu cách lúc này có thay từ đang soạn bằng `fix` không (cùng điều kiện
    /// boundary → tryAutoCorrect, không đổi gì). Thanh gợi ý chỉ tô nền ô `fix` khi khác nil; trả chữ
    /// gốc (ô ngoặc kép). Không xét công tắc tự sửa (tắt: ô tô nền chỉ là gợi ý).
    func autoCorrectPreview(_ fix: String, context: String?) -> String? {
        guard !engine.isEmpty, !englishMode, !emailActive, !passthrough, swipeOpen == nil,
              reachBackAllowed, shortcutPreview == nil else { return nil }
        return autoCorrectOriginal(fix, context: context)
    }

    /// Chip "↩︎ chữ gốc": trả lại chữ gốc của lần tự sửa vừa rồi (như ⌫ ngay sau).
    func revertAutoCorrect(proxy: TextProxyLike) -> Bool {
        guard let u = expansionUndo, u.autoCorrect else { return false }
        expansionUndo = nil
        return undoExpansion(u, proxy: proxy)
    }

    /// ⌫ ngay sau khi bung: màn hình phải kết thúc ĐÚNG bằng nội dung + ranh giới (đọc
    /// context, nil ⇒ không làm) → thay bằng chữ đã gõ + ranh giới. false ⇒ ⌫ thường.
    private func undoExpansion(_ u: ExpansionUndo, proxy: TextProxyLike) -> Bool {
        guard !proxy.isSecure, !passthrough, !proxy.hasSelection,
              let ctx = proxy.contextBeforeInput,
              u.retro ? Self.retroMatches(u.expansion, ctx) : ctx.hasSuffix(u.expansion + u.boundary) else {
            TouchLog.write("shortcut undo: context lệch → ⌫ thường")
            return false
        }
        for _ in 0..<(u.expansion.count + u.boundary.count) { proxy.deleteBackward() }
        proxy.insertText(u.typed + u.boundary)
        engine.reset()
        engine.forgetLastCommit()
        swipeOpen = nil
        enWord = ""
        lastWasOwnBoundary = u.boundary.last.map { !$0.isLetter } ?? false
        TouchLog.write("shortcut undo: -\(u.expansion.count) +\(u.typed.count)")
        if u.autoCorrect { revertedAutoCorrect = u.typed }
        if u.retro {
            engine.resetContext()          // màn hình lại là chữ Việt cũ: lịch sử engine không còn khớp
            lastWasOwnBoundary = u.typed.last.map { !$0.isLetter } ?? false
            revertedRetro = true
        }
        return true
    }

    /// Nội dung sẽ bung nếu gõ ranh giới ngay bây giờ (thanh gợi ý hiện trước). Chỉ khoá chữ.
    var shortcutPreview: String? {
        guard settings.shortcutsEnabled, shortcutsAllowed, !passthrough, !emailField, swipeOpen == nil,
              !typedEmpty, !shortcutTable.isEmpty else { return nil }
        return shortcutTable.wordExpansion(composed: typedWord, raw: typedRaw)
    }

    /// Từ đang gõ tay (engine, hoặc nguyên văn ở chế độ Tiếng Anh) — cho gõ tắt.
    private var typedEmpty: Bool { englishMode ? enWord.isEmpty : engine.isEmpty }
    private var typedWord: String { englishMode ? enWord : engine.composed }
    private var typedRaw: String { englishMode ? enWord : engine.rawKeystrokes }

    // MARK: - Sửa dấu từ đã gõ xong (như macOS: reopenLastCommit + seed)

    /// ⌫ ngay sau ký tự ranh giới vừa chốt một từ: xoá ranh giới (luôn — đó là việc
    /// của ⌫) và nạp lại từ vào engine để gõ tiếp dấu ("tháy" ␣ ⌫ a → "thấy").
    /// Chỉ khi màn hình XÁC NHẬN: context trước con trỏ = …từ + 1 ký tự không phải chữ,
    /// khớp ĐÚNG từng scalar (NFD / host tự sửa chữ ⇒ lệch ⇒ bỏ). Context nil, có vùng
    /// chọn (kể cả inline autocomplete của omnibox), ô email ⇒ quên snapshot, ⌫ thường. Snapshot tiêu thụ 1 lần. Từ bị
    /// auto-restore ("google") engine không capture → không bao giờ tới đây, nên luồng
    /// backspace-undo (restoreUndo) của controller giữ nguyên.
    private func reopenLastCommit(proxy: TextProxyLike) -> Bool {
        guard settings.reEditWord, canReopen, !proxy.hasSelection,
              let ctx = proxy.contextBeforeInput,
              let boundaryChar = ctx.last, !boundaryChar.isLetter else {
            engine.forgetLastCommit()
            proxy.deleteBackward()
            return false
        }
        guard let word = engine.reopenLastCommit() else {     // setting đổi → replay lệch
            proxy.deleteBackward()
            return false
        }
        guard CompositionSync.endsWithWord(String(ctx.dropLast()), word) else {
            engine.reset()
            TouchLog.write("reopen: context lệch → bỏ")
            proxy.deleteBackward()
            return false
        }
        proxy.deleteBackward()
        // Đọc lại sau khi xoá: host nuốt/đổi lệnh xoá → không giữ từ (nil = không biết,
        // đã xác minh trước khi xoá nên giữ).
        if let after = proxy.contextBeforeInput, !CompositionSync.endsWithWord(after, word) {
            engine.reset()
            TouchLog.write("reopen: context sau xoá lệch → bỏ")
            return false
        }
        editingFinishedWord = true
        return true
    }

    /// Phím được nạp lại từ trước con trỏ: CHỈ dấu thanh / huỷ dấu / móc (s f r x j
    /// z w). KHÔNG a e o d (user 26/09/2026): "to" + o phải ra "too" chứ không "tô" —
    /// mũ/đ chỉ sửa được qua ⌫ mở lại từ. Lọc rẻ trước khi trả giá đọc context.
    /// VNI: tương ứng 1–5 (thanh), 0 (huỷ thanh), 7/8 (móc/trăng ≙ w) — KHÔNG 6/9
    /// (mũ/đ ≙ a e o d; hai phím đó chỉ sửa khi con trỏ GIỮA từ, #209 midWordReEditApplies).
    /// Chữ cái trong VNI luôn là chữ thường, không bao giờ sửa từ.
    static func isReEditKey(_ ch: Character, vni: Bool = false) -> Bool {
        if vni {
            switch ch {
            case "1", "2", "3", "4", "5", "0", "7", "8": return true
            default: return false
            }
        }
        switch ch {
        case "s", "f", "r", "x", "j", "z", "w",
             "S", "F", "R", "X", "J", "Z", "W": return true
        default: return false
        }
    }
    private func isReEditKey(_ ch: Character) -> Bool { Self.isReEditKey(ch, vni: settings.vniMode) }

    /// a / e / o (Telex) ngay sau một từ đã gõ xong: phím thêm dấu mũ cho từ đó ("to" + o → "tô",
    /// "man" + a → "mân") — nhưng CHỈ khi kết quả còn là tiếng Việt, xem `seedWordBeforeCaret`
    /// (`vietnameseOnly`). Bình luận 29/11/2026 ở issue #169; thay quyết định 26/09/2026
    /// ("to" + o = "too"). Từ tiếng Anh gõ tiếp vẫn được tự khôi phục ở ranh giới như khi gõ liền.
    static func isVowelReEditKey(_ ch: Character, vni: Bool = false) -> Bool {
        guard !vni else { return false }
        switch ch {
        case "a", "e", "o", "A", "E", "O": return true
        default: return false
        }
    }
    private func isVowelReEditKey(_ ch: Character) -> Bool { Self.isVowelReEditKey(ch, vni: settings.vniMode) }

    /// #209: phím được SỬA từ khi con trỏ nằm GIỮA từ; `head` = phần từ trước con trỏ. Dấu thanh / móc
    /// (isReEditKey) luôn được. Telex a / e / o: chỉ khi chữ NGAY TRƯỚC con trỏ là đúng nguyên âm đó
    /// (bỏ qua dấu thanh và hoa/thường — "á" tính là a): "đa|u" + a → "đâu", "tie|n" + e → "tiên",
    /// "bo|ng" + o → "bông"; "ho|ng" + a, "đ|au" + a vẫn chèn chữ. Telex d: chỉ khi `head` đúng là "d"
    /// ("d|au" + d → "đau"). VNI: 6 (mũ) được, 9 (đ) khi từ bắt đầu bằng d. Điều kiện âm tiết (cả từ,
    /// kết quả) vẫn ở seedMidWord. = Kotlin ReEdit.isMidWordKey.
    static func midWordReEditApplies(_ ch: Character, head: String, vni: Bool = false) -> Bool {
        guard let first = head.first, let last = head.last else { return false }
        if isReEditKey(ch, vni: vni) { return true }
        if vni { return ch == "6" || (ch == "9" && (first == "d" || first == "D")) }
        if ch == "d" || ch == "D" { return head == "d" || head == "D" }
        guard isVowelReEditKey(ch, vni: false) else { return false }
        let row: String
        switch ch {
        case "a", "A": row = "aàáảãạ"
        case "e", "E": row = "eèéẻẽẹ"
        default: row = "oòóỏõọ"
        }
        let lower = last.lowercased()
        return row.contains { String($0) == lower }
    }

    /// #209: phím gạch đ khi con trỏ giữa từ (Telex d, VNI 9) — kết quả tính thẳng d → đ, không qua engine.
    static func isMidWordStrokeKey(_ ch: Character, vni: Bool = false) -> Bool {
        vni ? ch == "9" : (ch == "d" || ch == "D")
    }

    /// Phím `d` (Telex) khi con trỏ DÍNH LIỀN sau một từ bắt đầu bằng d: gạch đ cho từ đó
    /// ("dùng|" + d → "đùng", issue #169 — từ vuốt ra "dùng" mà muốn "đúng"). Không ai mở
    /// từ mới dính vào từ trước, nên khác a/e/o ("to" + o = "too") phím này gần như chắc
    /// chắn là sửa; sau dấu cách (kể cả dấu cách treo sau từ vuốt) `d` vẫn mở từ mới
    /// ("dùng đi"). Từ không bắt đầu bằng d ⇒ false, `d` nối chữ như cũ.
    private func isStrokeReEdit(_ ch: Character, proxy: TextProxyLike) -> Bool {
        guard !settings.vniMode, ch == "d" || ch == "D",
              let ctx = proxy.contextBeforeInput,
              let word = CompositionSync.trailingWord(ctx) else { return false }
        return Self.strokeReEditApplies(to: word)
    }
    static func strokeReEditApplies(to word: String) -> Bool {
        word.count >= 2 && (word.first == "d" || word.first == "D")
    }

    /// `d` dính liền sau từ bắt đầu bằng d (isStrokeReEdit): cùng điều kiện vị trí như
    /// seedWordBeforeCaret (không vùng chọn, không ở giữa từ) rồi gạch đ bằng `strokeWord`.
    private func strokeWordBeforeCaret(proxy: TextProxyLike) -> Bool {
        guard !proxy.hasSelection,
              let ctx = proxy.contextBeforeInput,
              let word = CompositionSync.trailingWord(ctx) else { return false }
        if let after = proxy.contextAfterInput, let next = after.first, next.isLetter {
            return false                               // đang ở giữa từ
        }
        return strokeWord(word, proxy: proxy)
    }

    /// Đổi chữ d đầu của `word` (đang nằm ngay trước con trỏ) thành đ và để engine soạn
    /// tiếp từ đó ("dùng" → "đùng", gõ tiếp s → "đúng"). KHÔNG đi qua engine.feed("d"):
    /// khi "Bỏ dấu tự do" tắt, `d` cuối từ không với ngược về chữ d đầu nên feed chỉ nối
    /// chữ ("dùngd" — người báo #169 vẫn gặp ở 1.3.13). Seed thẳng dạng có đ thì chế độ nào
    /// cũng như nhau. Dạng có đ không seed được (không phải âm tiết gõ được) hoặc màn hình
    /// lệch ⇒ false, engine giữ nguyên, caller nối chữ như cũ.
    private func strokeWord(_ word: String, proxy: TextProxyLike) -> Bool {
        guard let first = word.first, first == "d" || first == "D" else { return false }
        let target = (first == "d" ? "đ" : "Đ") + word.dropFirst()
        let snapshot = engine
        guard engine.seed(target),
              CompositionSync.canDelete(word.count, expected: word,
                                        context: { proxy.contextBeforeInput }) else {
            engine = snapshot
            return false
        }
        TouchLog.edit(bs: word.count, insertLen: target.count, insert: target)
        for _ in 0..<word.count { proxy.deleteBackward() }
        proxy.insertText(target)
        editingFinishedWord = true
        return true
    }

    /// `w` khi SỬA một từ đã gõ xong mà "Bỏ dấu tự do" tắt: engine chặt không với `w` qua
    /// phụ âm cuối ("đùng" + w → "đùngw"), nhưng phím dính vào từ đã xong là để sửa — tính
    /// kết quả bằng một engine thử có bật bỏ dấu tự do ("đừng"), rồi seed thẳng dạng đó
    /// (dạng gõ liền kề nên engine chặt soạn tiếp được: + s → "đứng"). Chỉ nhận khi phím
    /// biến đổi từ mà không đổi độ dài (đúng là thêm móc/trăng, không nối chữ, không khôi
    /// phục phím thô). Gõ liền mạch không qua đây.
    private func freeMarkWord(_ word: String, key ch: Character, proxy: TextProxyLike) -> Bool {
        guard !settings.freeMarking, !settings.vniMode, ch == "w" || ch == "W" else { return false }
        var trial = engine
        trial.freeMarking = true
        guard trial.seed(word) else { return false }
        _ = trial.feed(ch)
        let target = trial.composed
        guard target != word, target.count == word.count else { return false }
        let snapshot = engine
        guard engine.seed(target),
              CompositionSync.canDelete(word.count, expected: word,
                                        context: { proxy.contextBeforeInput }) else {
            engine = snapshot
            return false
        }
        TouchLog.edit(bs: word.count, insertLen: target.count, insert: target)
        for _ in 0..<word.count { proxy.deleteBackward() }
        proxy.insertText(target)
        editingFinishedWord = true
        return true
    }
    private func freeMarkWordBeforeCaret(key ch: Character, proxy: TextProxyLike) -> Bool {
        guard !settings.freeMarking, ch == "w" || ch == "W", !proxy.hasSelection,
              let ctx = proxy.contextBeforeInput,
              let word = CompositionSync.trailingWord(ctx) else { return false }
        if let after = proxy.contextAfterInput, let next = after.first, next.isLetter {
            return false                               // đang ở giữa từ
        }
        return freeMarkWord(word, key: ch, proxy: proxy)
    }

    /// Engine rỗng, con trỏ đứng NGAY SAU một từ (không ở giữa từ, không vùng chọn):
    /// seed engine bằng từ đó rồi feed `ch`. Chỉ áp khi seed round-trip VÀ phím thật sự
    /// biến đổi từ ("viet" + j → "việt"); không thì engine reset, trả false → caller
    /// chèn literal như cũ. Context trước nil ⇒ không áp. Context SAU nil được coi là
    /// hết văn bản (host iOS hay trả nil thay cho "" ở cuối ô).
    /// `vietnameseOnly` (phím a / e / o): thêm điều kiện phím KHÔNG nối thêm chữ (số ký tự giữ
    /// nguyên — một dấu mũ vừa được đặt) và kết quả là âm tiết Việt hợp lệ hoặc còn chờ dấu
    /// thanh ("viet" + e → "viêt"); không thì coi như gõ tiếp chữ thường.
    /// Con trỏ GIỮA từ ⇒ seedMidWord, phím lọc bằng midWordReEditApplies (a e o d, VNI 6 9 có điều
    /// kiện riêng); cuối từ chỉ nhận dấu thanh / móc và a e o — d, 6, 9 đi đường cũ của chúng.
    private func seedWordBeforeCaret(then ch: Character, proxy: TextProxyLike,
                                     vietnameseOnly: Bool = false) -> Bool {
        guard !proxy.hasSelection,
              let ctx = proxy.contextBeforeInput,
              let word = CompositionSync.trailingWord(ctx) else { return false }
        if let after = proxy.contextAfterInput, let next = after.first, next.isLetter {
            // #209: con trỏ GIỮA từ — dấu thanh / móc; mũ (a e o) chỉ khi chữ ngay trước con trỏ là đúng
            // nguyên âm đó; đ khi phần trước con trỏ đúng là "d" (VNI 6 / 9 tương ứng).
            guard Self.midWordReEditApplies(ch, head: word, vni: settings.vniMode) else { return false }
            return seedMidWord(head: word, after: after, key: ch, proxy: proxy)
        }
        guard isReEditKey(ch) || (vietnameseOnly && isVowelReEditKey(ch)) else { return false }
        guard engine.seed(word) else { return false }  // seed tự reset khi không khớp
        let action = engine.feed(ch)
        guard case .replace(let bs, let insert) = action, bs > 0,
              engine.composed != word + String(ch) else {
            engine.reset()
            return false
        }
        if vietnameseOnly {
            let out = engine.composed
            guard out.count == word.count,
                  SyllableValidator.isValidPrefix(out.lowercased(), teencode: settings.teencode) else {
                engine.reset()
                return false
            }
        }
        guard safeToApply(action, expected: word, proxy: proxy) else {
            engine.reset()
            return false
        }
        TouchLog.edit(bs: bs, insertLen: insert.count, insert: insert)
        for _ in 0..<bs { proxy.deleteBackward() }
        if !insert.isEmpty { proxy.insertText(insert) }
        editingFinishedWord = true
        return true
    }

    /// #209: phím dấu thanh / móc / mũ / đ khi con trỏ nằm GIỮA một từ ("đa|u" + s, "đa|u" + a,
    /// "d|au" + d — phím đã lọc qua midWordReEditApplies): dấu áp cho CẢ từ ("đáu"),
    /// con trỏ về CUỐI từ và engine giữ từ đó như seedWordBeforeCaret — phím dấu kế vẫn đổi dấu, gõ
    /// tiếp thì nối sau từ. `head` = phần từ trước con trỏ (vừa đọc từ context). = Kotlin seedMidWord.
    ///
    /// Chỉ nhận khi cả từ còn là tiếng Việt (isValidPrefix — "tuong" chờ móc), phím biến đổi nó mà
    /// không đổi số ký tự và KẾT QUẢ là âm tiết hoàn chỉnh (isValidSyllable). Kết quả tính bằng engine
    /// thử bật bỏ dấu tự do (như freeMarkWord). UITextDocumentProxy không xoá được chữ SAU con trỏ ⇒
    /// dời con trỏ qua phần sau (adjustTextPosition, cùng hàng lệnh với deleteBackward/insertText) rồi
    /// thay cả từ. Phần trước/sau đều đã đối chiếu với context host trước khi dời. Gạch đ (Telex d,
    /// VNI 9) không qua engine thử: dạng đích tính thẳng d → đ như strokeWord, chỉ khi từ bắt đầu bằng d.
    private func seedMidWord(head: String, after: String, key ch: Character, proxy: TextProxyLike) -> Bool {
        guard let tail = CompositionSync.leadingWord(after) else { return false }
        let word = head + tail
        guard word.count <= 12,
              SyllableValidator.isValidPrefix(word.lowercased(), teencode: settings.teencode) else { return false }
        let target: String
        if Self.isMidWordStrokeKey(ch, vni: settings.vniMode) {
            guard let first = word.first, first == "d" || first == "D" else { return false }
            target = (first == "d" ? "đ" : "Đ") + word.dropFirst()
        } else {
            var trial = engine
            trial.freeMarking = true
            guard trial.seed(word) else { return false }
            _ = trial.feed(ch)
            target = trial.composed
        }
        guard target != word, target.count == word.count,
              SyllableValidator.isValidSyllable(target, teencode: settings.teencode) else { return false }
        let snapshot = engine
        guard engine.seed(target), proxy.moveCaret(by: tail.utf16.count) else {
            engine = snapshot
            return false
        }
        TouchLog.edit(bs: word.count, insertLen: target.count, insert: target)
        for _ in 0..<word.count { proxy.deleteBackward() }
        proxy.insertText(target)
        editingFinishedWord = true
        return true
    }

    /// Engine rỗng mà con trỏ đứng NGAY SAU một mẩu từ (⌫ lùi vào chữ cũ, host gán lại
    /// text làm mất composition, con trỏ vừa dời tới cuối từ…): phím chữ này là phím
    /// TIẾP của từ đó, không phải đầu từ mới. Seed engine bằng mẩu từ rồi feed `ch` —
    /// CHỈ khi kết quả là nối thêm đúng một ký tự (không biến đổi chữ đã có: "to" + o
    /// vẫn ra "too" như quyết định 26/09/2026; mũ/dấu qua đường seedWordBeforeCaret).
    /// Không làm vậy thì "ph|" + a i r thành từ riêng "ải" (raw "air") và lúc chốt bị
    /// tự khôi phục tiếng Anh → "phair" (video người dùng Messenger 27/09/2026).
    private func continueWordBeforeCaret(_ ch: Character, proxy: TextProxyLike) -> Bool {
        guard ch.isLetter, !proxy.hasSelection,
              let ctx = proxy.contextBeforeInput,
              let word = CompositionSync.trailingWord(ctx) else { return false }
        if let after = proxy.contextAfterInput, let next = after.first, next.isLetter {
            return false                               // đang ở giữa từ
        }
        let snapshot = engine
        guard engine.seed(word) else { engine = snapshot; return false }
        let action = engine.feed(ch)
        guard engine.composed == word + String(ch),
              safeToApply(action, expected: word, proxy: proxy) else {
            engine = snapshot
            return false
        }
        apply(action, literal: String(ch), proxy: proxy)
        continued = (ctx, word)
        if case .replace(let bs, let insert) = action {
            letterUndo = LetterUndo(engine: snapshot, removed: String(word.suffix(bs)),
                                    inserted: insert, ownBoundary: false)
        } else {
            letterUndo = LetterUndo(engine: snapshot, removed: "", inserted: String(ch), ownBoundary: false)
        }
        return true
    }

    /// Ký tự ranh giới vừa chèn đã bị controller viết lại (double-space → ". ") —
    /// ⌫ kế tiếp không còn xoá đúng ký tự đã chốt từ.
    func forgetLastCommit() { engine.forgetLastCommit(); lastWasOwnBoundary = false; expansionUndo = nil }

    /// Field switch / selection moved / keyboard dismissed → forget the word.
    /// Cũng xoá ngữ cảnh tiếng Anh: đổi ô / con trỏ nhảy → từ trước không còn là
    /// "từ ngay trước" nữa (macOS làm y hệt khi activateServer / đổi field).
    func reset() {
        engine.reset(); engine.resetContext(); lastWasOwnBoundary = false; letterUndo = nil
        editingFinishedWord = false
        swipeOpen = nil; expansionUndo = nil; enWord = ""
        email.invalidate()
    }

    var isComposing: Bool { !engine.isEmpty || swipeOpen?.literal != nil || !enWord.isEmpty }

    /// Current word for the suggestion bar: on-screen composed form + raw keys. Từ tiếng
    /// Anh vuốt ra (nguyên văn, engine trống) cũng tính là từ đang mở.
    var composedWord: String { swipeOpen?.literal ?? (englishMode ? enWord : engine.composed) }
    var rawWord: String { swipeOpen?.literal ?? (englishMode ? enWord : engine.rawKeystrokes) }
    /// Từ đang mở là từ tiếng Anh nguyên văn vừa vuốt.
    var isLiteralSwipeWordOpen: Bool { swipeOpen?.literal != nil }
    var autoFixAdjacent: Bool { settings.autoFixAdjacent }
    /// Cache kết quả AdjacentKeyFixer theo raw — sống cùng bridge (cùng setting).
    let adjacentFixCache = AdjacentKeyFixer.Cache()

    /// Dạng hiển thị engine SẼ ra cho chuỗi phím `raw`, với đúng setting hiện tại —
    /// engine scratch riêng, không đụng từ đang gõ (AdjacentKeyFixer). Chỉ đọc
    /// `settings` (let) → gọi được từ hàng đợi gợi ý nền.
    func composeTrial(_ raw: String) -> String {
        var e = TelexEngine()
        e.freeMarking = settings.freeMarking
        e.simpleTelex = settings.simpleTelex
        e.liveSpellCheck = settings.liveSpellCheck
        e.eagerEnglishRestore = settings.autoRestore
        e.quickTelex = settings.quickTelex
        e.consonantShorthand = settings.consonantShorthand
        e.modernTone = settings.modernTone
        e.teencode = settings.teencode
        e.autoCircumflex = settings.autoCircumflex
        e.vniMode = settings.vniMode
        for ch in raw { _ = e.feed(ch) }
        return e.composed
    }

    /// Từ mà boundary SẼ chốt (auto-restore tính sẵn) — peek non-mutating trực
    /// tiếp trên engine. KHÔNG copy struct: bản copy cũ kích hoạt COW copy ~10
    /// buffer cố định mỗi phím khi commitText mutate (reset + scratch).
    var predictedCommit: String {
        swipeOpen?.literal ?? (englishMode ? enWord : engine.peekCommitText(autoRestore: settings.autoRestore))
    }

    /// Fail-safe trước khi xoá: action định xoá `bs` ký tự của `expected` (từ đang gõ
    /// lúc trước phím) — chỉ cho khi chữ trước con trỏ đúng là `expected`.
    private func safeToApply(_ action: TelexAction, expected: String, proxy: TextProxyLike) -> Bool {
        guard case .replace(let bs, _) = action, bs > 0 else { return true }
        let ok = CompositionSync.canDelete(bs, expected: expected,
                                           context: { proxy.contextBeforeInput })
        if !ok { TouchLog.write("failsafe: bs=\(bs) expectedLen=\(expected.count) → reset") }
        return ok
    }

    private func apply(_ action: TelexAction, literal: String, proxy: TextProxyLike) {
        switch action {
        case .replace(let bs, let insert):
            TouchLog.edit(bs: bs, insertLen: insert.count, insert: insert)
            for _ in 0..<bs { proxy.deleteBackward() }
            if !insert.isEmpty { proxy.insertText(insert) }
        case .passthrough:
            TouchLog.edit(bs: 0, insertLen: literal.count, insert: literal)
            if !literal.isEmpty { proxy.insertText(literal) }
        case .none:
            break
        }
    }
}

/// Làm ấm bảng tĩnh của TelexCore (trie âm tiết, bảng dấu, tập từ tiếng Anh… — `static let` khởi tạo LƯỜI ở lần
/// dùng đầu). Tiến trình bàn phím vừa khởi động: phím chữ đầu, lượt gợi ý đầu và dấu cách đầu trả chi phí đó
/// ngay trên main trong lúc xử lý chạm. Đo 24/12/2026 (Mac, -O, mỗi lượt một tiến trình mới, gõ "tieengs" +
/// dấu cách): từ đầu 0,53–0,64 ms (phím đầu 0,19–0,25; peekCommitText đầu 0,20; chốt đầu 0,13) so với 0,002 ms
/// mỗi từ khi đã ấm. Ở đây một engine NHÁP gõ vài từ mẫu ở luồng nền ngay sau khung đầu — không đụng bridge,
/// proxy hay từ đang gõ; bảng tĩnh là `static let` (swift_once, an toàn luồng; TelexCore không có trạng thái
/// toàn cục ghi được). Phím tới trước khi xong: main dùng bảng đã có, bảng đang dựng thì chờ đúng phần còn lại
/// (không bao giờ lâu hơn tự dựng như trước). Một lần mỗi tiến trình.
enum EngineWarmUp {
    /// Từ mẫu (phím thô): dấu mũ + thanh, đ + ư ơ + nặng, từ tiếng Anh (đường tự khôi phục), phụ âm đầu ghép.
    static let samples = ["tieengs", "dduowcj", "this", "nghieeng", "vieetj"]

    /// Gõ các từ mẫu như một câu trên MỘT engine nháp theo `settings`, đi đúng các lời gọi của bridge thật
    /// (feed → peekCommitText của thanh gợi ý → commitBoundary → noteBoundaryCharacter / sửa ngược); trả từ đã
    /// chốt (test: đúng như bridge thật gõ).
    @discardableResult
    static func run(_ settings: KeyboardSettings) -> [String] {
        var e = EngineBridge.configuredEngine(settings)
        return samples.map { raw in
            for ch in raw { _ = e.feed(ch) }
            _ = e.peekCommitText(autoRestore: settings.autoRestore)
            let before = e.composed
            var final = before
            if case let .replace(bs, insert) = e.commitBoundary(autoRestore: settings.autoRestore, boundary: " ") {
                final = String(before.dropLast(bs)) + insert
            }
            e.noteBoundaryCharacter(" ")
            _ = e.takeRetroCorrection()
            return final
        }
    }

    private static let lock = NSLock()
    private static var requested = false
    #if DEBUG
    /// Test: số lần đã thật sự xếp việc làm ấm (≤ 1 mỗi tiến trình, trừ khi test đặt lại).
    static var debugRuns = 0
    static func debugReset() { lock.lock(); requested = false; lock.unlock() }
    #endif

    /// Xếp làm ấm ở nền, MỘT lần mỗi tiến trình (các lần gọi sau: một lần lấy khoá, không làm gì).
    static func runOnceInBackground(_ settings: KeyboardSettings) {
        lock.lock()
        let go = !requested
        requested = true
        #if DEBUG
        if go { debugRuns += 1 }
        #endif
        lock.unlock()
        guard go else { return }
        DispatchQueue.global(qos: .userInitiated).async { run(settings) }
    }
}

/// Thay thế văn bản iOS → gõ tắt, phần nối controller ↔ bridge (test được không cần UIKit):
/// công tắc tắt (hoặc Gõ tắt tắt) ⇒ KHÔNG hỏi UILexicon; bật ⇒ hỏi một lần mỗi phiên
/// (SupplementaryLexiconCache), lọc (SystemTextReplacement.entries), gộp vào bridge hiện tại.
final class SystemTextReplacementLoader {
    let cache: SupplementaryLexiconCache
    private(set) var entries: [String: String]?

    init(cache: SupplementaryLexiconCache) { self.cache = cache }

    static func wanted(_ s: KeyboardSettings) -> Bool { s.shortcutsEnabled && s.useSystemTextReplacement }

    /// `bridge` đọc lúc kết quả về (controller có thể đã dựng bridge mới). `loaded` chỉ gọi
    /// ở lần lọc đầu (ghi snapshot cho app). Trả false khi không cần nạp.
    @discardableResult
    func load(settings: KeyboardSettings, bridge: @escaping () -> EngineBridge?,
              loaded: @escaping ([String: String]) -> Void = { _ in }) -> Bool {
        guard Self.wanted(settings) else { return false }
        if let entries { bridge()?.setSystemReplacements(entries); return true }
        cache.get { [weak self] pairs in
            guard let self else { return }
            let first = self.entries == nil
            let e = self.entries ?? SystemTextReplacement.entries(from: pairs)
            self.entries = e
            bridge()?.setSystemReplacements(e)
            if first { loaded(e) }
        }
        return true
    }
}
