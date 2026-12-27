// TouchGeometry — điểm chọn phím từ điểm chạm (pure, test được, 25/09/2026).
import CoreGraphics

enum TouchGeometry {
    /// Tâm vùng da chạm nằm THẤP hơn điểm mắt nhắm → gõ nhanh hay trượt xuống hàng
    /// dưới (h→b, i→j — screenshot 25/09/2026). Như stock, dời điểm chọn phím lên.
    static let yOffset: CGFloat = 4
    static func keySelectionPoint(_ p: CGPoint) -> CGPoint {
        CGPoint(x: p.x, y: p.y - yOffset)
    }
    /// Như trên nhưng không đẩy điểm lên QUÁ đỉnh vùng phím `top`: chạm sát mép trên hàng
    /// đầu (khe trên q…p) trước đây bị dời ra ngoài vùng phím → router bỏ → mất phím.
    static func keySelectionPoint(_ p: CGPoint, top: CGFloat) -> CGPoint {
        CGPoint(x: p.x, y: max(p.y - yOffset, min(p.y, top)))
    }
}

/// Ưu tiên phím ở MÉP CHUNG (pure, Phil 06/10/2026 — song sinh Android HitBias.kt, sửa
/// cả hai). Hình phím KHÔNG đổi; chỉ đường chia vùng chạm giữa space và "," / "." kề dời
/// vào phía phím dấu câu một dải = `band` × bề rộng phím dấu câu — như stock iOS (hàng đáy
/// [123][😊][space][,][↵] hay chạm nhầm ","). Gõ cuộn (chạm ngay sau một chữ) ⇒ dải rộng
/// hơn. Dải luôn < 0.5 ⇒ TÂM "," vẫn là của nó.
/// 04/11/2026 (#145): dải chỉ áp NGOÀI khung nhìn thấy của phím dấu (khe / vùng nở) — trong
/// khung luôn là phím dấu (`spaceClaims`).
///
/// ĐÃ BỎ (10/10/2026, bug tester 1.2.6/1.2.7 "bấm ⌫ hay thành chữ m hoặc l"): nhánh "phím
/// chữ thắng mép ⇧ / ⌫" — m lấn 20 % (gõ nhanh 35 %) mép trái ⌫, l lấn 20–35 % ĐỈNH ⌫ và
/// trọn khe giữa hai hàng. Phím chức năng giờ có vùng chạm ổn định (SpecialKeyGutter).
enum KeyHitBias {
    /// Phần "," / "." thuộc về space (tỉ lệ bề rộng phím dấu câu).
    static let spaceBand: CGFloat = 0.30
    /// … khi "," chạm trong `spaceRollWindow` sau một chữ (đang gõ dở từ ⇒ hay là space).
    static let spaceBandRolling: CGFloat = 0.40
    static let spaceRollWindow: TimeInterval = 0.15
    /// Hai phím coi là KỀ khi khe giữa chúng ≤ chừng này (pt/dp).
    static let maxGap: CGFloat = 16

    /// `sinceLetter` = giây từ lần chạm chữ gần nhất (nil = chưa có).
    static func spaceBand(sinceLetter: TimeInterval?) -> CGFloat {
        if let t = sinceLetter, t >= 0, t < spaceRollWindow { return spaceBandRolling }
        return spaceBand
    }

    /// `p` (đang thuộc phím thua `loser`, hoặc nằm trong khe) có rơi vào dải của phím thắng
    /// `winner` kề bên CÙNG HÀNG không — dải tính từ mép `loser` phía `winner`. Không kề ⇒ false.
    static func intrudes(_ p: CGPoint, loser l: CGRect, winner w: CGRect, band: CGFloat,
                         maxGap: CGFloat = maxGap) -> Bool {
        let vOverlap = min(l.maxY, w.maxY) - max(l.minY, w.minY)
        guard vOverlap > 0.5 * min(l.height, w.height) else { return false }
        if w.maxX <= l.minX + 0.5 {                            // winner bên trái
            guard l.minX - w.maxX <= maxGap else { return false }
            return p.x >= w.maxX && p.x < l.minX + band * l.width
        }
        if w.minX >= l.maxX - 0.5 {                            // winner bên phải
            guard w.minX - l.maxX <= maxGap else { return false }
            return p.x <= w.minX && p.x > l.maxX - band * l.width
        }
        return false
    }

    /// Space có được lấy điểm `p` đang trúng phím dấu câu `punct` không (Phil 04/11/2026, #145
    /// "bấm , toàn trượt sang space"): KHÔNG BAO GIỜ trong khung nhìn thấy của phím dấu — chạm
    /// trong "," luôn ra ",", kể cả sát mép space, kể cả gõ cuộn. Dải chỉ còn ở khe giữa hai
    /// phím và phần nở ngoài khung (trên / dưới).
    static func spaceClaims(_ p: CGPoint, punct: CGRect, space: CGRect, band: CGFloat) -> Bool {
        !insidePunct(p, punct: punct) && intrudes(p, loser: punct, winner: space, band: band)
    }

    /// `p` nằm trong khung nhìn thấy của phím dấu câu (mép phải / dưới tính vào, như ngón chạm
    /// đúng nét viền) — vùng nở của space không được lấn vào đây.
    static func insidePunct(_ p: CGPoint, punct r: CGRect) -> Bool {
        p.x >= r.minX && p.x <= r.maxX && p.y >= r.minY && p.y <= r.maxY
    }
}

/// Phím chức năng (⇧, ⌫, return, space…) ở plane chữ có vùng chạm ỔN ĐỊNH (pure, 10/10/2026 —
/// song sinh Android KeyLayout.gutterOwner). Bug tester 1.2.6/1.2.7: "bấm ⌫ hay thành m / l".
/// Quy tắc (như stock iOS):
///  • chạm trong hình phím chức năng ⇒ chính nó, KHÔNG phím chữ nào lấn (không dải ưu tiên,
///    không gõ cuộn, không mô hình ngôn ngữ — TouchTarget chỉ chọn giữa các phím chữ);
///  • khe CÙNG HÀNG cạnh phím chức năng (khe m↔⌫ rộng 12, z↔⇧, mép màn hình) thuộc phím
///    chức năng, trừ `letterReach` (= nửa khe 6pt giữa hai phím chữ) sát mép phím chữ;
///  • khe giữa hai hàng (l trên ⌫): phím chức năng giữ `rowReach` (5.5pt ≈ nửa khe 10, như
///    vùng nở UIButton trước 1.2.6) — tính ở đây vì bàn tách đôi vùng nở bị stack nửa hàng
///    cắt mất (hit-test UIKit không xuống tới nút) ⇒ l ăn trọn khe trên ⌫;
///  • RIÊNG phím ⇧ (#234, 27/12/2026): khe TRÊN nó thuộc phím chữ hàng trên (`letterAboveOwns`) — ⇧ chỉ
///    nhận từ mép trên nhìn thấy của nó trở xuống. ⌫ giữ nguyên `rowReach`.
enum SpecialKeyGutter {
    /// Phím chữ giữ chừng này ngoài mép nó trong khe cùng hàng (nửa khe chữ↔chữ).
    static let letterReach: CGFloat = 3
    /// Khe xa hơn chừng này (pt) tính từ phím chức năng ⇒ không thuộc nó.
    static let maxGap: CGFloat = 16
    /// Phần khe trên / dưới (giữa hai hàng) thuộc phím chức năng, trong khoảng x của nó.
    static let rowReach: CGFloat = 5.5

    /// Chỉ số phím chức năng trong `specials` sở hữu `p` (nil = không phím nào — để router
    /// gần-nhất quyết). `letters`: hình phím chữ (cùng hệ toạ độ). `p` = điểm chạm THÔ.
    static func owner(_ p: CGPoint, specials: [CGRect], letters: [CGRect]) -> Int? {
        if letters.contains(where: { $0.contains(p) }) { return nil }      // lõi phím chữ
        var best: (Int, CGFloat)?
        for (i, s) in specials.enumerated() {
            let d: CGFloat
            if s.contains(p) {
                d = 0
            } else if p.x >= s.minX, p.x <= s.maxX {                       // khe trên / dưới
                d = max(s.minY - p.y, p.y - s.maxY)
                guard d <= rowReach else { continue }
            } else {
                guard p.y >= s.minY, p.y <= s.maxY else { continue }      // khe cùng hàng
                d = max(s.minX - p.x, p.x - s.maxX)
                guard d > 0, d <= maxGap else { continue }
                // Sát mép một phím chữ cùng hàng (≤ letterReach) ⇒ phần của phím chữ.
                if letters.contains(where: {
                    p.y >= $0.minY && p.y <= $0.maxY && $0.insetBy(dx: -letterReach, dy: 0).contains(p)
                }) { return nil }
            }
            if best == nil || d < best!.1 { best = (i, d) }
        }
        return best?.0
    }

    /// Tầm với của router chữ (pt): phím chữ gần nhất nhận điểm chạm cách nó tới chừng này.
    static let letterReachAbove: CGFloat = 21

    /// Khe TRÊN phím ⇧ thuộc phím chữ ở hàng phía trên (#234 "chạm thấp phím a lại ra ⇧" — ngón cái trái che
    /// phím a, điểm chạm rơi xuống khe; song sinh Android KeyLayout.letterAboveOwns, sửa cả hai).
    /// true ⇔ điểm THÔ `p` nằm TRÊN mép trên nhìn thấy của `shift` và có phím chữ thuộc hàng phía trên (đáy ≤
    /// mép trên ⇧) trong tầm router chữ (`letterReachAbove`) ⇒ ⇧ không nhận điểm này, router chữ chọn phím.
    /// Từ mép trên của ⇧ trở xuống luôn là ⇧. Không có phím chữ nào trong tầm (bàn phím ngang / iPad: mép
    /// trái cách a quá 21pt; ⇧ phải của iPad nằm dưới return) ⇒ false: như cũ. ⌫ KHÔNG áp luật này (bug
    /// 10/10/2026 "bấm ⌫ hay thành m / l").
    static func letterAboveOwns(_ p: CGPoint, shift s: CGRect, letters: [CGRect]) -> Bool {
        guard p.y < s.minY else { return false }
        let lim = letterReachAbove * letterReachAbove
        for l in letters where l.maxY <= s.minY + 0.5 {
            let dx = max(l.minX - p.x, 0, p.x - l.maxX), dy = max(l.minY - p.y, 0, p.y - l.maxY)
            if dx * dx + dy * dy <= lim { return true }
        }
        return false
    }
}

/// Bấm CÓ CHỦ ĐÍCH — THUẦN (26/12/2026; song sinh Android keyboard/PressGuard.kt — CÙNG luật, cùng hằng số,
/// sửa cả hai). Hai đích hay bị chạm nhầm lúc gõ: nút 📋 trên thanh gợi ý (nằm ngay trên o / p, một chạm là
/// bảng clipboard phủ lên phím) và phím ⇧. Pinned by PressGuardTests.
///
/// Nút 📋 (đang đóng) chỉ mở khi đủ cả bốn:
///  1. KHÔNG đang gõ: không phím nào còn đè, và phím gần nhất chạm / nhấc đã quá `typingWindow`. Cú bấm bắt đầu
///     trong cửa sổ đó bị bỏ luôn (nhấc muộn cũng không tính); có phím chạm xuống GIỮA lúc bấm cũng bỏ.
///  2. Chạm gọn: bắt đầu và nhấc trong vùng nút, trôi không quá `maxSlide` (trượt từ nút xuống hàng phím, hay
///     từ phím lên nút, đều không mở).
///  3. Vùng nút không chạy tới mép dưới thanh: chỉ tới đáy icon + `keySideMargin` (`clipboardBottom`).
///  4. Không phải chạm phớt (`isGraze`).
/// Bảng đang MỞ (nút là nút đóng, dưới bảng không có phím chữ): cả ô, không luật nào ở trên — chạm thường là đóng.
///
/// Phím ⇧: CHỈ lọc chạm phớt (người gõ nhanh bấm ⇧ giữa chừng nên không có cửa sổ "đang gõ"). ⇧ vẫn bật ngay
/// khi ngón đè đủ `grazeDuration`, khi phím khác chạm xuống lúc ⇧ còn đè, hoặc lúc nhấc nếu không phải chạm
/// phớt (`Gate`).
///
/// Trợ năng / chạm không phải ngón tay (`Source.assistive`) không bao giờ bị lọc.
enum PressGuard {
    /// Cửa sổ "đang gõ" (giây). Khoảng cách giữa hai phím khi gõ thường 100–350 ms; rời hàng phím, nhắm một
    /// icon nhỏ trên thanh rồi bấm mất lâu hơn thế. 500 ms = trên khoảng gõ dài nhất thường gặp một quãng, mà
    /// chờ nửa giây sau phím cuối thì người bấm thật không thấy trễ. Giá trị khởi đầu — chỉnh theo log Debug mode.
    static let typingWindow: TimeInterval = 0.5
    /// Chạm gọn: ngón trôi quá ngần này (pt / dp) từ điểm chạm xuống ⇒ không phải bấm nút.
    static let maxSlide: CGFloat = 10
    /// Vùng nút 📋 dừng ở đáy icon + ngần này (pt / dp) về phía hàng phím.
    static let keySideMargin: CGFloat = 2
    /// Chạm phớt: ngắn hơn ngần này (giây). Màn hình quét 60 Hz ⇒ thời lượng đo được nhảy bậc ~16,7 ms; dưới
    /// 40 ms = ngón chỉ có mặt 1–2 lượt quét (quệt ngang), trong khi một cú bấm có chủ đích thường 50–150 ms.
    /// Cũng là độ trễ tối đa trước khi ⇧ bật lúc đè. Giá trị khởi đầu — chỉnh theo log Debug mode.
    static let grazeDuration: TimeInterval = 0.04
    /// "Nhẹ": vùng tiếp xúc nhỏ hơn ngần này × vùng tiếp xúc quen của chính người dùng (`Contact.mean`).
    static let lightRatio = 0.7
    /// Cần ít nhất ngần này phím đã gõ mới tin được `Contact.mean`.
    static let baselineMinSamples = 8
    private static let baselineWindow = 16

    enum Source { case finger, assistive }

    /// Kết quả + luật đã bỏ cú bấm (`log` ghi vào log Debug mode).
    enum Verdict: String {
        case accepted = "accepted"
        /// Ngoài vùng nút (kể cả dải mép dưới sát hàng phím, nhấc ngoài nút).
        case outside = "ignored:outside"
        /// Còn phím đang đè.
        case keyDown = "ignored:key-down"
        /// Trong cửa sổ đang gõ, hoặc có phím chạm xuống giữa lúc bấm.
        case typing = "ignored:typing"
        /// Ngón trôi quá `maxSlide`.
        case slid = "ignored:slid"
        /// Chạm phớt: rất ngắn và nhẹ (hoặc rất ngắn khi máy không báo vùng tiếp xúc dùng được).
        case graze = "ignored:graze"
        var log: String { rawValue }
        var accepted: Bool { self == .accepted }
    }

    /// Vùng tiếp xúc QUEN của người dùng: trung bình trượt các lần chạm phím gần đây (đơn vị của máy — iOS
    /// `majorRadius`, Android `touchMajor` / `size`; chỉ so TỈ LỆ nên không cần đổi đơn vị). Đường phím: mỗi
    /// phím một lần `add` (vài phép tính số thực, không cấp phát).
    ///
    /// `usable` = đã đủ mẫu VÀ máy thật sự đo (có máy báo một hằng số cho mọi chạm ⇒ min = max ⇒ không dùng
    /// được, lúc đó `isLight` trả nil và chỉ còn xét thời lượng).
    struct Contact {
        private(set) var count = 0
        private(set) var mean = 0.0
        private var lo = 0.0
        private var hi = 0.0

        mutating func add(_ size: Double) {
            guard size > 0 else { return }
            if count == 0 { mean = size; lo = size; hi = size }
            else {
                if size < lo { lo = size }
                if size > hi { hi = size }
                mean += (size - mean) / Double(min(count + 1, PressGuard.baselineWindow))
            }
            if count < Int.max { count += 1 }
        }

        var usable: Bool { count >= PressGuard.baselineMinSamples && hi > lo }

        /// `size` nhẹ so với thói quen? nil = không có số đo dùng được (máy không báo, chưa đủ mẫu).
        func isLight(_ size: Double) -> Bool? {
            guard usable, size > 0 else { return nil }
            return size < PressGuard.lightRatio * mean
        }
    }

    /// Chạm phớt: rất ngắn VÀ nhẹ. Rất ngắn mà vùng tiếp xúc bình thường ⇒ KHÔNG lọc: ngón đã áp trọn xuống mặt
    /// kính trong ngần ấy thời gian là một cú gõ mạnh, nhanh — bỏ nó là nuốt phím của người gõ nhanh (ở ⇧ là sai
    /// hoa / thường), còn cú quệt thì hầu như không bao giờ có vùng tiếp xúc đầy. Không có số đo dùng được ⇒ chỉ
    /// xét thời lượng. Thời lượng 0 (down và up cùng một mốc giờ) = chạm do máy bơm vào (công cụ tự động), ngón
    /// tay thật luôn kéo dài ít nhất một lượt quét ⇒ không lọc.
    static func isGraze(duration: TimeInterval, size: Double, baseline: Contact) -> Bool {
        guard duration > 0, duration < grazeDuration else { return false }
        return baseline.isLight(size) ?? true
    }

    /// Phím ⇧ nhấc sau `duration`: nhận hay bỏ (chỉ luật chạm phớt).
    static func shift(duration: TimeInterval, size: Double, baseline: Contact, source: Source = .finger) -> Verdict {
        source == .finger && isGraze(duration: duration, size: size, baseline: baseline) ? .graze : .accepted
    }

    /// Mép dưới vùng nút 📋 khi bảng đóng: đáy icon + `keySideMargin`, không quá mép dưới ô.
    static func clipboardBottom(zoneBottom: CGFloat, iconCenterY: CGFloat, iconHalfHeight: CGFloat) -> CGFloat {
        min(zoneBottom, iconCenterY + iconHalfHeight + keySideMargin)
    }

    /// `p` thuộc nút 📋? Ô `zone`; bảng đóng ⇒ chỉ tới `bottom`.
    static func clipboardContains(_ p: CGPoint, zone: CGRect, bottom: CGFloat, panelOpen: Bool) -> Bool {
        p.x >= zone.minX && p.x < zone.maxX && p.y >= zone.minY && p.y < (panelOpen ? zone.maxY : bottom)
    }

    /// Nút trên thanh gợi ý (☰, 😊 / Dịch, ⌄, nhân vật; Android thêm 🎤, con trỏ — và 📋 với vùng chạm thu lại):
    /// ngón chạm xuống lúc `now`, cú bấm có được bắt đầu không. `inside` = điểm chạm thuộc nút; `exit` = nút đang
    /// là LỐI RA của thứ đang mở (đóng bảng mẫu câu / clipboard / sửa văn bản) ⇒ không lọc — đóng phải luôn dễ.
    /// `lastKey` = lần gần nhất một phím chạm / nhấc (nil = chưa gõ), `keyDown` = còn phím đang đè. Quyết ở lúc
    /// CHẠM XUỐNG ⇒ áp cho cả chạm lẫn giữ lâu trên nút.
    static func stripDown(inside: Bool, now: TimeInterval, exit: Bool, lastKey: TimeInterval?, keyDown: Bool,
                          source: Source = .finger) -> Verdict {
        guard inside else { return .outside }
        if exit || source == .assistive { return .accepted }
        if keyDown { return .keyDown }
        if let k = lastKey, now - k < typingWindow { return .typing }
        return .accepted
    }

    /// Ngón (đã được `stripDown` nhận lúc `downAt`) nhấc lúc `now`; `inside` = điểm nhấc còn thuộc nút. `travel` =
    /// quãng xa nhất ngón đã rời điểm chạm xuống, `size` = vùng tiếp xúc lớn nhất của cú bấm.
    static func stripUp(downAt: TimeInterval, inside: Bool, now: TimeInterval, travel: CGFloat, size: Double,
                        exit: Bool, lastKey: TimeInterval?, baseline: Contact, source: Source = .finger) -> Verdict {
        guard inside else { return .outside }
        if exit || source == .assistive { return .accepted }
        if travel > maxSlide { return .slid }
        if let k = lastKey, k >= downAt { return .typing }
        if isGraze(duration: now - downAt, size: size, baseline: baseline) { return .graze }
        return .accepted
    }

    /// Giữ lâu trên nút sắp kích hoạt (cú bấm đã qua `stripDown` lúc `downAt`): có phím chạm xuống / nhấc từ lúc
    /// đó ⇒ bỏ. Chạm phớt không liên quan (đã giữ lâu); quãng trôi do bộ nhận giữ lâu của từng nền tảng lo.
    static func stripHold(downAt: TimeInterval, exit: Bool, lastKey: TimeInterval?, source: Source = .finger) -> Verdict {
        if exit || source == .assistive { return .accepted }
        if let k = lastKey, k >= downAt { return .typing }
        return .accepted
    }

    /// Nút 📋: ngón chạm xuống `p` lúc `now` — `stripDown` với vùng chạm `clipboardContains` (bảng mở = lối ra).
    static func clipboardDown(at p: CGPoint, now: TimeInterval, zone: CGRect, bottom: CGFloat, panelOpen: Bool,
                              lastKey: TimeInterval?, keyDown: Bool, source: Source = .finger) -> Verdict {
        let open = panelOpen || source == .assistive
        return stripDown(inside: clipboardContains(p, zone: zone, bottom: bottom, panelOpen: open), now: now,
                         exit: panelOpen, lastKey: lastKey, keyDown: keyDown, source: source)
    }

    /// Nút 📋: ngón (đã được `clipboardDown` nhận lúc `downAt`) nhấc ở `p` lúc `now` — `stripUp`.
    static func clipboardUp(downAt: TimeInterval, at p: CGPoint, now: TimeInterval, travel: CGFloat, size: Double,
                            zone: CGRect, bottom: CGFloat, panelOpen: Bool, lastKey: TimeInterval?,
                            baseline: Contact, source: Source = .finger) -> Verdict {
        let open = panelOpen || source == .assistive
        return stripUp(downAt: downAt, inside: clipboardContains(p, zone: zone, bottom: bottom, panelOpen: open),
                       now: now, travel: travel, size: size, exit: panelOpen, lastKey: lastKey, baseline: baseline,
                       source: source)
    }

    /// Một dòng log Debug mode cho một cú bấm trên một đích được lọc (`target`: clip, shift, menu, emoji, translate,
    /// mic, edit, dismiss, buddy) — KHÔNG có chữ đã gõ, không tên phím nào khác.
    static func logLine(target: String, duration: TimeInterval?, size: Double, baseline: Contact,
                        sinceKey: TimeInterval?, verdict: Verdict) -> String {
        func num(_ v: Double) -> String { v > 0 ? String((v * 100).rounded() / 100) : "-" }
        func ms(_ t: TimeInterval) -> String { String(Int((max(t, 0) * 1000).rounded())) + "ms" }
        return "press \(target) dur=\(duration.map(ms) ?? "-") size=\(num(size))"
            + " base=\(baseline.usable ? num(baseline.mean) : "-")"
            + " since=\(sinceKey.map(ms) ?? "-") \(verdict.log)"
    }

    /// Cú bấm ⇧ đang CHỜ (chưa bật): ⇧ đổi trạng thái ngay lúc chạm sẽ không kịp biết đó là chạm phớt, nên
    /// trạng thái shift, âm, rung, sáng phím đều hoãn tới khi `activate` — muộn nhất `grazeDuration` sau khi chạm.
    ///
    ///  - `begin` lúc ngón chạm ⇧; view hẹn giờ `grazeDuration` rồi gọi `activate`.
    ///  - Phím khác chạm xuống lúc còn chờ ⇒ view gọi `activate` TRƯỚC phím đó (lăn ⇧ + chữ nhanh vẫn ra chữ hoa).
    ///  - Nhấc lúc còn chờ ⇒ `release`: accepted ⇒ view bật ⇧ rồi nhả như một chạm thường; graze ⇒ bỏ, không gì đổi.
    /// Giờ đưa vào ShiftHold luôn là `downAt` (giờ chạm THẬT) ⇒ chạm đôi Caps Lock / lăn ngón tính như cũ.
    struct Gate {
        private(set) var pending = false
        private(set) var downAt: TimeInterval = 0
        private(set) var size = 0.0

        mutating func begin(at now: TimeInterval, size: Double) { pending = true; downAt = now; self.size = size }
        /// Vùng tiếp xúc lớn dần trong lúc đè: giữ số lớn nhất.
        mutating func grow(_ size: Double) { if size > self.size { self.size = size } }
        /// Đè đủ lâu / phím khác chạm xuống: true đúng MỘT lần nếu đang chờ ⇒ view bật ⇧.
        mutating func activate() -> Bool {
            guard pending else { return false }
            pending = false
            return true
        }
        /// Nhấc lúc còn chờ.
        mutating func release(at now: TimeInterval, baseline: Contact, source: Source = .finger) -> Verdict {
            pending = false
            return PressGuard.shift(duration: now - downAt, size: size, baseline: baseline, source: source)
        }
        mutating func cancel() { pending = false }
    }
}

import UIKit

extension UIScrollView {
    /// iOS 26+ tự vẽ "scroll edge effect" (dải mờ + vạch cứng) ở mép view cuộn nằm
    /// dưới một "bar" — trong bàn phím nó coi thanh gợi ý là bar và phủ dải ~30pt lên
    /// hàng emoji / mẫu câu đầu (Telegram, 25/09/2026). Bàn phím không cần hiệu ứng này.
    func disableKeyboardEdgeEffects() {
        if #available(iOS 26.0, *) {
            topEdgeEffect.isHidden = true
            bottomEdgeEffect.isHidden = true
            leftEdgeEffect.isHidden = true
            rightEdgeEffect.isHidden = true
        }
    }
}
