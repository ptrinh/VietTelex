import Foundation

/// THỬ NGHIỆM (mặc định TẮT): bỏ lượt hỏi `selectedRange()` ở chữ đầu của từ kế tiếp khi
/// vị trí con trỏ đã biết từ chính ranh giới mình vừa xử lý.
///
/// In-place mode hỏi client con trỏ MỘT lần mỗi từ (chữ đầu) — một lượt XPC đồng bộ. Khi
/// từ trước do mình theo dõi (`anchor + onLen`) và phím kết thúc nó là MỘT dấu cách đi
/// thẳng tới app, con trỏ của từ sau đoán được: `anchor + onLen + 1`.
///
/// Số đoán có thể sai (app tự sửa chữ ở dấu cách, tự hoàn thành, sửa từ xa…), nên:
///  1. Chỉ NHỚ (arm) trong một lớp app/ô rất hẹp — xem `armBlocker`.
///  2. Số nhớ bị TIÊU bởi phím thật kế tiếp, bất kể phím gì (controller lấy nó ra ở đầu
///     mỗi keyDown) — chỉ chữ đầu từ ngay sau dấu cách mới dùng được; mọi sự kiện khác
///     (click, đổi ô, ⌘-tổ hợp, gợi ý được nhận…) xoá nó.
///  3. Từ neo bằng số đoán KHÔNG gửi lệnh có `replacementRange` nào trước khi đối chiếu:
///     chữ thường chèn tại con trỏ của app; lần thay đầu tiên đọc lại con trỏ (lượt đọc
///     vốn đã có) và so — lệch thì đọc chữ trên màn hình để tìm đúng chỗ (`verify`).
///  4. Lệch một lần ⇒ tắt cho app đó tới khi VietTelex khởi động lại (`Session`).
///
/// Tất cả là hàm thuần / struct giá trị để test ghim từng nhánh; phần nối dây nằm trong
/// TelexInputController. Công tắc tắt ⇒ không có số nhớ nào được tạo ⇒ đường phím y như cũ.
enum WordStartCaret {

    /// Số nhớ hết hạn sau khoảng này. Khoảng nghỉ giữa dấu cách và chữ đầu từ kế khi đang
    /// gõ liền là ~0,1–0,3 giây; quá 1 giây là người gõ đã dừng — đủ lâu cho những thứ
    /// mình không thấy (app tự sửa chính tả, đồng bộ, cử chỉ trackpad, đọc chính tả).
    /// Hết hạn chỉ tốn lại đúng một lượt hỏi như cũ.
    static let maxAgeNs: UInt64 = 1_000_000_000

    /// Tối đa bấy nhiêu từ LIÊN TIẾP neo bằng số đoán mà chưa lần nào đối chiếu được
    /// (từ không dấu không có lần thay nào để so) — từ kế tiếp hỏi thật rồi so với số đoán.
    static let maxChain = 4

    /// Con trỏ đoán cho chữ đầu của từ kế tiếp.
    struct Memo: Equatable {
        let caret: Int
        let stampNs: UInt64
        /// Số từ liên tiếp trước đó đã neo bằng số đoán mà chưa đối chiếu.
        let chain: Int
    }

    // MARK: - Lớp app

    struct AppFacts: Equatable {
        var hasBundleID = true
        /// App đã được xếp loại in-place tốt và KHÔNG bị ghim tay (AppState.isLearnedInPlace).
        var learnedInPlace = true
        /// Ô đang focus đã qua một lần thay được kiểm (fieldVerified) kể từ lần focus/click gần nhất.
        var fieldVerified = true
        var needsProbe = false
        var asyncApply = false
        var offset0Append = false
        var webKitBrowser = false
        var perFieldBrowser = false
        var officeWebHost = false
        var spotlightOrLauncher = false
        var terminal = false
        /// Đã lệch một lần trong phiên này (Session.isDisabled).
        var sessionDisabled = false
    }

    enum AppBlocker: String, Equatable {
        case noBundleID, notLearnedInPlace, fieldNotVerified, needsProbe, asyncApply
        case offset0Append, webKitBrowser, perFieldBrowser, officeWebHost
        case spotlightOrLauncher, terminal, sessionDisabled
    }

    /// nil = app/ô thuộc lớp được phép. Không chắc ⇒ có lý do chặn.
    static func appBlocker(_ f: AppFacts) -> AppBlocker? {
        if !f.hasBundleID { return .noBundleID }
        if f.sessionDisabled { return .sessionDisabled }
        if !f.learnedInPlace { return .notLearnedInPlace }
        if f.needsProbe { return .needsProbe }
        if f.asyncApply { return .asyncApply }
        if f.offset0Append { return .offset0Append }
        if f.webKitBrowser { return .webKitBrowser }
        if f.perFieldBrowser { return .perFieldBrowser }
        if f.officeWebHost { return .officeWebHost }
        if f.spotlightOrLauncher { return .spotlightOrLauncher }
        if f.terminal { return .terminal }
        if !f.fieldVerified { return .fieldNotVerified }
        return nil
    }

    // MARK: - Nhớ ở ranh giới (arm)

    /// Những gì đã xảy ra ở phím ranh giới vừa xử lý.
    struct BoundaryFacts: Equatable {
        var flagOn = true
        /// Từ vừa kết thúc đang được theo dõi in-place (tracking) và có ít nhất một ký tự.
        var trackedWord = true
        /// Phím là đúng MỘT dấu cách U+0020, không ⌘⌃⌥, không phải phím lặp do giữ.
        var plainSpace = true
        /// Phím đi thẳng tới app (handle trả false): mình không chèn gì thay nó.
        var keyPassesNatively = true
        /// boundary() đã viết lại từ (gõ tắt, khôi phục tiếng Anh) hoặc sửa ngược đã áp.
        var rewrote = false
        var marked = false
        var edgeWord = false
        /// Click có được báo về không (tap đang chạy + có quyền Trợ năng). Không ⇒ một cú
        /// click dời con trỏ là vô hình với mình.
        var mouseObservable = true
        /// Một gợi ý cạnh con trỏ (sửa lỗi gõ, thêm dấu, từ kế tiếp, sửa ngược…) có thể
        /// được nhận bằng click và thay chữ sau lưng mình.
        var hintMayApply = false
        /// Số từ liên tiếp đã neo bằng số đoán mà chưa đối chiếu, TÍNH CẢ từ vừa kết thúc.
        var unverifiedChain = 0
        var app = AppFacts()
    }

    enum ArmBlocker: Equatable {
        case flagOff, untrackedWord, notPlainSpace, keyNotNative, rewrote, marked, edgeWord
        case mouseNotObservable, hintMayApply, badCaret
        case app(AppBlocker)
    }

    static func armBlocker(_ f: BoundaryFacts) -> ArmBlocker? {
        if !f.flagOn { return .flagOff }
        if !f.trackedWord { return .untrackedWord }
        if !f.plainSpace { return .notPlainSpace }
        if f.marked { return .marked }
        if f.edgeWord { return .edgeWord }
        if f.rewrote { return .rewrote }
        if !f.keyPassesNatively { return .keyNotNative }
        if !f.mouseObservable { return .mouseNotObservable }
        if f.hintMayApply { return .hintMayApply }
        if let b = appBlocker(f.app) { return .app(b) }
        return nil
    }

    /// Số nhớ cho từ kế tiếp, hoặc nil (kèm lý do qua `armBlocker`). `wordEnd` = cuối từ
    /// vừa kết thúc theo sổ của mình (anchor + onLen); dấu cách thêm đúng một ký tự.
    static func memo(after f: BoundaryFacts, wordEnd: Int, nowNs: UInt64) -> Memo? {
        guard armBlocker(f) == nil, wordEnd > 0, wordEnd < Int.max - 1 else { return nil }
        return Memo(caret: wordEnd + 1, stampNs: nowNs, chain: max(0, f.unverifiedChain))
    }

    // MARK: - Chữ đầu từ: dùng số nhớ hay hỏi

    struct StartFacts: Equatable {
        var memo: Memo?
        var flagOn = true
        var nowNs: UInt64 = 0
        var marked = false
        /// Spotlight vừa đổi phiên — số con trỏ của từ này vốn đã không được tin.
        var distrustAnchor = false
        /// Launcher vừa activate: chữ đầu từ có thể đã do tap gõ (TapHandoff).
        var tapHandoffPending = false
        /// Phím này có thể sửa dấu từ ĐÃ gõ (re-edit) — cần con trỏ thật để đọc màn hình.
        var reEditKey = false
        /// Phím không phải một phím gõ thường: bản sao do chính mình post, phím ngay sau
        /// dead key, phím lặp do giữ, phím ngay sau đoạn chèn nguyên văn.
        var unusualKey = false
    }

    enum QueryReason: String, Equatable {
        case noMemo, flagOff, expired, marked, distrustedAnchor, tapHandoff, unusualKey, reEditKey, chainLimit

        /// Lượt hỏi thật này có nên được so với số đoán không: chỉ khi số đoán lẽ ra dùng
        /// được (còn hạn, không có gì báo con trỏ dời) — lệch ở đây nghĩa là luật xoá số
        /// nhớ có lỗ hổng với app này.
        var comparesPrediction: Bool { self == .chainLimit || self == .reEditKey }
    }

    enum Decision: Equatable {
        case useRemembered(caret: Int, chain: Int)
        case query(QueryReason)
    }

    static func decide(_ f: StartFacts) -> Decision {
        guard let m = f.memo else { return .query(.noMemo) }
        if !f.flagOn { return .query(.flagOff) }
        // Đồng hồ lùi (không thể với uptime, nhưng số học không dấu phải an toàn) ⇒ coi như hết hạn.
        if f.nowNs < m.stampNs || f.nowNs - m.stampNs > maxAgeNs { return .query(.expired) }
        if f.marked { return .query(.marked) }
        if f.distrustAnchor { return .query(.distrustedAnchor) }
        if f.tapHandoffPending { return .query(.tapHandoff) }
        if f.unusualKey { return .query(.unusualKey) }
        if f.reEditKey { return .query(.reEditKey) }
        if m.chain >= maxChain { return .query(.chainLimit) }
        return .useRemembered(caret: m.caret, chain: m.chain + 1)
    }

    /// Lượt hỏi thật có khớp số đoán không (chỉ gọi khi `reason.comparesPrediction`).
    static func queryMatches(memo: Memo, caret: Int?, selectionLength: Int) -> Bool {
        caret == memo.caret && selectionLength == 0
    }

    // MARK: - Đối chiếu ở lần thay đầu tiên của từ neo bằng số đoán

    enum Check: Equatable {
        /// Con trỏ app đúng bằng số mình tính: số đoán đúng.
        case confirmed
        /// Lệch, nhưng chữ trên màn hình (hoặc luật cũ khi không đọc được) nói neo đang đúng.
        case keepAnchor
        /// Lệch: từ đang soạn thật ra bắt đầu ở đây.
        case moveAnchor(Int)
        /// Lệch và không chỗ nào khớp: bỏ theo dõi, lần thay này tính theo con trỏ app (per-op).
        case untracked

        /// Mọi kết quả khác `confirmed` đều là bằng chứng app này không hợp để bỏ lượt hỏi.
        var isMismatch: Bool { self != .confirmed }
    }

    /// `anchor`/`onLen`: cửa sổ từ đang soạn theo sổ của mình (anchor là số đoán).
    /// `fresh`: con trỏ app vừa đọc (nil = không có). `onScreen`: chữ của từ đang nằm
    /// trên màn hình TRƯỚC lần thay này. `read`: đọc chữ của app trong một khoảng
    /// (nil = không đọc được) — chỉ được gọi khi con trỏ lệch.
    ///
    /// Vì sao so chữ phân biệt được: từ neo bằng số đoán luôn đứng ngay sau một dấu cách,
    /// nên cửa sổ lệch k ký tự sẽ chứa dấu cách đó (lệch phải) hoặc chạy quá cuối từ (lệch trái).
    static func verify(anchor: Int, onLen: Int, fresh: Int?, onScreen: String?,
                       read: (NSRange) -> String?) -> Check {
        let expected = anchor + onLen
        guard let fresh else { return .keepAnchor }
        if fresh == expected { return .confirmed }
        // Luật cũ của lần re-anchor: con trỏ XA HƠN thì tin, gần hơn là số thiu khi gõ nhanh.
        let legacy: Check = fresh > expected ? .moveAnchor(anchor + (fresh - expected)) : .keepAnchor
        guard let word = onScreen, onLen > 0, word.utf16.count == onLen, anchor >= 0 else { return legacy }
        func holds(_ start: Int) -> Bool? {
            guard start >= 0 else { return false }
            guard let s = read(NSRange(location: start, length: onLen)) else { return nil }
            return s.utf16.elementsEqual(word.utf16)
        }
        let atPrediction = holds(anchor)
        let atFresh = holds(fresh - onLen)
        switch (atPrediction, atFresh) {
        case (true?, true?): return legacy                      // không phân biệt được
        case (true?, _): return .keepAnchor                     // con trỏ đọc về bị thiu
        case (_, true?): return .moveAnchor(fresh - onLen)      // số đoán sai, chữ nằm ở con trỏ app
        case (false?, false?): return .untracked                // không biết từ nằm đâu
        default: return legacy                                  // app không cho đọc chữ
        }
    }

    /// ⌫ giữa từ neo bằng số đoán: cửa sổ chỉ được viết lại khi con trỏ khớp TUYỆT ĐỐI
    /// (dung sai Chromium của trackedWindowIsFresh không áp cho số đoán).
    static func backspaceMayRewrite(predicted: Bool, caret: Int?, selectionLength: Int, expected: Int) -> Bool {
        !predicted || (caret == expected && selectionLength == 0)
    }

    // MARK: - Sổ phiên (đếm + tự tắt theo app)

    /// Trạng thái trong bộ nhớ của phiên chạy này — chỉ số đếm và bundle id, không bao giờ chữ.
    struct Session: Equatable {
        private(set) var skipped = 0
        private(set) var queried = 0
        private(set) var confirmed = 0
        private(set) var mismatches = 0
        private(set) var disabled: [String] = []
        /// Chặn danh sách phình vô hạn (mỗi app tối đa một mục; quá ngưỡng ⇒ tắt hẳn).
        static let maxDisabled = 64

        var allDisabled: Bool { disabled.count >= Self.maxDisabled }
        func isDisabled(_ bundleID: String?) -> Bool {
            guard let id = bundleID else { return true }
            return allDisabled || disabled.contains(id)
        }

        mutating func noteSkipped() { skipped += 1 }
        mutating func noteQueried() { queried += 1 }
        mutating func noteConfirmed() { confirmed += 1 }
        /// Trả true nếu đây là lần đầu app này bị tắt (để ghi log một dòng).
        @discardableResult
        mutating func noteMismatch(_ bundleID: String?) -> Bool {
            mismatches += 1
            guard let id = bundleID, !disabled.contains(id), !allDisabled else { return false }
            disabled.append(id)
            return true
        }

        /// Cứ bấy nhiêu chữ đầu từ thì ghi một dòng tổng kết vào nhật ký gỡ lỗi.
        static let summaryEvery = 50
        var summaryDue: Bool { (skipped + queried) > 0 && (skipped + queried) % Self.summaryEvery == 0 }

        var summary: String {
            let total = skipped + queried
            let pct = total > 0 ? Int((Double(skipped) / Double(total) * 100).rounded()) : 0
            return "word-start caret: skipped=\(skipped) queried=\(queried) (\(pct)% skipped) "
                + "confirmed=\(confirmed) mismatches=\(mismatches) "
                + "disabled=\(disabled.isEmpty ? "(none)" : disabled.joined(separator: ","))"
        }
    }

    /// MAIN-thread only (controller + Settings).
    static var session = Session()

    #if DEBUG
    /// Test seam: harness không có tap thật — ép "click được báo về".
    static var _testMouseObservable: Bool?
    #endif
}
