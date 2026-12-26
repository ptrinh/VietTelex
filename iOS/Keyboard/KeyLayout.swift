// KeyLayout — bảng tỉ lệ phím THUẦN (không UIKit) để unit-test được. KeyboardView
// dựng constraint từ đây. Quy tắc (bug 26/09/2026: nút 🌐 hàng đáy iPad nhảy
// size; hàng 1 iPad thành 12 phím bằng nhau sau khi từ mẫu câu về): mỗi hàng chỉ
// được ĐÚNG MỘT phím co giãn (units = nil), hoặc không phím nào nếu hàng đó là
// hàng neo quyết định bề rộng phím chữ. Hai phím "tự do" = UIKit chia tuỳ lúc.
import CoreGraphics

enum KeyLayout {
    struct Key { let id: String; let units: CGFloat? }   // nil = co giãn

    /// iPad plane chữ — units = bội số bề rộng phím chữ q. Hàng 1 KHÔNG có phím
    /// co giãn: nó quyết định q. Đo ảnh iPad Pro 11" stock.
    static let padRows: [[Key]] = [
        [Key(id: "tab", units: 1.31)] + letters("qwertyuiop") + [Key(id: "back", units: 1.31)],
        [Key(id: "caps", units: 1.67)] + letters("asdfghjkl") + [Key(id: "return", units: nil)],
        [Key(id: "shiftL", units: 2.2)] + letters("zxcvbnm")
            + [Key(id: "!,", units: 1), Key(id: "?.", units: 1), Key(id: "shiftR", units: nil)],
    ]
    static let padAnchorRow = 0

    /// Hàng phím số tuỳ chọn (Settings → "Hàng phím số"), nằm TRÊN hàng tab.
    /// Cùng 12 phím như hàng neo nên số 1…0 thẳng cột q…p: "-" rộng như tab,
    /// "=" co giãn (= đúng phần của ⌫). Không có ký tự phụ vuốt xuống.
    static let padNumberRow: [Key] =
        [Key(id: "-", units: 1.31)] + letters("1234567890") + [Key(id: "=", units: nil)]
    static let digits = "1234567890".map { String($0) }

    /// Plane 123 / #+= iPhone (và bàn tách đôi): các hàng ký tự TRÊN hàng 3 [#+=|123] (phoneThirdRow) ⌫.
    static let phoneNumberRows: [[String]] = [
        digits,
        // $ ở đúng chỗ bàn phím EN (user 2026-07-23); ₫ chuyển sang plane #+=
        ["-","/",":",";","(",")","$","&","@","\""],
    ]
    static let phoneSymbolRows: [[String]] = [
        ["[","]","{","}","#","%","^","*","+","="],
        // Tiền tệ: €, £, ¥, ₫; "•" sang hàng 3 (#195)
        ["_","\\","|","~","<",">","€","£","¥","₫"],
    ]
    /// Bật hàng số: plane 123 mượn phoneSymbolRows[0] ⇒ plane #+= thay hàng đó bằng hàng này
    /// (#195 — trước đây hai plane cùng hàng [ ] { } …). Song sinh Android KeyLayout.SYM_EXTRA.
    static let phoneSymbolExtraRow: [String] = ["×","÷","±","≠","≈","√","π","∞","¢","®"]
    /// Hàng 3 plane 123 (giữa #+= và ⌫): đủ 5 phím đúng chỗ như bàn phím gốc — phoneThirdRow.
    static let phoneNumberThird: [String] = [".",",","?","!","'"]
    /// Hàng 3 plane #+= — ký tự plane 123 không có (#195: "`" trước đây không gõ được).
    static let phoneSymbolThird: [String] = ["`","•","°","§","©"]
    /// Dấu câu cạnh phím cách ở hàng đáy plane 123 / #+= iPhone (bottomRow / splitBottomRow).
    static let phoneSymbolicBottomPuncts: Set<String> = [","]
    /// Dấu câu cạnh space hàng đáy plane 123 / #+= iPhone theo "Phím cạnh dấu cách" (#202): Tắt ⇒
    /// không phím (space rộng như bàn phím gốc; "," vẫn ở hàng 3 plane 123); còn lại ⇒ ",".
    static func phoneSymbolicBottom(_ side: SpaceSideKey) -> [String] {
        side == .off ? [] : phoneSymbolicBottomPuncts.sorted()
    }
    /// Ký tự hàng 3. Plane 123: LUÔN đủ ". , ? ! '" như bàn phím gốc, kể cả khi hàng đáy cũng có
    /// "," (17/12/2026: bỏ "," ⇒ còn 4 phím to hơn, lệch chỗ so với thói quen tay). Plane #+=:
    /// phoneSymbolThird. Song sinh Android KeyLayout.thirdChars.
    static func phoneThirdRow(numbers: Bool) -> [String] {
        numbers ? phoneNumberThird : phoneSymbolThird
    }
    /// Bàn tách đôi: số ký tự hàng 3 ở nửa trái (còn lại nửa phải).
    static func thirdSplitLeft(_ n: Int) -> Int { n / 2 }
    /// Hàng ký tự plane 123 / #+= iPhone. Bật hàng số (field report 18/10/2026: "hàng phím số
    /// khi bấm chuyển lại bị mất dẫn đến hụt hàng… khoảng cách các phím không cân đối, toàn bấm
    /// nhầm"): trước đây plane số giữ 4 hàng trong vùng phím đã cao thêm hàng số ⇒ mọi hàng cao
    /// ~1,2×, hàng 1…0 nhảy chỗ, mọi phím dời dọc khi chạm 123/ABC. Giờ plane số / ký hiệu có
    /// ĐÚNG hàng số của plane chữ (1…0, cùng khung) + 2 hàng ký hiệu + hàng 3 + hàng đáy ⇒ 5 hàng
    /// cao y hệt plane chữ. Hàng ký hiệu thêm của plane 123 = hàng đầu plane #+=; plane #+= thay nó
    /// bằng phoneSymbolExtraRow (#195: không lặp ký tự giữa hai plane). Hàng thêm nằm NGAY DƯỚI hàng
    /// số (#142): hàng - / : ; ( ) … giữ đúng vị trí thứ 3 từ dưới lên như plane 123 của bàn phím gốc.
    static func phoneSymbolicRows(numbers: Bool, numberRow: Bool) -> [[String]] {
        guard numberRow else { return numbers ? phoneNumberRows : phoneSymbolRows }
        return numbers ? [digits, phoneSymbolRows[0], phoneNumberRows[1]]
                       : [digits, phoneSymbolExtraRow, phoneSymbolRows[1]]
    }

    /// Hàng số thấp hơn hàng chữ như bàn phím Android gốc — tổng bàn phím tăng ít. Tỉ lệ tính trên PHÍM
    /// (không tính khe rowGap phía trên mỗi hàng). Trước 12/10/2026: 0.75 × cả HÀNG (khe
    /// 10 + phím) ⇒ phím số chỉ 30.5pt cạnh phím chữ 44 dọc (69%), 20pt cạnh 30 ngang —
    /// tester Plus 1.2.8: "phím số nhỏ quá so với phím chữ, nhìn không cân đối".
    static let numberKeyRatio: CGFloat = KeyGeometry.numberKeyRatio
    /// Cao hàng số (khe + phím) khi hàng chữ cao `unit` (khe + phím).
    static func numberRowHeight(unit: CGFloat, fullHeight: Bool = false) -> CGFloat {
        KeyGeometry.numberRowHeight(unit: unit, fullHeight: fullHeight)
    }
    /// Hàng số = `numberRowMultiplier` × hàng chữ + `numberRowConstant` (constraint Auto Layout).
    /// Tuỳ chọn cao bằng hàng chữ: multiplier 1, constant 0.
    static let numberRowMultiplier: CGFloat = numberKeyRatio
    static var numberRowConstant: CGFloat { numberRowConstant(fullHeight: false) }
    static func numberRowMultiplier(fullHeight: Bool) -> CGFloat { KeyGeometry.numberKeyRatio(fullHeight: fullHeight) }
    static func numberRowConstant(fullHeight: Bool) -> CGFloat {
        (1 - numberRowMultiplier(fullHeight: fullHeight)) * KeyGeometry.rowGap
    }

    /// Tổng chiều cao vùng phím. `base` = 4 hàng chuẩn, `adjust` = ±pt MỖI hàng
    /// (Settings). Hàng số bật → thêm một hàng số (numberRowHeight), cho MỌI plane (bàn phím
    /// không đổi chiều cao khi chuyển 123/emoji — host relayout dở dang, xem updateSuggestionChrome).
    static func keyAreaHeight(base: CGFloat, adjust: CGFloat, numberRow: Bool,
                              fullHeight: Bool = false) -> CGFloat {
        let unit = (base + adjust * 4) / 4
        return unit * 4 + (numberRow ? numberRowHeight(unit: unit, fullHeight: fullHeight) : 0)
    }
    /// Ngược của keyAreaHeight: cao một hàng chữ chuẩn từ tổng vùng phím.
    static func rowUnit(keyArea: CGFloat, numberRow: Bool, fullHeight: Bool = false) -> CGFloat {
        numberRow ? (keyArea - numberRowConstant(fullHeight: fullHeight))
            / (4 + numberRowMultiplier(fullHeight: fullHeight)) : keyArea / 4
    }

    // MARK: Chiều cao bàn phím (bug tester 1.2.x: phím co lại ở Notes/Facebook, lúc
    // ngẫu nhiên, và khi tìm emoji). Quy tắc: vùng phím LUÔN đủ `keyArea`.

    /// Chế độ bố trí dọc: phím thường (strip ở trên), lưới emoji (lấn strip), tìm emoji
    /// (ô tìm + 4 hàng chữ — ô tìm KHÔNG ăn vào chiều cao phím).
    enum ChromeMode { case keys, emoji, emojiSearch }
    struct Chrome: Equatable {
        var rowsTop: CGFloat   // strip phía trên vùng hàng
        var rows: CGFloat      // chiều cao vùng hàng (kể cả ô tìm emoji)
        var total: CGFloat     // chiều cao xin host
        /// Sàn khoảng trên hàng phím khi host cấp THIẾU (strip chỉ nhường tới đây).
        var minTop: CGFloat = 0
    }

    /// Khoảng trống tối thiểu phía trên hàng phím đầu cho balloon/popup ký tự phụ.
    /// Extension KHÔNG vẽ được ra ngoài inputView ⇒ chỗ này phải nằm trong bàn phím.
    /// Bug Phil 30/09/2026: tắt thanh gợi ý (strip 0) hoặc host cấp thiếu
    /// (strip nhường hết) ⇒ balloon "3" trên phím "e" bị cắt nửa ở mép trên. Stock cũng
    /// chừa đệm trên. 20pt + khe hàng 10 ⇒ bubble ≥ 24pt (chữ co cho vừa, không cắt).
    static let balloonHeadroom: CGFloat = 20
    /// Đệm trên tối thiểu khi KHÔNG có gì vẽ lên trên hàng đầu (ô phóng to tắt, giữ phím ra ký
    /// tự phụ tắt): 2 + khe hàng 10–11 ≈ 12–13pt như stock tắt thanh dự đoán (đo iOS 27,
    /// 12/10/2026). Trước đây luôn 20 ⇒ tắt gợi ý + tắt hết phụ trợ vẫn dư dải trống (#119).
    static let minimalHeadroom: CGFloat = 2
    static func headroom(needsBalloon: Bool) -> CGFloat { needsBalloon ? balloonHeadroom : minimalHeadroom }

    /// Bo 2 góc trên của nền theme tự vẽ (OLED, pastel, ảnh nền) theo khung kính bàn phím
    /// iPhone iOS 26+: khung hệ thống bo góc trên ĐÚNG ở mép trên cửa sổ extension, nền đục
    /// góc vuông che mất ⇒ góc đen vuông lòi trên nền app. Đo Safari iOS 27 sim (iPhone 17,
    /// 05/10/2026): profile góc khớp cung TRÒN bán kính 25pt (75px @3x) — cornerCurve .circular.
    /// iPad / iOS < 26: 0 (chưa đo — giữ góc vuông như cũ).
    static func backdropCornerRadius(phone: Bool, systemMajor: Int) -> CGFloat {
        phone && systemMajor >= 26 ? 25 : 0
    }
    /// Hàng ô tìm emoji (ô 38pt + đệm 5/3) — như dải tìm của stock.
    static let emojiSearchRow: CGFloat = 46
    static func emojiSearchBarHeight(strip: CGFloat) -> CGFloat { max(emojiSearchRow, strip) }

    static func chrome(keyArea: CGFloat, strip: CGFloat, mode: ChromeMode,
                       headroom: CGFloat = balloonHeadroom) -> Chrome {
        // Strip hiệu dụng: không thấp hơn headroom balloon (bar tắt / thu gọn vẫn chừa đệm).
        let strip = max(strip, headroom)
        switch mode {
        case .keys: return Chrome(rowsTop: strip, rows: keyArea, total: keyArea + strip,
                                  minTop: headroom)
        case .emoji: return Chrome(rowsTop: 0, rows: keyArea + strip, total: keyArea + strip)
        case .emojiSearch:
            // Ô tìm nằm chỗ strip (bar gợi ý ẩn); phần nó cao hơn strip thì bàn phím cao
            // thêm như stock — trước đây nó chen vào keyArea ⇒ 4 hàng chữ bị ép còn ~80%.
            // Ô tìm (≥ 46) cao hơn headroom ⇒ balloon hàng chữ đầu có chỗ trong ô tìm.
            let bar = emojiSearchBarHeight(strip: strip)
            return Chrome(rowsTop: 0, rows: keyArea + bar, total: keyArea + bar)
        }
    }

    /// Strip gợi ý: giữ theo CÔNG TẮC toàn cục, không theo từng ô. Trước đây ô từ chối
    /// gợi ý (mật khẩu, autocorrect = .no — ô tìm Facebook, trait Notes đọc chập chờn)
    /// làm bàn phím thấp 34pt rồi cao lại khi đang hiện; host không phải lúc nào cũng
    /// cấp lại chiều cao ⇒ strip (999) thắng, hàng phím (900) bị ép.
    static func stripHeight(reserved: Bool, open: CGFloat) -> CGFloat {
        reserved ? open : 0
    }

    // MARK: Chiều cao xin host — phải ĐÚNG ngay lần đầu (tester 29/10/2026, Zalo)
    // Zalo (và host kiểu đó) đặt thanh nhập theo chiều cao bàn phím xin LẦN ĐẦU, bỏ qua lần đổi
    // sau ⇒ thanh nhập nằm sau thanh gợi ý. Lúc viewWillAppear KeyboardView chưa layout (bounds
    // 0) mà hình học iPhone (StockSize) theo bề ngang: máy ≥ 420pt (Air / Plus / Pro Max) xin
    // thấp hơn ~20pt rồi mới tăng ở lượt layout. Controller đưa bề ngang + màn hình ĐOÁN trước.

    /// Chiều cao bàn phím tự xin (CHƯA cộng HostFill) — KeyboardView.updateSuggestionChrome.
    static func requestedHeight(spec: KeyGeometry.RowSpec, numberRow: Bool, numberRowFullHeight: Bool,
                                strip: CGFloat, headroom: CGFloat, mode: ChromeMode = .keys,
                                bottomInset: CGFloat = 0) -> CGFloat {
        chrome(keyArea: spec.keyArea(numberRow: numberRow, fullHeight: numberRowFullHeight),
               strip: strip, mode: mode, headroom: headroom).total + bottomInset
    }

    /// Bề ngang dùng cho hình học: bề ngang thật khi đã layout, trước đó bề ngang đoán (hint).
    static func layoutWidth(bounds: CGFloat, hint: CGFloat?) -> CGFloat {
        bounds > 0 ? bounds : max(hint ?? 0, 0)
    }

    /// iPhone có nút Home (SE 2/3, 8, 8 Plus): cạnh dài màn hình < 812 (mọi iPhone Face ID ≥ 812).
    /// Đoán `needsInputModeSwitchKey` (chỉ đáng tin ở didAppear) để hình học + chiều cao lúc
    /// viewWillAppear đã đúng (homeButton đổi bước hàng / đệm đáy ⇒ đổi chiều cao).
    static func phoneHasHomeButton(screen: CGSize) -> Bool {
        let long = max(screen.width, screen.height)
        return long > 0 && long < 812
    }

    /// Đoán phím 🌐 trước khung đầu (viewWillAppear): giá trị THẬT lần trước (GlobeMemory) thắng
    /// trên mọi loại máy; chưa có ⇒ iPhone đoán theo nút Home, iPad không đoán (nil = giữ nguyên).
    /// didAppear vẫn sửa nếu sai.
    static func preFrameGlobeGuess(remembered: Bool?, phone: Bool, screen: CGSize?) -> Bool? {
        if let remembered { return remembered }
        guard phone, let screen else { return nil }
        return phoneHasHomeButton(screen: screen)
    }

    /// iPhone ngang theo BỀ NGANG view (dọc ≤ 440pt, ngang ≥ 568pt) — không tin
    /// interfaceOrientation của scene extension (có lúc lệch với host ⇒ xin 162pt ngang
    /// khi đang dọc = phím lùn). width 0 (chưa layout) thì mới dùng orientation.
    static func isPhoneLandscape(width: CGFloat, sceneLandscape: Bool?) -> Bool {
        if width > 0 { return width > 500 }
        return sceneLandscape ?? false
    }

    // MARK: iPhone gập (iPhone Duo, iOS 27.1 sim — đo 06/10/2026)
    // Bug: mở máy (màn 951×669 ngang) view extension rộng 801 (hệ thống chừa 75pt mỗi bên
    // cho 🌐/mic), trait regular/regular, safeAreaInsets.bottom = 18 (vạch home). Cũ coi đây
    // là "iPhone ngang" (width > 500 ⇒ 162pt) VÀ hàng đáy (stack insetsLayoutMarginsFromSafeArea)
    // ăn luôn 18pt safe area vào lề dưới ⇒ phím hàng đáy 40.5 − 10 − 18 ≈ 12pt (viên thuốc
    // dẹt). Stock cùng máy: bước hàng 51.7, phím 38, hàng đáy cách đáy màn hình 20pt.

    /// Dạng bàn phím iPhone theo hình học THẬT (không đoán theo idiom / orientation):
    ///  • `.unfolded`: iPhone gập đang MỞ — màn gần vuông (cạnh ngắn ≥ 600pt; iPhone thường
    ///    ≤ 440) hoặc trait regular cả hai chiều (iPhone thường không bao giờ có).
    ///  • `.landscape` / `.portrait`: như cũ theo bề ngang view (isPhoneLandscape) — máy gập
    ///    đang GẬP (466×678) rơi vào đây như một iPhone thường.
    enum PhoneForm: Equatable { case portrait, landscape, unfolded }
    static func phoneForm(viewWidth: CGFloat, screenSize: CGSize?, regularBoth: Bool = false,
                          sceneLandscape: Bool? = nil) -> PhoneForm {
        if let s = screenSize, min(s.width, s.height) >= unfoldedMinShortSide { return .unfolded }
        if regularBoth { return .unfolded }
        return isPhoneLandscape(width: viewWidth, sceneLandscape: sceneLandscape) ? .landscape : .portrait
    }
    static let unfoldedMinShortSide: CGFloat = 600

    /// Vùng phím 4 hàng chuẩn theo dạng: dọc 216 (KeyGeometry), ngang 162, máy gập mở 208
    /// (stock Duo mở: bước hàng 51.7 ≈ 4 × 52).
    static func phoneKeyAreaBase(_ f: PhoneForm) -> CGFloat {
        switch f {
        case .portrait: return 216
        case .landscape: return 162
        case .unfolded: return 208
        }
    }

    /// Phần safe area ĐÁY của view bàn phím mà hàng phím phải tránh (vạch home trên máy gập
    /// mở). Hàng phím đặt TRÊN dải này và bàn phím xin cao thêm đúng bằng nó ⇒ 4 hàng giữ đủ
    /// cao. iPhone thường = 0 (vùng 🌐/mic hệ thống nằm dưới view) ⇒ không đổi gì. iPad giữ
    /// nguyên cách cũ (bỏ qua safe area ≈5pt). Trần 40: khung tạm lúc host settle (view cỡ
    /// màn hình) không kéo bàn phím cao vô lý.
    static func keyboardSafeBottom(pad: Bool, viewSafeBottom: CGFloat) -> CGFloat {
        pad ? 0 : min(max(viewSafeBottom, 0), 40)
    }

    /// Hàng đáy — units = PHẦN của bề rộng hàng (multiplier theo stack width).
    /// iPad full plane chữ = stock [🌐][.?123][☺︎][space][.?123][⌨︎] — KHÔNG phím ","
    /// riêng (phím "!," hàng 3 đã có ","; Phil 27/09). Đo stock Pro 11": 58.7 / 88 trên 834.
    static let padBottom: [Key] = [
        Key(id: "globe", units: 0.068), Key(id: "plane", units: 0.068),
        Key(id: "emoji", units: 0.068), Key(id: "space", units: nil),
        Key(id: "plane2", units: 0.102), Key(id: "dismiss", units: 0.102),
    ]
    /// iPhone: đo stock iOS 26/27 (KeyGeometry): 123 / emoji 43.3pt trên 402 (0.108), "."
    /// bằng phím chữ (0.083), return 0.156 — cũ 0.12/0.12/0.075/0.14 làm phẩy lệch phải
    /// 12pt, return 7pt so với chỗ ngón quen.
    static let phoneBottom: [Key] = [
        Key(id: "plane", units: 0.108), Key(id: "globe", units: 0.10),
        Key(id: "emoji", units: 0.108), Key(id: "space", units: nil),
        Key(id: "comma", units: 0.083), Key(id: "return", units: 0.156),
    ]
    /// "," hàng đáy plane CHỮ iPhone hẹp hơn stock "." (0.083 → 0.071 ≈ 28.5pt trên 402,
    /// phím chữ 33.3): phần dư cho space — chạm space hay lẹm sang "," (Phil 06/10/2026,
    /// kèm KeyHitBias). Mép phải giữ nguyên (return không đổi). Plane số / mẫu câu giữ 0.083.
    static let phoneLettersComma: CGFloat = 0.071

    /// Phím hẹp cạnh space hàng đáy plane CHỮ iPhone ô thường theo "Phím cạnh dấu cách"
    /// (thứ tự trái → phải): [","] (mặc định, bố cục cũ) / ["."] (cùng chỗ cùng cỡ) /
    /// [",", "."] (Cả hai — xem [phoneLettersSides]) / [] (Tắt — space ăn chỗ).
    static func phoneLettersPuncts(_ side: SpaceSideKey) -> [String] {
        let s = phoneLettersSides(side)
        return s.left + s.right
    }
    /// Phím hẹp TRÁI / PHẢI space ("Cả hai": "," trái + "." phải, mỗi phím rộng [phoneLettersComma]).
    static func phoneLettersSides(_ side: SpaceSideKey) -> (left: [String], right: [String]) {
        (side.left.map { [$0] } ?? [], side.right.map { [$0] } ?? [])
    }

    // MARK: iPad — hai kiểu bàn phím stock iPadOS 27 (đo simulator 27/09/2026)
    //  • full (Air/Pro 11", 13"): có tab + ⇪, icon/nhãn chức năng dạt góc dưới.
    //  • compact (iPad mini, cạnh ngắn màn hình < 800pt): KHÔNG tab/⇪, ⌫ cuối hàng 1,
    //    ⇧ hai đầu hàng 3, icon + nhãn (123/ABC/#+=) nằm GIỮA phím, chữ nhãn to.
    // Plane số/ký hiệu cùng khung phím với plane chữ của kiểu đó (stock y hệt), ký tự phụ
    // xám phía trên = vuốt xuống / giữ phím. Ô undo/redo của stock: bàn phím bên thứ ba
    // không chạm được undo manager của app → ô undo = ",", ô redo = "₫".
    enum PadStyle: Equatable { case full, compact }
    static func padStyle(screenShortSide s: CGFloat) -> PadStyle { s < 800 ? .compact : .full }

    /// ⌫ / ⇧ phải của kiểu compact = 1.23 phím chữ (stock mini: 79.5 / 66.5 bước phím).
    static let compactWideUnits: CGFloat = 1.23
    /// Khoảng thụt hàng 2 kiểu compact (khoảng trống TRƯỚC a/@/¥, chưa kể khe): stock mini
    /// a lệch q 26.5pt = khe 10 + 16.5 ≈ 0.29 phím chữ.
    static let compactIndentUnits: CGFloat = 0.29

    static func padLetterRows(_ s: PadStyle) -> [[Key]] {
        switch s {
        case .full: return padRows
        case .compact: return [
            letters("qwertyuiop") + [Key(id: "back", units: compactWideUnits)],
            [Key(id: "indent", units: compactIndentUnits)] + letters("asdfghjkl") + [Key(id: "return", units: nil)],
            [Key(id: "shiftL", units: 1)] + letters("zxcvbnm")
                + [Key(id: "!,", units: 1), Key(id: "?.", units: 1), Key(id: "shiftR", units: nil)],
        ]
        }
    }

    /// Plane số (.?123) iPad — thứ tự phím đúng stock. id = ký tự của phím (trừ phím chức
    /// năng: tab/back/return/more/more2/undo/indent; "!," "?." = phím 2 tầng).
    static func padNumberRows(_ s: PadStyle) -> [[Key]] {
        padSymbolic(s, row2: ["@", "#", "$", "&", "*", "(", ")", "'", "\""],
                    row3: ["%", "-", "+", "=", "/", ";", ":", "!,", "?."], slot: "undo")
    }
    /// Plane ký hiệu (#+=) iPad — đúng stock.
    static func padSymbolRows(_ s: PadStyle) -> [[Key]] {
        padSymbolic(s, row2: ["¥", "£", "€", "_", "^", "[", "]", "{", "}"],
                    // "!" "?" đã có ở phím "!," "?." plane số ⇒ chỗ đó cho "`" "•" (#195).
                    row3: ["§", "|", "~", "…", "\\", "<", ">", "`", "•"], slot: "redo")
    }
    private static func padSymbolic(_ s: PadStyle, row2: [String], row3: [String], slot: String) -> [[Key]] {
        let digits = letters("1234567890")
        let r2 = row2.map { Key(id: $0, units: 1) }, r3 = row3.map { Key(id: $0, units: 1) }
        switch s {
        case .full: return [
            [Key(id: "tab", units: 1.31)] + digits + [Key(id: "back", units: 1.31)],
            [Key(id: slot, units: 1.67)] + r2 + [Key(id: "return", units: nil)],
            [Key(id: "more", units: 2.2)] + r3 + [Key(id: "more2", units: nil)],
        ]
        case .compact: return [
            digits + [Key(id: "back", units: compactWideUnits)],
            [Key(id: "indent", units: compactIndentUnits)] + r2 + [Key(id: "return", units: nil)],
            [Key(id: "more", units: 1)] + r3 + [Key(id: "more2", units: nil)],
        ]
        }
    }
    /// Nội dung ô undo (plane số) / redo (plane ký hiệu) của stock.
    static func padSlotTitle(_ id: String) -> String? {
        switch id { case "undo": return ","; case "redo": return "₫"; default: return nil }
    }

    /// Ký tự phụ (xám, trên) của phím plane số iPad — stock iPadOS 27. Vuốt xuống / giữ → ra.
    static let padNumberHints: [String: String] = [
        "@": "¥", "#": "£", "$": "€", "&": "_", "*": "^", "(": "[", ")": "]", "'": "{", "\"": "}",
        "%": "§", "-": "|", "+": "~", "=": "…", "/": "\\", ";": "<", ":": ">",
    ]

    /// Hàng đáy iPad theo kiểu + plane. `letters`: [🌐][.?123][☺︎][space][.?123][⌨︎] (stock,
    /// full lẫn mini — "," nằm ở phím "!," hàng 3);
    /// plane số/ký hiệu full: [🌐][ABC][☺︎][space][ABC][⌨︎] (stock không có phẩy);
    /// compact số/ký hiệu: [🌐][ABC][☺︎][space][ô undo/redo][ABC][⌨︎].
    /// units = phần bề rộng hàng (compact: stock mini 59 / 93.5 trên 744).
    static func padBottomRow(_ s: PadStyle, letters: Bool) -> [Key] {
        switch (s, letters) {
        case (.full, true): return padBottom
        case (.full, false): return [
            Key(id: "globe", units: 0.068), Key(id: "plane", units: 0.068),
            Key(id: "emoji", units: 0.068), Key(id: "space", units: nil),
            Key(id: "plane2", units: 0.102), Key(id: "dismiss", units: 0.102),
        ]
        case (.compact, true): return [
            Key(id: "globe", units: 0.079), Key(id: "plane", units: 0.079),
            Key(id: "emoji", units: 0.079), Key(id: "space", units: nil),
            Key(id: "plane2", units: 0.126),
            Key(id: "dismiss", units: 0.126),
        ]
        case (.compact, false): return [
            Key(id: "globe", units: 0.079), Key(id: "plane", units: 0.079),
            Key(id: "emoji", units: 0.079), Key(id: "space", units: nil),
            Key(id: "slot", units: 0.079), Key(id: "plane2", units: 0.079),
            Key(id: "dismiss", units: 0.079),
        ]
        }
    }

    /// Vuốt XUỐNG trên phím iPad (ký tự phụ): đi xuống quá ngưỡng và dọc nhiều hơn ngang.
    static func isPadFlick(dx: CGFloat, dy: CGFloat, threshold: CGFloat) -> Bool {
        dy > threshold && dy > abs(dx)
    }

    static func units(_ id: String, in row: [Key]) -> CGFloat? {
        row.first { $0.id == id }?.units
    }

    private static func letters(_ s: String) -> [Key] {
        s.map { Key(id: String($0), units: 1) }
    }

    // MARK: kiểm tra (test dùng)

    static func flexCount(_ row: [Key]) -> Int { row.filter { $0.units == nil }.count }

    /// Bề rộng phím chữ q do hàng neo quyết định.
    static func padLetterWidth(rowWidth w: CGFloat, gap: CGFloat, margin: CGFloat) -> CGFloat {
        padLetterWidth(anchor: padRows[padAnchorRow], rowWidth: w, gap: gap, margin: margin)
    }
    static func padLetterWidth(anchor row: [Key], rowWidth w: CGFloat, gap: CGFloat, margin: CGFloat) -> CGFloat {
        let units = row.compactMap(\.units).reduce(0, +)
        return (w - 2 * margin - gap * CGFloat(row.count - 1)) / units
    }

    /// Bề rộng phím co giãn của hàng `i` (≤ 0 = tràn hàng).
    static func padFlexWidth(row i: Int, rowWidth w: CGFloat, gap: CGFloat, margin: CGFloat) -> CGFloat {
        padFlexWidth(padRows[i], rowWidth: w, gap: gap, margin: margin)
    }
    static func padFlexWidth(_ row: [Key], anchor: [Key]? = nil, rowWidth w: CGFloat,
                             gap: CGFloat, margin: CGFloat) -> CGFloat {
        let q = padLetterWidth(anchor: anchor ?? padRows[padAnchorRow], rowWidth: w, gap: gap, margin: margin)
        let fixed = row.compactMap(\.units).reduce(0, +) * q
        return w - 2 * margin - gap * CGFloat(row.count - 1) - fixed
    }
}

// MARK: Bàn phím tách đôi (Settings → Giao diện → "Bàn phím tách đôi", mặc định TẮT)
// Như split keyboard của Apple (đo stock iPhone Duo mở 06/10/2026, view 801): mỗi nửa
// ≈ 38% bề ngang, bước phím 57, khe giữa ~174. Hàng 2 nửa phải bắt đầu bằng G, hàng 3
// bằng V (Apple lặp lại G và V để ngón phải với tới). Chỉ khi đủ rộng (≥ 600pt: iPhone
// gập mở, iPhone ngang, iPad) — iPhone dọc không bao giờ tách.

/// Hình học THUẦN của bàn tách đôi (unit-test được).
enum SplitLayout {
    /// Khoá App Group (Bool, mặc định false).
    static let settingKey = "splitKeyboard"
    /// Bề ngang view tối thiểu để tách (iPhone dọc ≤ 440, Duo gập 466 ⇒ không bao giờ).
    static let minWidth: CGFloat = 600
    static func active(setting: Bool, width: CGFloat) -> Bool { setting && width >= minWidth }

    /// Mỗi nửa chiếm phần này của bề ngang (stock 303/801).
    static let halfFraction: CGFloat = 0.38
    /// Trần bước phím (iPad ngang rất rộng: phím không phình quá cỡ ngón tay).
    static let maxPitch: CGFloat = 62

    struct Metrics: Equatable {
        var pitch: CGFloat      // bước phím chữ (tâm → tâm)
        var keyWidth: CGFloat   // bề rộng phím chữ
        var half: CGFloat       // bề rộng MỖI nửa = 5.5 bước − khe (5 phím + nửa phím thụt)
        /// Khe giữa 2 nửa (vùng chết — không phím nào nhận chạm ở đây).
        func centerGap(width: CGFloat, margin: CGFloat) -> CGFloat { width - 2 * margin - 2 * half }
    }
    static func metrics(width: CGFloat, margin: CGFloat, gap: CGFloat) -> Metrics {
        let pitch = min(maxPitch, (width * halfFraction - margin + gap) / 5.5)
        return Metrics(pitch: pitch, keyWidth: pitch - gap, half: 5.5 * pitch - gap)
    }

    /// Phím chữ mỗi hàng (trái, phải) — G và V lặp ở nửa phải như Apple.
    static let letterRows: [(left: String, right: String)] = [
        ("qwert", "yuiop"), ("asdfg", "ghjkl"), ("zxcv", "vbnm"),
    ]
    /// Lề trong (đơn vị bước phím) của nửa trái / phải mỗi hàng chữ: hàng 1 nửa trái chừa nửa
    /// phím bên phải (thẳng cột T), nửa phải chừa bên trái (Y thụt sau G); hàng 2 ngược lại.
    static let letterIndents: [(left: (l: CGFloat, r: CGFloat), right: (l: CGFloat, r: CGFloat))] = [
        ((0, 0.5), (0.5, 0)), ((0.5, 0), (0, 0.5)), ((0, 0), (0, 0)),
    ]
    /// Chia hàng 10 phím (số / ký hiệu) thành 5 | 5.
    static func halves<T>(_ row: [T]) -> (left: [T], right: [T]) {
        let k = (row.count + 1) / 2
        return (Array(row[..<k]), Array(row[k...]))
    }
}

// MARK: Khung hệ thống cao hơn input view (Phil 05/10/2026, iPhone thật iOS 27, WhatsApp,
// theme đen): thỉnh thoảng một dải kính xám bo góc ~15–20pt lộ RA TRÊN nền đen của mình —
// container (superview/window) hệ thống cấp cho bàn phím cao hơn input view, view mình neo
// đáy. Sửa: xin cao thêm ĐÚNG phần hệ thống đã cấp (phím hấp thụ như khi host cấp dư) —
// không bao giờ xin hơn mức đã cấp, chờ một lượt layout xác nhận (bỏ khung tạm lúc xoay /
// animation hiện), và nếu container lại cao vượt mức đã xin TRƯỚC KHI phần xin thêm kịp có
// hiệu lực (dấu hiệu vòng lặp "xin thêm → cấp thêm → …") thì trả về 0 và khoá tới lần hiện sau.
//
// Tắt/mở màn hình khi bàn phím đang hiện (Facebook / Messenger / Telegram, 11/2026, ảnh nền):
// hệ thống dựng lại container một lần theo mức xin HIỆN TẠI (đã gồm phần xin thêm) + dải kính
// ⇒ trước đây bị coi là vòng lặp ngay lập tức: khoá, trả về 0 ⇒ dải xám lộ phía trên ảnh nền
// tới lần hiện sau. Giờ: phần xin thêm đã CÓ HIỆU LỰC (view = container ít nhất một lượt) mà
// container lại cao hơn ⇒ hệ thống cấp lại (không phải vòng lặp) ⇒ đo lại và lấp tiếp (vẫn
// xác nhận một lượt, vẫn ≤ maxExtra). Khung tạm lúc animation không bao giờ dẫn tới khoá.

/// Quyết định thuần (unit-test được) cho việc lấp dải container hệ thống phía trên view.
struct HostFill {
    enum Decision: Equatable {
        case none                 // không làm gì
        case wait                 // thấy khoảng hở — chờ lượt layout sau xác nhận
        case apply(CGFloat)       // đặt phần xin thêm (pt) = giá trị này
    }
    /// Trần phần xin thêm: dải quan sát ~15–20pt; khung khổng lồ lúc host settle / window cỡ
    /// màn hình vượt trần ⇒ bỏ qua (không bao giờ kéo bàn phím cao vô hạn).
    static let maxExtra: CGFloat = 48
    /// Sai số làm tròn pixel.
    static let tolerance: CGFloat = 1

    private(set) var extra: CGFloat = 0
    /// Đã thấy dấu hiệu vòng lặp — tắt tới reset().
    private(set) var locked = false
    private var pending: CGFloat?
    private var width: CGFloat = 0
    /// Phần xin thêm hiện tại đã có hiệu lực (thấy view = container ít nhất một lượt).
    private(set) var settled = false

    /// Lần hiện mới: về trạng thái gốc (không xin thêm).
    mutating func reset() { self = HostFill() }

    /// Khoảng từ đỉnh container tới đáy view (toạ độ container) nếu view NEO ĐÁY container;
    /// nil nếu không neo đáy (không phải dải phía trên) hoặc chưa có hình học.
    static func allocated(viewFrame: CGRect, container: CGRect) -> CGFloat? {
        guard viewFrame.height > 0, container.height > 0,
              abs(container.maxY - viewFrame.maxY) < tolerance else { return nil }
        return viewFrame.maxY - container.minY
    }

    /// - base: chiều cao bàn phím tự xin (KeyLayout.chrome total, CHƯA cộng extra).
    /// - viewHeight: chiều cao view thật hệ thống cấp (có thể > mức xin — phím hấp thụ).
    /// - allocated: đỉnh container → đáy view (`allocated(viewFrame:container:)`), nil = không biết.
    /// - animating: đang animation hiện/xoay ⇒ khung tạm, chỉ chờ.
    mutating func observe(base: CGFloat, viewHeight: CGFloat, allocated: CGFloat?,
                          width: CGFloat, animating: Bool) -> Decision {
        if width != self.width {
            // Xoay / Split View: hình học mới hoàn toàn — bỏ phần xin thêm cũ.
            let had = extra
            self.width = width; pending = nil; extra = 0; settled = false
            if had != 0 { return .apply(0) }
        }
        guard !locked, let allocated, base > 0, viewHeight > 0 else { pending = nil; return .none }
        let band = allocated - viewHeight
        guard band >= Self.tolerance else {                                 // không hở: giữ nguyên
            pending = nil
            if extra > 0 { settled = true }
            return .none
        }
        // Còn trong mức đã xin = hệ thống chưa kịp cấp lại view: chờ.
        if extra > 0, allocated - (base + extra) < Self.tolerance { pending = nil; return .none }
        if animating { pending = nil; return .wait }
        let target = (allocated - base).rounded()
        // Container cao HƠN cả mức đã xin trong khi phần xin thêm chưa từng có hiệu lực ⇒ nó
        // chạy theo mức xin (vòng lặp) — xác nhận một lượt rồi trả về như cũ, khoá.
        let loop = extra > 0 && !settled
        if !loop, !(target > 0 && target <= Self.maxExtra) { pending = nil; return .none }
        guard let p = pending, abs(p - allocated) < Self.tolerance else {
            pending = allocated
            return .wait
        }
        pending = nil
        if loop {
            locked = true; extra = 0
            return .apply(0)
        }
        // Lần đầu, hoặc hệ thống cấp lại container sau khi phần xin thêm đã có hiệu lực
        // (tắt/mở màn hình): xin đúng phần đã cấp.
        extra = target; settled = false
        return .apply(target)
    }
}

// MARK: Chờ chiều cao host ổn định trước khi hiện (iPhone iOS 26+, nền đục: theme / ảnh nền)
// HostFill xác nhận dải hở ở lượt layout SAU (~0,15 s) rồi mới xin thêm ⇒ trước đây bàn phím đã
// hiện rồi mới cao thêm (giật). Lần hiện mới: nội dung giữ alpha 0 tới khi lượt layout cho thấy
// không còn gì chờ (HostFill .none, view đã được cấp đủ phần xin thêm) — TRẦN cứng `cap` rồi hiện
// bất kể. Trường hợp thường (không có dải hở) hiện ngay ở lượt layout đầu, trước commit khung đầu
// ⇒ không trễ gì.

/// Quyết định thuần (unit-test được) cho việc giữ ẩn nội dung lúc chiều cao host còn đang ổn định.
struct HeightSettleGuard {
    /// Trần thời gian giữ ẩn — quá thì hiện bất kể (không bao giờ để bàn phím vô hình).
    static let cap: TimeInterval = 0.3

    private(set) var hidden = false
    private var since: TimeInterval = 0

    /// Lần hiện mới (willAppear): bắt đầu giữ ẩn.
    mutating func arm(now: TimeInterval) { hidden = true; since = now }

    /// Mỗi lượt layout: true ⇒ hiện NGAY (đã ổn định hoặc quá trần).
    /// - decision: kết quả HostFill.observe của lượt này.
    /// - base / extra: mức xin gốc + phần xin thêm hiện tại; viewHeight: chiều cao host đã cấp.
    /// - inWindow: view đã gắn vào cửa sổ (chưa gắn ⇒ hình học chưa đáng tin).
    mutating func shouldReveal(decision: HostFill.Decision, base: CGFloat, extra: CGFloat,
                               viewHeight: CGFloat, inWindow: Bool, now: TimeInterval) -> Bool {
        guard hidden else { return false }
        var settled = false
        if case .none = decision, inWindow, viewHeight > 0 {
            // Đã xin thêm mà host chưa cấp đủ ⇒ còn chờ; không xin thêm ⇒ mọi chiều cao host cấp đều
            // là chiều cao cuối (cấp thiếu: strip co, không đổi nữa).
            settled = extra <= 0 || viewHeight >= base + extra - HostFill.tolerance
        }
        if settled || expired(now: now) { hidden = false; return true }
        return false
    }

    /// Hẹn giờ trần / chạm vào bàn phím: true ⇒ hiện ngay (`force` bỏ qua trần).
    mutating func reveal(now: TimeInterval, force: Bool = false) -> Bool {
        guard hidden, force || expired(now: now) else { return false }
        hidden = false
        return true
    }

    private func expired(now: TimeInterval) -> Bool { now - since >= Self.cap - 0.001 }
}

// MARK: Host giữ khung CAO HƠN hẳn mức xin (#151, iOS 1.2.29 Telegram: hiện / đổi bàn phím bằng 🌐)
// Hệ thống chỉ đo lại chiều cao bàn phím extension khi cỡ "fitting" của view đổi (UIKit chuyển
// systemLayoutFittingSizeDidChange lên controller cha — kiểm trên simulator: đổi constant chiều cao
// ⇒ chuyển 1 lần; thêm constraint không đổi cỡ ⇒ 0). Khung tạm cao lúc host đang dựng mà KHÔNG có
// lượt đổi cỡ nào sau đó ⇒ kẹt tới lần hiện sau: phím hấp thụ +absorbMax rồi phần dư thành dải trống
// giữa thanh gợi ý và hàng phím (ảnh issue: ~190pt; có lần đáy bàn phím tràn khỏi màn hình).
// Gỡ: view cao hơn mức xin quá phần phím hấp thụ được, ở hai lượt layout liên tiếp không animation
// ⇒ báo cha đo lại (không đổi gì trên màn hình); vẫn kẹt ⇒ lượt sau đổi constant 1 pixel rồi trả về
// (UIKit tự chuyển cả hai lần). Tối đa `maxNudges` lần mỗi lần hiện — host cố ý cấp dư thì thôi.

/// Quyết định thuần (unit-test được): khi nào xin host đo lại chiều cao bàn phím.
struct HostOversize {
    enum Decision: Equatable {
        case none        // không làm gì
        case wait        // thấy dư — chờ lượt layout sau xác nhận (khung tạm / animation)
        case remeasure   // báo controller cha cỡ fitting đã đổi (không đổi constraint)
        case bump        // đổi constant chiều cao 1 pixel rồi trả về (đổi cỡ thật ⇒ UIKit tự báo)
    }
    /// Dư quá mức này mới là lỗi: host iOS 26 thường cấp dư ~25pt (phím hấp thụ, không dải trống).
    /// = KeyRowLayout.absorbMax (test giữ hai số bằng nhau; file này không phụ thuộc UIKit).
    static let threshold: CGFloat = 60
    static let maxNudges = 2

    private(set) var nudges = 0
    private var pending: CGFloat?

    /// Lần hiện mới.
    mutating func reset() { self = HostOversize() }

    /// - requested: constant chiều cao đang xin (base + HostFill extra).
    /// - viewHeight: chiều cao view gốc hệ thống đang cấp.
    mutating func observe(requested: CGFloat, viewHeight: CGFloat, inWindow: Bool, animating: Bool) -> Decision {
        guard inWindow, requested > 0, viewHeight - requested > Self.threshold else { pending = nil; return .none }
        guard nudges < Self.maxNudges else { return .none }
        if animating { pending = nil; return .wait }
        guard let p = pending, abs(p - viewHeight) < HostFill.tolerance else {
            pending = viewHeight
            return .wait
        }
        pending = nil
        nudges += 1
        return nudges == 1 ? .remeasure : .bump
    }
}

/// `needsInputModeSwitchKey` thật của lần hiện trước (chỉ đáng tin ở viewDidAppear): biến tĩnh
/// của tiến trình + một Bool trong defaults riêng của extension (tiến trình lạnh vẫn đoán đúng).
/// iPad trước đây dựng hàng đáy KHÔNG có 🌐 rồi didAppear dựng lại cả plane (hàng đáy đổi sau khi
/// trượt lên, ảnh lưới phím không bao giờ khớp).
enum GlobeMemory {
    static let key = "lastNeedsInputModeSwitchKey"
    nonisolated(unsafe) private static var cached: Bool??

    /// Giá trị nhớ; nil = chưa từng thấy giá trị thật.
    static func remembered(_ d: UserDefaults = .standard) -> Bool? {
        guard enabled else { return nil }
        if let c = cached { return c }
        let v = d.object(forKey: key) as? Bool
        cached = .some(v)
        return v
    }
    /// Ghi giá trị thật (didAppear) — chỉ chạm defaults khi đổi.
    static func record(_ on: Bool, _ d: UserDefaults = .standard) {
        guard enabled, remembered(d) != on else { return }
        cached = .some(on)
        d.set(on, forKey: key)
    }
    private static var enabled: Bool {
        #if DEBUG
        if let e = debugEnabled { return e }
        // Trong XCTest mặc định TẮT: giá trị một test ghi không lẫn sang đoán của test khác.
        if ProcessInfo.processInfo.environment["XCTestConfigurationFilePath"] != nil { return false }
        #endif
        return true
    }
    #if DEBUG
    /// Test: ép bật/tắt (nil = mặc định).
    nonisolated(unsafe) static var debugEnabled: Bool?
    /// Test: quên giá trị trong tiến trình (lần đọc kế đọc lại defaults).
    static func debugReset() { cached = nil }
    #endif
}
