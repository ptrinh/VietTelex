// WordPrediction.swift — GỢI Ý TỪ trong ô gợi ý cạnh con trỏ (CaretHint, MathHint.swift) cho
// macOS (maintainer 16/10/2026). Hai trường hợp:
//   a) HOÀN THÀNH từ đang gõ ("đư" → được / đường / đưa; tiếng Anh khi ngữ cảnh là tiếng Anh,
//      khi không âm tiết Việt nào khớp: "keyb" → keyboard, hoặc khi phím thô là tiền tố tiếng
//      Anh rõ ràng hơn mọi cách đọc tiếng Việt — `PredictionLogic.prefersEnglish`);
//   b) TỪ KẾ TIẾP ngay sau dấu cách: dòng TRIGRAM vnlm.bin cho 2 từ ngữ cảnh ("cảm ơn ␣" →
//      bạn), hoặc cặp SEED curated của iOS với MỘT từ ngữ cảnh ("cảm ␣" → ơn, "xin ␣" → lỗi —
//      SeedNextData, sinh từ UserLangModel iOS). Không bao giờ lùi về bigram thống kê một từ
//      ("Tên ␣" → gọi: quá đoán mò — Phil 16/10/2026; "tên" không có seed ⇒ không gì);
//   c) ĐUÔI EMAIL: "user@" → gmail.com, "user@ic" → icloud.com (EmailDomainPrediction — song
//      sinh iOS/Android EmailDomains): Tab chèn nguyên văn phần còn thiếu, engine reset.
// Cùng luật với mọi gợi ý cạnh con trỏ: chỉ áp dụng bằng Tab (hoặc click ứng viên), Esc tắt,
// không bao giờ tự thay, ĐỌC LẠI màn hình trước khi thay, không ở ô mật khẩu / Secure Input.
// MỘT ứng viên duy nhất (Phil 16/10/2026: không danh sách, không số thứ tự) — Tab / click
// nhận, Esc bỏ; hiện như mọi gợi ý cạnh con trỏ khác ("được  ⇥ Tab"). Gợi ý khác (sửa lỗi gõ, thêm dấu, ngày giờ, phép tính,
// chip số) đang hiện ⇒ không hiện gợi ý từ (chúng thắng); chúng tới sau thì thay gợi ý từ.
//
// CÔNG TẮC: theo đúng cài đặt hệ thống "Show inline predictive text" (System Settings →
// Keyboard → Text Input) — khoá NSGlobalDomain `NSAutomaticInlinePredictionEnabled` (không có
// khoá ⇒ mặc định của macOS: BẬT). Không có công tắc riêng trong VietTelex. Đọc một lần khi
// controller activate (đổi ô / đổi app) — không bao giờ đọc mỗi phím.
//
// DỮ LIỆU — dùng CHUNG với thanh gợi ý iOS (iOS/docs/IOS-SUGGESTIONS.md), không mô hình mới:
// VNSuggest (vnlexicon.bin, tầng 1) + SuggestRank.rankInline / nextFill (SuggestionSupport,
// tầng 2/7) + SyllableLM (vnlm.bin, mmap) + seed tầng 3 (đếm SeedData.unigrams + bảng từ kế
// tiếp SeedNextData — Scripts/gen-seed-next.sh) + DisplayCase + SensitiveWords (công tắc "Lọc
// từ nhạy cảm", mặc định bật) + EnglishLite (enlexicon.bin mmap). Các file iOS được biên dịch
// thẳng vào target macOS (project.yml).
// HỌC TỪ BẠN GÕ (16/10/2026): LearnedModel.swift (mô hình + LearnTracker, chung Linux) +
// LearnedWords.swift (kho macOS). `candidates(..., learned:)` — mô hình rỗng/nil cho đúng kết quả seed.
//
// HIỆU NĂNG (ưu tiên số 1): công tắc tắt ⇒ không nạp gì, mỗi phím một lần đọc Bool dưới khoá.
// Bật: phím chỉ hẹn giờ (`idleDelay`, huỷ khi có phím mới); hết giờ mà không có phím mới mới
// đọc màn hình (một lần) → tính ứng viên trên hàng đợi nền của CaretHint → hiện nếu vẫn chưa có
// phím nào mới (thế hệ phím). Gõ liền mạch ⇒ không đọc màn hình, không tính gì.
import Foundation
import TelexCore

// MARK: - Cài đặt hệ thống

/// "Show inline predictive text" của macOS. Tự chứa (không phụ thuộc bộ đọc cài đặt hệ thống
/// khác) — bộ nhớ đệm dưới khoá, làm mới khi controller activate.
enum SystemInlinePrediction {
    /// Khoá NSGlobalDomain (đo trên máy dev 16/10/2026: `defaults read -g` có
    /// `NSAutomaticInlinePredictionEnabled = 1`; tắt trong System Settings ⇒ 0).
    static let key = "NSAutomaticInlinePredictionEnabled"
    /// Không có khoá (chưa từng đổi) ⇒ mặc định của macOS 14+: BẬT.
    static let defaultValue = true

    /// Giá trị thô trong NSGlobalDomain → bật/tắt.
    static func resolve(_ value: Any?) -> Bool {
        if let b = value as? Bool { return b }
        if let n = value as? NSNumber { return n.boolValue }
        if let s = value as? String { return (s as NSString).boolValue }
        return defaultValue
    }

    private static let lock = NSLock()
    private static var cached: Bool?          // guarded by lock
    private static var lastReadNs: UInt64 = 0 // guarded by lock
    /// Override cho test (nil = đọc hệ thống).
    private static var forced: Bool?          // guarded by lock

    /// Bất kỳ thread. Giá trị đã đệm (lần đầu: đọc một lần).
    static var isOn: Bool {
        if let v = lock.withLock({ forced ?? cached }) { return v }
        return refresh(force: true)
    }

    /// Đọc lại từ NSGlobalDomain (CFPreferences — trong process, đồng bộ cache với cfprefsd).
    /// Gọi ở activateServer: tối đa một lần / `minInterval` (đổi ô liên tục không đọc lại).
    @discardableResult
    static func refresh(force: Bool = false, minInterval: UInt64 = 2_000_000_000) -> Bool {
        let now = DispatchTime.now().uptimeNanoseconds
        if !force, let c = lock.withLock({ () -> Bool? in
            guard let c = cached, now &- lastReadNs < minInterval else { return nil }
            return c
        }) { return c }
        CFPreferencesAppSynchronize(kCFPreferencesAnyApplication)
        let v = resolve(CFPreferencesCopyAppValue(key as CFString, kCFPreferencesAnyApplication))
        lock.withLock { cached = v; lastReadNs = now }
        return lock.withLock { forced ?? v }
    }

    /// Đọc thẳng hệ thống cho GIAO DIỆN Cài đặt. Không ghi `cached`: đường gõ tự làm mới ở
    /// activateServer và dựa vào giá trị cũ của chính nó để biết "vừa tắt" (bỏ dữ liệu đã nạp).
    static func readForDisplay() -> Bool {
        if let f = lock.withLock({ forced }) { return f }
        CFPreferencesAppSynchronize(kCFPreferencesAnyApplication)
        return resolve(CFPreferencesCopyAppValue(key as CFString, kCFPreferencesAnyApplication))
    }

    static func setForTesting(_ v: Bool?) { lock.withLock { forced = v } }
}

// MARK: - Logic thuần

enum PredictionLogic {
    /// Dừng gõ bấy nhiêu giây mới đọc màn hình + hiện (gõ liền mạch ⇒ không làm gì).
    static let idleDelay: TimeInterval = 0.3
    /// Số ứng viên HIỆN: một (Tab / click nhận nó).
    static let maxCandidates = 1
    /// Độ sâu danh sách xếp hạng — chỉ để đối chiếu bản port Windows/Linux (golden
    /// windows/app/tests/fixtures/word-prediction.tsv so cả 3 hạng đầu); ô chỉ hiện hạng 1.
    static let rankDepth = 3
    /// Hoàn thành từ chỉ khi đã gõ ít nhất bấy nhiêu chữ (1 chữ: quá nhiễu cho ô nổi).
    static let minTyped = 2
    /// Cửa sổ đọc màn hình (UTF-16) — đủ cho 2 từ ngữ cảnh.
    static let window = 64

    /// Ngữ cảnh một lượt gợi ý (dựng từ văn bản trước con trỏ — nguồn sự thật, không phải
    /// trạng thái tự dõi theo).
    struct Request: Equatable {
        /// Từ đang gõ (đang soạn) — "" = gợi ý từ kế tiếp.
        var typed: String
        /// 1–2 từ trước trong CÙNG câu (chữ thường); nil = không có / bị dấu câu cắt.
        var prev: String?
        var prev2: String?
        /// Ngữ cảnh tiếng Anh (engine: từ trước là tiếng Anh).
        var english: Bool
    }

    /// Có nên lên lịch gợi ý cho phím này không. `settingOn` = cài đặt hệ thống,
    /// `canReplace` = app đã chứng minh thay được chữ đã chốt (in-place, không marked),
    /// `secure` = ô mật khẩu / Secure Input, `otherHint` = gợi ý khác đang hiện.
    /// `canReplace` chỉ được tính khi cài đặt bật (autoclosure — tắt thì không tốn gì thêm).
    static func shouldSchedule(settingOn: Bool, canReplace: @autoclosure () -> Bool,
                               secure: Bool = false, otherHint: Bool = false) -> Bool {
        settingOn && !secure && !otherHint && canReplace()
    }

    private static func isWordChar(_ c: Character) -> Bool { c.isLetter }

    /// Văn bản trước con trỏ (`before`, kết thúc tại con trỏ) + từ đang soạn `typed` → lượt gợi
    /// ý, nil khi không nên gợi ý:
    ///  • đang gõ: `before` phải kết thúc đúng bằng `typed`, từ đứng riêng (đầu văn bản / sau
    ///    khoảng trắng), `typed` toàn chữ cái, ≥ `minTyped`;
    ///  • từ kế tiếp: `before` kết thúc bằng MỘT dấu cách ngay sau một từ toàn chữ cái.
    /// Ngữ cảnh: tối đa 2 từ trước, cách nhau đúng một dấu cách, toàn chữ cái — dấu câu / xuống
    /// dòng / ký tự khác cắt ngữ cảnh (như iOS: ngữ cảnh xoá ở dấu câu).
    static func request(before: String, typed: String, english: Bool) -> Request? {
        let b = before.precomposedStringWithCanonicalMapping
        let t = typed.precomposedStringWithCanonicalMapping
        var head: Substring
        if !t.isEmpty {
            guard t.count >= minTyped, t.allSatisfy(isWordChar), b.hasSuffix(t) else { return nil }
            head = b.dropLast(t.count)
            if let l = head.last, !(l == " " || l == "\t" || l == "\u{00A0}" || l.isNewline) { return nil }
        } else {
            guard b.hasSuffix(" ") else { return nil }
            head = b.dropLast()
            guard let l = head.last, isWordChar(l) else { return nil }   // hai dấu cách / sau dấu câu
        }
        // Lấy ngược ≤ 2 từ ngữ cảnh.
        var words: [String] = []
        var rest = head
        while words.count < 2 {
            if words.isEmpty, !t.isEmpty {
                // trước từ đang gõ: đúng một dấu cách (hoặc đầu văn bản ⇒ không ngữ cảnh)
                guard rest.last == " " else { break }
                rest = rest.dropLast()
            } else if !words.isEmpty {
                guard rest.last == " " else { break }
                rest = rest.dropLast()
            }
            var w = Substring()
            var i = rest.endIndex
            while i > rest.startIndex {
                let j = rest.index(before: i)
                guard isWordChar(rest[j]) else { break }
                i = j
            }
            w = rest[i...]
            guard !w.isEmpty, w.count <= 24 else { break }
            // chữ ngay trước từ phải là khoảng trắng / đầu văn bản ("a.b" không phải từ)
            if i > rest.startIndex {
                let c = rest[rest.index(before: i)]
                guard c == " " || c == "\t" || c == "\u{00A0}" || c.isNewline else {
                    break
                }
            }
            words.append(String(w).lowercased())
            rest = rest[..<i]
            if let c = rest.last, c.isNewline { break }
        }
        if t.isEmpty, words.isEmpty { return nil }
        return Request(typed: t, prev: words.first, prev2: words.count > 1 ? words[1] : nil, english: english)
    }

    /// Từ kế tiếp từ LM TĨNH chỉ khi có đủ HAI từ ngữ cảnh (dòng trigram mới có nghĩa) và không
    /// phải ngữ cảnh tiếng Anh. Mô hình còn đòi dòng trigram thật (`SuggestRank.topNext(...).trigram`).
    static func wantsNextWord(_ r: Request) -> Bool {
        r.typed.isEmpty && !r.english && r.prev != nil && r.prev2 != nil
    }

    /// Từ kế tiếp từ SEED (cặp curated của iOS — "cảm" → ơn, "xin" → lỗi/chào) chỉ cần MỘT từ
    /// ngữ cảnh: seed là dữ liệu chọn tay, không phải đoán bigram thống kê ("Tên ␣" vẫn không gì
    /// — "tên" không có seed). Ngữ cảnh tiếng Anh: chỉ giữ từ tiếng Anh (như iOS chế độ tiếng Anh).
    static func wantsSeedNext(_ r: Request) -> Bool { r.typed.isEmpty && r.prev != nil }

    /// Hoàn thành tiếng Anh khi: ngữ cảnh tiếng Anh, hoặc không âm tiết Việt nào khớp.
    static func wantsEnglish(_ r: Request, vietnameseHits: Int) -> Bool {
        r.english || vietnameseHits == 0
    }

    // Tiếng Anh giữa câu Việt (Phil 16/10/2026): phím thô là tiền tố tiếng Anh rõ ràng hơn mọi
    // cách đọc tiếng Việt ("ther" hiện "thẻ" → there? KHÔNG: "thẻ"/"thể" là âm tiết trọn vẹn).
    // Dò trên câu heldout (WordPredictionTests.testEnglishOverrideNeverFiresOnVietnamese): mọi
    // tiền tố ≥ 4 phím của âm tiết Việt gõ Telex + gõ không dấu — 0 lần bật nhầm.
    /// Phím thô tối thiểu (3 phím: "toi", "cam", "duoc"… quá nhập nhằng).
    static let englishMinRaw = 4
    /// Tần suất enlexicon tối thiểu của từ tiếng Anh đứng đầu (thang 0–255 chung với vnlexicon).
    static let englishMinFreq = 150
    /// Từ tiếng Anh phải hơn âm tiết Việt khớp phổ biến nhất bấy nhiêu.
    static let englishMargin = 80
    /// Chữ trên màn hình (bỏ qua dấu chưa gõ) đã là âm tiết Việt có tần suất ≥ chừng này ⇒ là
    /// tiếng Việt đang gõ ("thin" ~ thìn/thịn, "chan" ~ chán) — không bao giờ đổi sang tiếng Anh.
    static let englishMaxExact = 60

    /// Có gợi ý tiếng Anh dù ngữ cảnh Việt và vẫn có âm tiết Việt khớp không. `raw` = phím thô,
    /// `typed` = chữ trên màn hình, `pool` = VNSuggest.matches(typed) (đã bỏ chính typed),
    /// `typedFreq` = tần suất của chính typed nếu là âm tiết, `englishTop` = tần suất từ tiếng
    /// Anh hoàn thành đầu tiên của `raw` (nil = không có).
    static func prefersEnglish(raw: String, typed: String, pool: [(word: String, freq: Int)],
                               typedFreq: Int?, englishTop: Int?) -> Bool {
        guard raw.count >= englishMinRaw, raw.unicodeScalars.allSatisfy({ ($0.value | 0x20) >= 97 && ($0.value | 0x20) <= 122 }),
              let en = englishTop, en >= englishMinFreq else { return false }
        let n = typed.count
        var exact = typedFreq ?? -1, best = typedFreq ?? -1
        for m in pool {
            best = max(best, m.freq)
            if m.word.count == n { exact = max(exact, m.freq) }
        }
        return exact < englishMaxExact && en - best >= englishMargin
    }

    /// Ứng viên hoàn thành (đã xếp hạng) → tối đa `rankDepth`, chỉ từ DÀI HƠN chữ đã gõ
    /// (hoàn thành thật — biến thể chỉ khác dấu thì người gõ Telex tự gõ tiếp), bỏ trùng.
    /// Lọc TẮT: trộn từ tục tiếng Anh (`SensitiveWords.english` — enlexicon.bin không có) cùng tiền tố
    /// vào ứng viên tiếng Anh ở tần suất `SensitiveWords.englishFreq` (hoà ⇒ từ enlexicon trước; giữa
    /// chúng: `rank` (đếm seed) giảm dần rồi chữ cái), chữ hoa theo chữ đang gõ. Song sinh Windows.
    static func withVulgarEnglish(_ en: [VNSuggest.Match], typed: String, rank: (String) -> Int) -> [String] {
        let low = typed.lowercased()
        let extra = SensitiveWords.english.filter { $0.count > low.count && $0.hasPrefix(low) }
            .sorted { rank($0) != rank($1) ? rank($0) > rank($1) : $0 < $1 }
            .map { w -> String in    // = SwipeEnglish.matchCase (không kéo SwipeEnglish vào golden/Linux)
                guard let f = typed.first, f.isUppercase else { return w }
                if typed.count > 1, typed.allSatisfy({ $0.isUppercase }) { return w.uppercased() }
                return w.prefix(1).uppercased() + w.dropFirst()
            }
        var out: [String] = [], i = 0
        for m in en {
            while i < extra.count, m.freq < SensitiveWords.englishFreq { out.append(extra[i]); i += 1 }
            out.append(m.word)
        }
        return out + extra[i...]
    }

    /// Gợi ý tiếng Anh → dạng hiển thị riêng nếu có (DisplayCase: "viettelex"→"VietTelex",
    /// "github"→"GitHub"), rồi chữ hoa theo chữ đang gõ; từ không có dạng riêng giữ nguyên
    /// (đã theo chữ đang gõ). Trước 18/10/2026 nhánh tiếng Anh bỏ qua DisplayCase: "VietTel" → "Viettelex".
    static func englishDisplay(_ words: [String], typed: String, after prev: String?) -> [String] {
        words.map { w in
            let low = w.lowercased()
            let p = DisplayCase.resolve(low, after: prev)
            return p == low ? w : SuggestionCase.display(p, shift: .off, typed: typed)
        }
    }

    static func completions(_ ranked: [String], typed: String) -> [String] {
        let n = typed.count
        var seen = Set<String>(), out: [String] = []
        for w in ranked where w.count > n {
            if seen.insert(w.lowercased()).inserted { out.append(w) }
            if out.count >= rankDepth { break }
        }
        return out
    }

    /// Ứng viên đã xếp hạng → gợi ý cạnh con trỏ (CHỈ hạng 1): thay đúng từ đang gõ
    /// (`typed` — "" = chỉ chèn) bằng ứng viên + dấu cách.
    static func suggestion(_ words: [String], typed: String) -> CaretSuggestion? {
        guard let first = words.first, !first.isEmpty else { return nil }
        return CaretSuggestion(kind: .predict, display: first, replace: typed, insert: first + " ")
    }

    // Dấu cách TỰ THÊM khi nhận gợi ý ("được␣"): phím NGAY SAU là dấu câu ⇒ dấu câu dính vào từ
    // ("được." không phải "được ."). Cùng luật iOS AutoSpace (SuggestionSupport.swift — iOS gỡ /
    // dời dấu cách TỰ THÊM sau dấu câu theo phím kế; ở đây là dấu cách tự thêm sau gợi ý):
    //   . , ? ! ; :  ⇒ gỡ dấu cách, chèn dấu câu, THÊM LẠI một dấu cách ("được. ");
    //   ngoặc / nháy ĐÓNG cong ) ] } ” ’ » ›  ⇒ như trên ("được) ");
    //   /            ⇒ chỉ gỡ ("và/");
    //   phím khác (chữ, dấu cách, ⌫, mũi tên, click…) ⇒ giữ nguyên, hết hiệu lực.
    // Nháy THẲNG " ' không tính: sau dấu cách thường là nháy MỞ của từ kế.
    enum AcceptSpace: Equatable { case keep, remove, carry }
    static let acceptClosers: Set<Character> = [")", "]", "}", "\u{201D}", "\u{2019}", "»", "›"]

    static func acceptSpaceReaction(_ s: String) -> AcceptSpace {
        guard s.count == 1, let c = s.first else { return .keep }
        if AutoSpace.triggers.contains(c) || acceptClosers.contains(c) { return .carry }
        return c == "/" ? .remove : .keep
    }

    /// Chữ thay cho dấu cách tự thêm (nil = giữ nguyên dấu cách, xử lý phím như thường).
    static func acceptSpaceReplacement(_ s: String) -> String? {
        switch acceptSpaceReaction(s) {
        case .keep: return nil
        case .remove: return s
        case .carry: return s + " "
        }
    }

    /// Esc trên gợi ý hoàn thành: không gợi ý lại khi từ đang gõ vẫn bắt đầu bằng chữ đã từ
    /// chối (tới từ kế tiếp).
    static func muted(typed: String, declined: String?) -> Bool {
        guard let d = declined, !d.isEmpty, !typed.isEmpty else { return false }
        return typed.lowercased().hasPrefix(d.lowercased())
    }
}

// MARK: - Đuôi email (gõ "user@" / "user@g" → gmail.com)

/// Gợi ý tên miền email — song sinh EmailDomains (iOS/Keyboard/DomainPopup.swift, Android
/// DomainPopup.kt): cùng danh sách nhà cung cấp, cùng thứ tự (Gmail trước), khớp tiền tố sau
/// "@", chỉ chèn PHẦN CÒN THIẾU (không lặp "@" / tiền tố đã gõ). Desktop chỉ hiện MỘT gợi ý
/// (hạng 1) như gợi ý từ. Bản C++ song sinh: windows/ime/core/caret_hints.cpp,
/// linux/common/src/auto_text.cpp — sửa ở đây thì sửa y hệt bên kia.
/// Rẻ: chỉ so chuỗi trên cụm cuối, không nạp mô hình. Chạy trong cổng gợi ý từ (cài đặt hệ
/// thống "Show inline predictive text") — tắt ⇒ không bao giờ tới đây.
enum EmailDomainPrediction {
    static let providers = ["gmail.com", "icloud.com", "yahoo.com", "outlook.com"]
    /// Phần sau "@" dài hơn thế ⇒ không phải đang gõ một tên miền trong danh sách.
    static let maxPartial = 11

    private static func isDomainChar(_ c: Character) -> Bool {
        guard let a = c.asciiValue else { return false }
        return (a >= 97 && a <= 122) || (a >= 65 && a <= 90) || (a >= 48 && a <= 57) || a == 46 || a == 45
    }

    /// `[A-Za-z0-9._%+-]` — ký tự phần trước "@".
    private static func isLocalChar(_ c: Character) -> Bool {
        guard let a = c.asciiValue else { return false }
        return isDomainChar(c) || a == 95 || a == 37 || a == 43
    }

    /// Ký tự cắt phần trước "@" (đầu cụm): khoảng trắng / xuống dòng, , ; < ( : " '.
    private static func isLocalDelimiter(_ c: Character) -> Bool {
        c.isWhitespace || c.isNewline || ",;<(:\"'".contains(c)
    }

    /// `before` = văn bản trước con trỏ (GỒM từ đang soạn như đang hiện), `typed` = từ đang soạn
    /// như đang hiện ("" = không soạn), `raw` = phím thô của từ đó. nil khi không gợi ý:
    ///  • không có "@", phần trước "@" rỗng / không phải `[A-Za-z0-9._%+-]+` tới khoảng trắng /
    ///    đầu văn bản ("phúc@", "x@y@" → nil);
    ///  • phần sau "@" (đọc theo phím thô — Telex có thể đã đổi "yahoo" thành "yahô") không là
    ///    tiền tố của nhà cung cấp nào, hoặc đã gõ đủ tên miền.
    /// Kết quả: `display` = tên miền; chữ không bị đổi ⇒ `replace` "" + `insert` phần còn thiếu
    /// ("user@gm" → "ail.com"); bị Telex đổi ⇒ `replace` = từ đang soạn, `insert` = phần tên miền
    /// thay cho nó ("yahô" → "yahoo.com").
    static func suggestion(before: String, typed: String, raw: String) -> CaretSuggestion? {
        guard let at = before.lastIndex(of: "@") else { return nil }
        let partial = before[before.index(after: at)...]
        var match = String(partial)
        var mangled = false
        if !typed.isEmpty {
            guard partial.hasSuffix(typed) else { return nil }
            match = String(partial.dropLast(typed.count)) + raw
            mangled = typed.lowercased() != raw.lowercased()
        }
        guard match.count <= maxPartial, match.allSatisfy(isDomainChar) else { return nil }
        let head = before[..<at]
        var i = head.endIndex
        while i > head.startIndex {
            let j = head.index(before: i)
            if isLocalDelimiter(head[j]) { break }
            guard isLocalChar(head[j]) else { return nil }
            i = j
        }
        guard i < head.endIndex else { return nil }      // phần trước "@" rỗng
        let p = match.lowercased()
        guard let domain = providers.first(where: { $0.hasPrefix(p) && $0 != p }) else { return nil }
        if !mangled {
            return CaretSuggestion(kind: .email, display: domain, replace: "", insert: String(domain.dropFirst(p.count)))
        }
        return CaretSuggestion(kind: .email, display: domain, replace: typed,
                               insert: String(domain.dropFirst(p.count - raw.count)))
    }

    /// Cụm cuối có dáng email đang gõ (có "@" sau khoảng trắng gần nhất) — gợi ý từ thường không
    /// áp dụng ở đây.
    static func looksLikeEmailToken(_ before: String) -> Bool {
        for c in before.reversed() {
            if c == "@" { return true }
            if c.isWhitespace || c.isNewline { return false }
        }
        return false
    }
}

// MARK: - Mô hình (dữ liệu dùng chung với iOS)

/// Xếp hạng y như thanh gợi ý iOS của NGƯỜI DÙNG MỚI (UserLangModel chỉ có seed — SuggestRank,
/// cùng trọng số/lọc/hoa-thường):
///  • hoàn thành: `count` = đếm seed unigram, `ctx` = từ kế tiếp seed của từ trước (+4, LM nhân
///    damp — như iOS `Set(nextWords(after: prev, limit: 24))`);
///  • từ kế tiếp: = SuggestRank.nextFill(personal: seed) — có dòng trigram (prev2, prev) thì trigram
///    tĩnh trước rồi seed, không thì chỉ seed; không lùi bigram tĩnh.
/// KHÔNG liên kết UserLangModel (lưu file/di trú/codec: đo 16/10/2026 +~95 KB mỗi kiến trúc) hay
/// literal SeedData.bigrams: thứ tự seed đã được tính sẵn bằng chính mã iOS (SeedNextData).
/// CHỈ dùng trên hàng đợi nền của CaretHint (`work`, nối tiếp).
///
/// Học từ bạn gõ (maintainer duyệt 16/10/2026, LearnedModel.swift): chỉ đường IMK (từ bộ gõ tự
/// soạn + chốt ở ranh giới); đường tap không học (văn bản kém chắc — AX/dòng phím), không ở ô mật
/// khẩu / Secure Input / terminal / trình soạn mã / app passthrough; không đồng bộ.
final class PredictionModel {
    static let shared = PredictionModel()

    private var seedStorage: [String: Int]?
    private var seed: [String: Int] {
        if let s = seedStorage { return s }
        let s = SeedData.unigrams
        seedStorage = s
        return s
    }

    /// Từ kế tiếp seed (SeedNextData — bảng sinh từ UserLangModel iOS chỉ có seed), nạp lười.
    private var seedNextStorage: [String: [String]]?
    private var seedNextTable: [String: [String]] {
        if let s = seedNextStorage { return s }
        let s = SeedNextData.table()
        seedNextStorage = s
        return s
    }

    var isLoaded: Bool { seedStorage != nil || seedNextStorage != nil }

    /// Cài đặt hệ thống tắt ⇒ bỏ bảng seed (lexicon/LM là mmap — trang sạch, hệ thống tự thu).
    func unload() { seedStorage = nil; seedNextStorage = nil }

    private func count(_ w: String) -> Int { seed[w] ?? seed[w.lowercased()] ?? 0 }

    /// = UserLangModel.nextWords(after: prev, limit: 24) của người dùng iOS mới (chưa lọc).
    func seedNext(_ prev: String) -> [String] { seedNextTable[prev.lowercased()] ?? [] }

    /// Ứng viên (đã chỉnh hoa/thường) cho lượt `r`; `raw` = phím thô của từ đang gõ;
    /// `filterSensitive` = "Lọc từ nhạy cảm" (AppState.filterSensitive — như công tắc iOS, mặc
    /// định BẬT: SensitiveWords.filter ở đúng các chỗ thanh gợi ý iOS lọc).
    /// `learned` = "Học từ bạn gõ" (LearnedModel.swift; nil = tắt / chưa nạp ⇒ đúng kết quả
    /// seed như trước). Cùng hợp đồng iOS: count = seed + đếm học, ngữ cảnh +4 = nextWords
    /// cá nhân, từ kế tiếp = SuggestRank.nextFill(personal:triCount:) không lùi bigram tĩnh.
    func candidates(_ r: PredictionLogic.Request, raw: String, filterSensitive filterOn: Bool = true,
                    learned: LearnedModel? = nil) -> [String] {
        if r.typed.isEmpty {
            // = SuggestRank.nextFill với người dùng iOS mới (`personal` = nextWords seed ≤ 6, đã
            // lọc): có dòng trigram (prev2, prev) ⇒ trigram tĩnh trước rồi seed; không ⇒ chỉ seed
            // — KHÔNG lùi bigram tĩnh ("Tên ␣" → không gì). Hạng 1 vì thế đúng hạng 1 của iOS.
            guard PredictionLogic.wantsSeedNext(r), let prev = r.prev else { return [] }
            // personal = nextWords cá nhân (dữ liệu học ⊕ seed, ≤ 6) — cặp học chỉ vào khi đã gõ
            // ≥ LearnedModel.learnedPairMin lần (luật không đoán bigram sau một từ).
            let seeds = seedNext(prev)
            let mine = learned.map { $0.nextWords(after: prev, prev2: r.prev2, seeds: seeds, limit: 6) }
                ?? Array(seeds.prefix(6))
            var personal = SensitiveWords.filter(mine, after: prev, prev2: r.prev2, enabled: filterOn)
            // từ tục tiếng Anh (holy → shit) không có trong enlexicon; lọc bật thì đã bị bỏ ở trên
            if r.english { personal = personal.filter { EnglishLite.contains($0) || SensitiveWords.english.contains($0) } }
            var tri: [String] = [], lead: [String] = [], chain: [String] = []
            // iOS nextFill(chain:): chuỗi seed ba từ (SensitiveWords.chain — "óc bã" → đậu) sau bộ ba đã học,
            // trước trigram tĩnh / seed; lọc bật bỏ bộ ba nhạy cảm (SensitiveWords.triples)
            if PredictionLogic.wantsNextWord(r) {
                chain = SensitiveWords.filter(SensitiveWords.chain(after: prev, prev2: r.prev2), after: prev,
                                              prev2: r.prev2, enabled: filterOn)
            }
            if PredictionLogic.wantsNextWord(r), let prev2 = r.prev2, VNSuggest.lexiconId(of: prev) != nil,
               let top = SuggestRank.topNext(prev, prev2: prev2, limit: 6), top.trigram {
                tri = SensitiveWords.filter(top.words, after: prev, prev2: prev2, enabled: filterOn)
                // iOS nextFill: có dòng trigram tĩnh ⇒ bộ ba người dùng đã gõ ≥ learnedTriMin lần
                // dẫn đầu (≤ 2), rồi trigram tĩnh, rồi personal.
                if let l = learned {
                    lead = Array(personal.filter { l.trigramCount(prev2, prev, $0) >= SuggestRank.learnedTriMin }.prefix(2))
                }
            }
            let next = SuggestionFill.pad(lead, with: chain + tri + personal, need: PredictionLogic.rankDepth)
            return next.map { DisplayCase.resolve($0, after: prev, learned: learned.map { l in { l.learnedCase($0) } }) }
        }
        let typed = r.typed
        let pool = r.english ? [] : VNSuggest.matches(typed, poolLimit: 24, excluding: typed.lowercased())
        var english = PredictionLogic.wantsEnglish(r, vietnameseHits: pool.count)
        if !english, !raw.isEmpty {
            english = PredictionLogic.prefersEnglish(
                raw: raw, typed: typed, pool: pool.map { ($0.word, $0.freq) },
                typedFreq: VNSuggest.frequency(of: typed),
                englishTop: EnglishLite.completions(raw, limit: 1).first?.freq)
        }
        if !english {
            let pmi = SuggestRank.inlinePmi(pool, prev: r.prev, prev2: r.prev2)
            // ctx = nextWords seed của từ trước (iOS: Set(nextWords(after: prev, limit: 24))) ⇒
            // +4 cho ứng viên seed, LM nhân bigramDamp — cùng hợp đồng tầng 2/7.
            // Học từ bạn gõ: ngữ cảnh = nextWords cá nhân (không chặn cặp, limit 24 như iOS),
            // count = seed + đếm học (iOS: store mồi seed rồi cộng dồn).
            let ctx: Set<String> = r.prev.map { p in
                let seeds = seedNext(p)
                // lọc bật: cặp / bộ ba nhạy cảm (SensitiveWords.pairs / triples) không thưởng ngữ cảnh;
                // + chuỗi seed ba từ (SensitiveWords.chain) — như iOS ctxCache
                return Set(SensitiveWords.dropPairs(
                    SensitiveWords.chain(after: p, prev2: r.prev2)
                        + (learned.map { $0.nextWords(after: p, prev2: r.prev2, seeds: seeds, limit: 24, pairMin: 0) } ?? seeds),
                    after: p, prev2: r.prev2, enabled: filterOn))
            } ?? []
            let personalCount: (String) -> Int = learned.map { l in { self.count($0) + l.count($0) } } ?? count
            let ranked = SensitiveWords.filter(
                SuggestRank.rankInline(pool, pmi: pmi, typedLen: typed.count, count: personalCount, ctx: ctx),
                after: r.prev, prev2: r.prev2, enabled: filterOn)
            return PredictionLogic.completions(ranked, typed: typed).map {
                SuggestionCase.display(DisplayCase.resolve($0, after: r.prev, learned: learned.map { l in { l.learnedCase($0) } }),
                                       shift: .off, typed: typed)
            }
        }
        // Tiếng Anh: phím thô (a–z) — "this" có thể đang hiện "thí" sau Telex.
        let key = raw.isEmpty ? typed : raw
        let src = key.count >= PredictionLogic.minTyped ? key : typed
        let hits = EnglishLite.completions(src, limit: 24)
        let en = filterOn ? SensitiveWords.filter(hits.map(\.word), after: r.prev, prev2: r.prev2, enabled: true)
            : PredictionLogic.withVulgarEnglish(hits, typed: src, rank: count)
        return PredictionLogic.englishDisplay(PredictionLogic.completions(en, typed: typed.count >= src.count ? typed : src),
                                              typed: typed, after: r.prev)
    }
}
