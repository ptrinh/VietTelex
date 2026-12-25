// TouchTarget.swift — CHỌN PHÍM THEO NGỮ CẢNH lúc chạm (thử nghiệm, kiểu iOS "dynamic
// touch targets"). Song sinh android/keyboard/src/main/kotlin/com/viettelex/keyboard/
// TouchTarget.kt — sửa ở đây thì sửa y hệt bên kia (tham số chọn bằng mô phỏng gõ chạm
// TouchSimTests bên Android: câu Tatoeba giữ lại, người gõ Gaussian 2D + lệch hệ thống).
//
// Router cũ chọn phím GẦN NHẤT. Ở đây, khi điểm chạm rơi vào VÙNG BIÊN giữa 2 phím, chọn
// argmax P(điểm | phím) · P(phím | các phím Telex đã gõ trong từ) — P ngữ cảnh lấy từ trie
// chuỗi phím Telex dựng từ vnlexicon + enlexicon + seed chat (tần suất). Chống cướp phím:
//  - điểm trong LÕI phím gần nhất ⇒ luôn phím đó (tâm phím luôn thắng);
//  - chỉ xét phím kề mà điểm chạm nằm sát (≤ reach · bề rộng phím);
//  - chỉ đổi khi log-điểm hơn ≥ margin; chuỗi đang gõ ngoài trie ⇒ không đổi.
// Chữ đã chèn KHÔNG bao giờ bị thay: quyết định đúng một lần lúc touchDown.
import Foundation
import CoreGraphics

/// Chuỗi phím Telex cho một âm tiết tiếng Việt (để dựng trie ngữ cảnh).
enum TelexSpell {
    /// Các cách gõ phổ biến kèm tỉ trọng (tổng 1): dấu thanh ở cuối (0.6) hoặc ngay sau
    /// nguyên âm trước phụ âm cuối (0.4); "ươ" gõ "uwow" hoặc "uow". nil nếu ký tự lạ.
    static func variants(_ syllable: String) -> [(keys: String, share: Float)]? {
        var chars: [String] = []
        var tone: Character?
        for u in syllable.lowercased().decomposedStringWithCanonicalMapping.unicodeScalars {
            switch u.value {
            case 0x302:
                guard let k = chars.last else { return nil }
                chars[chars.count - 1] = k + k
            case 0x306, 0x31B:
                guard let k = chars.last else { return nil }
                chars[chars.count - 1] = k + "w"
            case 0x301: tone = "s"
            case 0x300: tone = "f"
            case 0x309: tone = "r"
            case 0x303: tone = "x"
            case 0x323: tone = "j"
            case 0x111: chars.append("dd")
            case 0x61...0x7A: chars.append(String(Character(u)))
            default: return nil
            }
        }
        if chars.isEmpty { return nil }
        var lastVowel = -1
        for (i, c) in chars.enumerated() where "aeiouy".contains(c.first!) { lastVowel = i }
        var cores: [[String]] = [chars]
        if chars.count >= 2 {
            for i in 0..<(chars.count - 1) where chars[i] == "uw" && chars[i + 1] == "ow" {
                var c = chars; c[i] = "u"; cores.append(c)
            }
        }
        var out: [(keys: String, share: Float)] = []
        let share = 1 / Float(cores.count)
        for c in cores {
            let all = c.joined()
            guard let t = tone else { out.append((all, share)); continue }
            let hasCoda = lastVowel >= 0 && lastVowel < c.count - 1
            if !hasCoda { out.append((all + String(t), share)); continue }
            out.append((all + String(t), share * 0.6))
            let head = c[0...lastVowel].joined(), coda = c[(lastVowel + 1)...].joined()
            out.append((head + String(t) + coda, share * 0.4))
        }
        return out
    }
}

/// Trie chuỗi phím a–z, mỗi nút mang tổng trọng số các chuỗi đi qua. Hai cách chứa, CÙNG kết
/// quả (như Kotlin): mảng CSR trên heap (`Builder` — test / dựng dự phòng) và blob keyprior.bin
/// mmap (`mapped` — bàn phím: 0 heap, trang sạch; xem `KeyPriorBlob`).
final class KeyTrie {
    private let edgeStart: [Int32]   // [node] → dải cạnh; count = nodes + 1
    private let edgeKey: [UInt8]     // 0…25, tăng dần trong dải
    private let edgeTo: [Int32]
    private let weights: [Float]
    /// Blob mmap (nil = mảng heap). Nút đánh số BFS ⇒ con của cạnh e là nút e + 1 (không lưu edgeTo).
    private let blob: Mapped?

    private struct Mapped {
        let data: NSData             // giữ vùng map sống; `p` trỏ vào nó (NSData bất biến ⇒ con trỏ cố định)
        let p: UnsafeRawPointer
        let nodes: Int, startOff: Int, weightOff: Int, keyOff: Int
        @inline(__always) func u32(_ off: Int) -> Int {
            Int(UInt32(littleEndian: p.loadUnaligned(fromByteOffset: off, as: UInt32.self)))
        }
    }

    var nodeCount: Int { blob?.nodes ?? weights.count }
    /// Test: trie đọc tại chỗ từ blob mmap.
    var isMapped: Bool { blob != nil }

    private init(edgeStart: [Int32], edgeKey: [UInt8], edgeTo: [Int32], weights: [Float]) {
        self.edgeStart = edgeStart; self.edgeKey = edgeKey; self.edgeTo = edgeTo; self.weights = weights
        blob = nil
    }

    private init(_ m: Mapped) {
        edgeStart = []; edgeKey = []; edgeTo = []; weights = []
        blob = m
    }

    /// Trie đọc tại chỗ từ blob `KeyPriorBlob` (nil = sai magic / phiên bản / cỡ). = Kotlin KeyTrie.mapped.
    static func mapped(_ d: NSData) -> KeyTrie? {
        guard let h = KeyPriorBlob.header(d) else { return nil }
        let n = h.nodes, base = KeyPriorBlob.headerSize
        return KeyTrie(Mapped(data: d, p: d.bytes, nodes: n, startOff: base, weightOff: base + 4 * (n + 1),
                              keyOff: base + 8 * n + 4))
    }

    func child(_ node: Int, _ key: Int) -> Int {
        if let m = blob {
            var e = m.u32(m.startOff + 4 * node); let end = m.u32(m.startOff + 4 * (node + 1))
            while e < end {
                let k = Int(m.p.load(fromByteOffset: m.keyOff + e, as: UInt8.self))
                if k == key { return e + 1 }
                if k > key { return -1 }
                e += 1
            }
            return -1
        }
        var e = Int(edgeStart[node]); let end = Int(edgeStart[node + 1])
        while e < end {
            let k = Int(edgeKey[e])
            if k == key { return Int(edgeTo[e]) }
            if k > key { return -1 }
            e += 1
        }
        return -1
    }

    /// Nút của chuỗi `raw` (a–z, hoa thường như nhau), -1 nếu không có.
    func node(_ raw: String) -> Int {
        var n = 0
        for u in raw.unicodeScalars {
            var v = Int(u.value)
            if v >= 0x41 && v <= 0x5A { v += 32 }
            let k = v - 0x61
            guard k >= 0 && k < 26 else { return -1 }
            n = child(n, k)
            if n < 0 { return -1 }
        }
        return n
    }

    func weight(_ node: Int) -> Float {
        if let m = blob { return Float(bitPattern: UInt32(m.u32(m.weightOff + 4 * node))) }
        return weights[node]
    }

    /// Phần trọng số của các chuỗi KẾT THÚC đúng ở `node` (0…1): 1 − Σ con / nút. Chỉ gọi khi chạm
    /// rơi vào khe trên phím cách (SpaceGap) — không cần bảng "từ trọn" riêng.
    func endShare(_ node: Int) -> Float {
        let w = weight(node)
        guard w > 0 else { return 0 }
        var sum: Float = 0
        for k in 0..<26 {
            let c = child(node, k)
            if c >= 0 { sum += weight(c) }
        }
        return 1 - sum / w
    }

    final class Builder {
        private var children: [Int: Int] = [:]
        private var weights: [Float] = [0]

        func add(_ keys: String, _ w: Float) {
            guard w > 0, !keys.isEmpty,
                  keys.unicodeScalars.allSatisfy({ $0.value >= 0x61 && $0.value <= 0x7A }) else { return }
            var n = 0
            weights[0] += w
            for u in keys.unicodeScalars {
                let key = n * 32 + Int(u.value - 0x61)
                let c: Int
                if let e = children[key] { c = e } else { c = weights.count; weights.append(0); children[key] = c }
                weights[c] += w
                n = c
            }
        }

        func build() -> KeyTrie {
            let n = weights.count
            let edges = children.sorted { $0.key < $1.key }
            var start = [Int32](repeating: 0, count: n + 1)
            for (k, _) in edges { start[k / 32 + 1] += 1 }
            for i in 0..<n { start[i + 1] += start[i] }
            var key = [UInt8](repeating: 0, count: edges.count), to = [Int32](repeating: 0, count: edges.count)
            for (i, e) in edges.enumerated() { key[i] = UInt8(e.key % 32); to[i] = Int32(e.value) }
            return KeyTrie(edgeStart: start, edgeKey: key, edgeTo: to, weights: weights)
        }
    }
}

/// keyprior.bin — trie `TelexKeyPrior` dựng SẴN, CÙNG tệp với Android (android/app/src/main/assets,
/// sinh bằng `VT_REGEN_KEYPRIOR=1 ./gradlew :keyboard:test --tests '*KeyPriorBlobTests*'`; bản chép ở
/// Keyboard/Resources phải trùng từng byte — KeyPriorBlobTests iOS chốt). Little-endian:
///   "VTKP" | version u32 | nodes u32 | edges u32 | crc32 nguồn u32 | lambda f32 | englishShare f32 | 0 u32
///   edgeStart[nodes + 1] u32 · weight[nodes] f32 · edgeKey[edges] u8
/// Trước đây iOS dựng trie trong RAM mỗi process (~1 MB heap giữ suốt đời + rác lúc dựng); mmap ⇒ 0 heap.
enum KeyPriorBlob {
    static let magic: UInt32 = 0x504B_5456   // "VTKP" LE
    static let version: UInt32 = 1
    static let headerSize = 32

    struct Header { let nodes: Int, edges: Int, inputCrc: UInt32, lambda: Float, englishShare: Float }

    static func header(_ d: NSData) -> Header? {
        guard d.length >= headerSize else { return nil }
        let p = d.bytes
        func u32(_ o: Int) -> UInt32 { UInt32(littleEndian: p.loadUnaligned(fromByteOffset: o, as: UInt32.self)) }
        guard u32(0) == magic, u32(4) == version else { return nil }
        let n = Int(u32(8)), e = Int(u32(12))
        guard n > 0, e == n - 1, d.length >= headerSize + 8 * n + 4 + e else { return nil }
        return Header(nodes: n, edges: e, inputCrc: u32(16), lambda: Float(bitPattern: u32(20)),
                      englishShare: Float(bitPattern: u32(24)))
    }
}

/// Tham số chọn phím (GIỮ Y HỆT bản Kotlin). Đơn vị: bề rộng / cao MẶT phím gần nhất.
struct TouchTargetParams {
    var sigmaX: Float, sigmaY: Float
    /// Lõi: điểm cách mọi mép > core·bề rộng (cao) ⇒ không bao giờ đổi.
    var coreX: Float, coreY: Float
    /// Phím kề chỉ được xét khi điểm cách mặt phím đó ≤ reach·bề rộng.
    var reach: Float
    /// Log-điểm phím kề phải hơn phím gần nhất ≥ margin (nat).
    var margin: Float
    /// Trộn đều: P = (1-floor)·P_trie + floor/26.
    var floor: Float
}

enum TouchTarget {
    /// σ dò lại 30/10/2026 (TouchSimTests.sigmaSweep, TOUCHSIM_SIGMA=1|test): σy < σx làm tăng lỗi khác hàng
    /// (σ theo cao phím đã gồm phím cao hơn rộng); σx 0.33–0.35 bớt lỗi Việt nhưng tăng đổi nhầm + lỗi chat ⇒ giữ 0.30/0.30.
    static let defaultParams = TouchTargetParams(
        sigmaX: 0.30, sigmaY: 0.30, coreX: 0.25, coreY: 0.25, reach: 0.45, margin: 1.0, floor: 0.20)

    /// `p` trong LÕI mặt phím `r` ⇒ phím đó thắng, khỏi tính gì thêm.
    static func inCore(_ p: CGPoint, _ r: CGRect, _ q: TouchTargetParams = defaultParams) -> Bool {
        let inX = Float(min(p.x - r.minX, r.maxX - p.x)), inY = Float(min(p.y - r.minY, r.maxY - p.y))
        return inX > q.coreX * Float(r.width) && inY > q.coreY * Float(r.height)
    }

    /// Chọn phím chữ cho điểm `p` (đã qua TouchGeometry.keySelectionPoint) khi router
    /// gần-nhất ra `nearest`; `prior` trả P(phím | ngữ cảnh) hoặc nil nếu không biết.
    static func choose(_ p: CGPoint, rects: [CGRect], keys: [Character], nearest: Int,
                       prior: (Character) -> Float?, params q: TouchTargetParams = defaultParams) -> Int {
        guard nearest >= 0, nearest < rects.count, nearest < keys.count else { return nearest }
        let r = rects[nearest]
        let w = Float(r.width), h = Float(r.height)
        guard w > 0, h > 0, isLetter(keys[nearest]), !inCore(p, r, q),
              let p0 = prior(keys[nearest]) else { return nearest }
        var best = nearest
        var bestS = score(p, r, w, h, p0, q) + q.margin
        let lim = CGFloat(q.reach * w)
        for i in rects.indices where i != nearest && i < keys.count && isLetter(keys[i]) {
            let f = rects[i]
            let dx = max(f.minX - p.x, 0, p.x - f.maxX), dy = max(f.minY - p.y, 0, p.y - f.maxY)
            if dx > lim || dy > lim || dx * dx + dy * dy > lim * lim { continue }
            guard let pi = prior(keys[i]) else { continue }
            let s = score(p, f, w, h, pi, q)
            if s > bestS { best = i; bestS = s }
        }
        return best
    }

    /// Chỉ phím chữ a–z tham gia: "." "," "'"… KHÔNG bao giờ bị đổi sang chữ (hay ngược lại) dù prior nói gì.
    @inline(__always) static func isLetter(_ c: Character) -> Bool {
        guard let a = c.asciiValue else { return false }
        return (a >= 0x61 && a <= 0x7A) || (a >= 0x41 && a <= 0x5A)
    }

    private static func score(_ p: CGPoint, _ f: CGRect, _ w: Float, _ h: Float, _ prior: Float,
                              _ q: TouchTargetParams) -> Float {
        let ux = Float(p.x - f.midX) / (q.sigmaX * w)
        let uy = Float(p.y - f.midY) / (q.sigmaY * h)
        let pr = (1 - q.floor) * prior + q.floor / 26
        return -0.5 * (ux * ux + uy * uy) + logf(pr)
    }
}

/// KHE GIỮA HÀNG CHỮ CUỐI VÀ PHÍM CÁCH (26/12/2026). Nhắm phím cách mà chạm hơi cao thì rơi vào
/// khe này và ra một chữ ("anh em" → "anhvem"). Khi từ đang gõ ĐÃ TRỌN và không từ nào đi tiếp bằng
/// chữ mà cú chạm sẽ ra ⇒ cú chạm là DẤU CÁCH. Mọi trường hợp khác giữ nguyên router cũ.
///  - Chỉ trong KHE: chạm trong khung nhìn thấy của phím chữ luôn ra chữ đó; hai hàng sát nhau ⇒
///    luật không bao giờ chạy. Dải = cả khe (đo: Android SpaceGapTests.experiment).
///  - Từ trọn / đi tiếp: trie `keyprior.bin` đang có sẵn trong bộ nhớ, không dữ liệu mới.
///  - Phím còn có thể là DẤU (Telex x, z…) hay phụ âm cuối của từ bỏ dấu sau ("duo" + c → được)
///    ⇒ vẫn là chữ.
/// Thuần, không cấp phát; song sinh Kotlin SpaceGap, vector chung Fixtures/space-gap.txt.
/// Chỗ cho ngữ cảnh câu (từ đứng trước) sau này: thêm tham số vào `endsWord`, nơi gọi không đổi.
enum SpaceGap {
    enum Mode { case telex, vni, english }

    /// Từ một chữ ("a", "z") quá dễ là đầu của viết tắt ⇒ không xét.
    static let minLetters = 2
    /// Chuỗi coi là từ trọn khi ≥ 0.1% trọng số đi qua nút kết thúc ở đó (sai số float ≈ 1e-6).
    static let minEnd: Float = 1e-3

    /// `p` = điểm chạm THÔ: dưới mép phím chữ `r` (phím router chọn), trên mép phím cách `s`, trong
    /// bề ngang phím cách.
    static func contains(_ p: CGPoint, letter r: CGRect, space s: CGRect) -> Bool {
        p.y >= r.maxY && p.y < s.minY && p.x >= s.minX && p.x < s.maxX
    }

    /// Từ `raw` (phím thô đang gõ) đã trọn và phím `key` không thể đi tiếp?
    static func endsWord(_ raw: String, key: Character, mode: Mode, trie: KeyTrie) -> Bool {
        guard let a = key.asciiValue else { return false }
        let k = Int(a | 0x20) - 0x61
        guard k >= 0, k < 26, has(bottomRow, k) else { return false }
        var letters = KeyRun(), base = KeyRun(), tone = -1
        for b in raw.utf8 {
            let c = Int(b | 0x20) - 0x61
            if c >= 0, c < 26 {
                // VNI: chữ trùng phím dấu Telex (as, oo, w…) không phải dấu mà trie lại hiểu là dấu ⇒ bỏ.
                if mode == .vni, isTelexOnly(c, after: letters) { return false }
                guard letters.insert(c, at: letters.count), base.insert(c, at: base.count) else { return false }
            } else if mode == .vni, b >= 0x30, b <= 0x39 {
                guard applyVNI(Int(b) - 0x30, &base, &tone) else { return false }
            } else { return false }
        }
        guard letters.count >= minLetters, k != letters[letters.count - 1] else { return false }  // lặp chữ: "nhaa", nn → ng
        if mode == .telex, has(toneMarks, k) { return false }
        let n = base.node(in: trie)
        guard n > 0 else { return false }
        let w = tone < 0 ? n : trie.child(n, tone)
        guard w > 0, trie.child(w, k) < 0, trie.endShare(w) > minEnd else { return false }
        return mode == .english || !has(codas, k) || !isOpen(letters)
    }

    // MARK: chữ cái = 0…25

    private static func bits(_ s: StaticString) -> UInt32 {
        s.withUTF8Buffer { $0.reduce(0) { $0 | 1 << UInt32($1 - 0x61) } }
    }
    private static let vowels = bits("aeiouy"), toneMarks = bits("sfrxjzw"), doubles = bits("aeod"), codas = bits("cmn")
    /// Chỉ hàng chữ cuối kề phím cách; luật phụ âm cuối (isOpen) cũng chỉ đủ cho các phím này.
    private static let bottomRow = bits("zxcvbnm")
    @inline(__always) private static func has(_ set: UInt32, _ k: Int) -> Bool { set >> UInt32(k) & 1 == 1 }

    /// Tối đa 12 phím, 5 bit mỗi phím — không cấp phát.
    struct KeyRun {
        private var bits: UInt64 = 0
        private(set) var count = 0
        subscript(i: Int) -> Int { Int(bits >> UInt64(5 * i) & 31) }
        mutating func insert(_ k: Int, at i: Int) -> Bool {
            guard count < TelexKeyPrior.maxRaw else { return false }
            let s = UInt64(5 * i), low = bits & (1 << s - 1)
            bits = low | UInt64(k) << s | (bits >> s) << (s + 5)
            count += 1
            return true
        }
        func lastIndex(_ k: Int) -> Int {
            var i = count - 1
            while i >= 0, self[i] != k { i -= 1 }
            return i
        }
        func node(in trie: KeyTrie) -> Int {
            var n = 0
            for i in 0..<count {
                n = trie.child(n, self[i])
                if n < 0 { return -1 }
            }
            return n
        }
    }

    /// Âm tiết còn chỗ cho phụ âm cuối (c m n)? Bỏ qua phím dấu; vần đã đóng (ai, ao, iu…) hay đã có
    /// phụ âm cuối ⇒ không. Cần vì người bỏ dấu sau gõ "duo" + "c" rồi mới w, j, d — trie không có thứ tự đó.
    private static func isOpen(_ r: KeyRun) -> Bool {
        var v1 = -1, v2 = -1
        for i in 0..<r.count {
            let c = r[i]
            if has(vowels, c) {
                if c == v2, has(doubles, c) { continue }                       // aa ee oo = mũ
                v1 = v2; v2 = c
            } else if v2 >= 0 {
                if has(toneMarks, c) || (c == 3 && r[0] == 3) { continue }     // dấu; d thứ hai = đ
                return false
            }
        }
        switch v2 {
        case -1: return false
        case 8: return !(v1 == 0 || v1 == 14 || v1 == 20)                      // ai oi ui
        case 24: return v1 != 0                                                // ay
        case 14: return !(v1 == 0 || v1 == 4)                                  // ao eo
        case 20: return !(v1 == 0 || v1 == 4 || v1 == 8 || v1 == 14)           // au eu iu ou
        default: return true
        }
    }

    private static func isTelexOnly(_ c: Int, after r: KeyRun) -> Bool {
        if c == 22 || c == 5 || c == 9 || c == 25 { return true }              // w f j z
        guard r.count > 0 else { return false }
        if c == r[r.count - 1] { return true }                                 // aa ee oo dd
        guard c == 18 || c == 17 || c == 23 else { return false }              // s r x sau nguyên âm
        for i in 0..<r.count where has(vowels, r[i]) { return true }
        return false
    }

    /// Phím số VNI → chuỗi Telex tương ứng. false = không chắc engine hiểu thế nào ⇒ không đổi gì.
    private static func applyVNI(_ d: Int, _ r: inout KeyRun, _ tone: inout Int) -> Bool {
        func marked(_ i: Int) -> Bool { i + 1 < r.count && (r[i + 1] == r[i] || r[i + 1] == 22) }
        func isVowel(at i: Int) -> Bool { has(vowels, r[i]) }
        switch d {
        case 0:
            guard tone >= 0 else { return false }
            tone = -1
            return true
        case 1...5:
            var seen = false
            for i in 0..<r.count where isVowel(at: i) { seen = true }
            let t = d == 1 ? 18 : d == 2 ? 5 : d == 3 ? 17 : d == 4 ? 23 : 9   // s f r x j
            guard seen, t != tone else { return false }                        // lặp = bỏ dấu
            tone = t
            return true
        case 6:
            let i = max(r.lastIndex(0), r.lastIndex(4), r.lastIndex(14))
            guard i >= 0, !(i > 0 && r[i - 1] == r[i]), !marked(i) else { return false }
            return r.insert(r[i], at: i + 1)
        case 7:
            let o = r.lastIndex(14), i = o >= 0 ? o : r.lastIndex(20)
            guard i >= 0, !(i > 0 && r[i - 1] == r[i]), !marked(i) else { return false }
            return r.insert(22, at: i + 1)
        case 8:
            let i = r.lastIndex(0)
            guard i >= 0, !(i > 0 && r[i - 1] == 0), !marked(i) else { return false }
            return r.insert(22, at: i + 1)
        default:
            guard r.count > 0, r[0] == 3, !(r.count > 1 && r[1] == 3) else { return false }
            return r.insert(3, at: 1)
        }
    }
}

/// NGỮ CẢNH CÂU cho chọn phím (26/12/2026): 1–2 từ trước ⇒ từ nào hay đứng kế ("mùa" → xuân, hè, thu…).
/// Dữ liệu = mô hình âm tiết vnlm.bin thanh gợi ý / gõ vuốt ĐÃ nạp, không tệp mới.
///
/// Trộn hai phân bố TỪ: P(từ) = (1 − share·m)·P_trie(từ) + share·P(từ | từ trước), chỉ `maxWords` từ kế
/// nặng nhất, m = tổng xác suất của chúng (ngữ cảnh ít chắc ⇒ m nhỏ ⇒ kéo yếu). P(phím | chuỗi đang gõ)
/// suy ra từ phân bố trộn: gõ tới chỗ không từ dự đoán nào khớp ⇒ phần ngữ cảnh = 0 ⇒ ĐÚNG prior trong từ
/// như cũ. Lõi phím, reach, margin, floor của TouchTarget giữ nguyên ⇒ ngữ cảnh chỉ nghiêng vùng biên.
///
/// Soạn một lần mỗi từ (ngoài main — `SentenceContext`) vào bộ đệm cố định; lúc chạm chỉ so số nguyên,
/// không cấp phát, không đọc tệp. Song sinh Kotlin TouchContext, vector chung Fixtures/touch-context.txt.
final class TouchContext {
    /// Tỉ trọng của ngữ cảnh so với prior trong từ (chọn trên tập dev, docs/DATA-SOURCES.md).
    static let share: Float = 0.5
    static let maxWords = 64
    /// Tối đa 4 cách gõ mỗi từ (TelexSpell.variants).
    static let maxKeys = maxWords * 4

    /// Chuỗi phím gói: phím i ở bit 5i (≤ 12 phím), độ dài ở bit 60–63; trọng số cùng thang với trie.
    private var keys = [UInt64](repeating: 0, count: maxKeys)
    private var weights = [Float](repeating: 0, count: maxKeys)
    private(set) var count = 0
    // Chỗ xếp hạng (dùng lại, không cấp phát mỗi từ).
    private var topId = [Int32](repeating: 0, count: maxWords)
    private var topScore = [Float](repeating: 0, count: maxWords)

    /// Soạn cho từ kế sau (`prev2`, `prev`). false = không biết gì (từ lạ, tiếng Anh…) ⇒ như chưa có ngữ cảnh.
    @discardableResult
    func prepare(prev: String, prev2: String?, lm: SyllableLM, trie: KeyTrie) -> Bool {
        count = 0
        guard let id1 = VNSuggest.lexiconId(of: prev),
              let ctx = lm.context(prev2: prev2.flatMap { VNSuggest.lexiconId(of: $0) } ?? -1, prev1: id1) else { return false }
        var n = 0
        ctx.forEachNext { id, pmi in
            let s = pmi + TelexKeyPrior.lambda * Float(VNSuggest.freq(id: id) - 255)
            if n == Self.maxWords, s <= topScore[n - 1] { return }
            var j = n < Self.maxWords ? n : n - 1
            if n < Self.maxWords { n += 1 }
            while j > 0, topScore[j - 1] < s { topScore[j] = topScore[j - 1]; topId[j] = topId[j - 1]; j -= 1 }
            topScore[j] = s; topId[j] = Int32(id)
        }
        let total = trie.weight(0)
        guard n > 0, total > 0 else { return false }
        var sum: Float = 0
        for i in 0..<n { topScore[i] = expf(topScore[i]); sum += topScore[i] }
        let mass = sum / total, m = min(1, mass)
        let scale = Self.share * (m / mass) / (1 - Self.share * m)
        for i in 0..<n {
            let w = topScore[i] * scale
            Self.spell(Int(topId[i])) { packed, share in
                guard count < Self.maxKeys else { return }
                keys[count] = packed; weights[count] = w * share; count += 1
            }
        }
        return count > 0
    }

    /// Tổng trọng số các chuỗi bắt đầu bằng `len` phím `prefix` (gói như trên, chưa có độ dài).
    func weight(_ prefix: UInt64, _ len: Int) -> Float {
        guard len <= TelexKeyPrior.maxRaw else { return 0 }
        let mask: UInt64 = 1 << UInt64(5 * len) - 1
        var sum: Float = 0
        for i in 0..<count {
            let k = keys[i]
            if k & mask == prefix, Int(k >> 60) >= len { sum += weights[i] }
        }
        return sum
    }

    /// Các cách gõ của âm tiết `id`, = TelexSpell.variants(display(id)) nhưng đọc thẳng từ lexicon, không
    /// dựng chuỗi (test chốt trùng nhau trên cả lexicon). `body(chuỗi gói kèm độ dài, tỉ trọng)`.
    static func spell(_ id: Int, _ body: (UInt64, Float) -> Void) {
        let lo = Int(VNLexicon2Data.offsets[id]), hi = Int(VNLexicon2Data.offsets[id + 1])
        var tone = -1, lastVowel = -1, horned = -1
        for i in lo..<hi {
            let c = folded(i), a = VNLexicon2Data.attr(i)
            if a & 7 != 0 { tone = [18, 5, 17, 23, 9][Int(a & 7) - 1] }     // s f r x j
            if isVowel(c) { lastVowel = i }
            if horned < 0, i + 1 < hi, c == 20, a >> 3 == 2, folded(i + 1) == 14,
               VNLexicon2Data.attr(i + 1) >> 3 == 2 { horned = i }           // ươ: "uwow" hoặc "uow"
        }
        let hasCoda = lastVowel >= 0 && lastVowel < hi - 1
        let cores: Float = horned >= 0 ? 0.5 : 1
        for core in 0..<(horned >= 0 ? 2 : 1) {
            for place in 0..<(tone >= 0 && hasCoda ? 2 : 1) {                // dấu cuối từ / ngay sau nguyên âm
                var v: UInt64 = 0, n = 0
                func put(_ k: Int) { if n < TelexKeyPrior.maxRaw { v |= UInt64(k) << UInt64(5 * n) }; n += 1 }
                for i in lo..<hi {
                    let c = folded(i), q = VNLexicon2Data.attr(i) >> 3
                    put(c)
                    if q == 1 || q == 3 { put(c) } else if q == 2, !(core == 1 && i == horned) { put(22) }
                    if place == 1, i == lastVowel { put(tone) }
                }
                if place == 0, tone >= 0 { put(tone) }
                guard n <= TelexKeyPrior.maxRaw else { continue }
                body(v | UInt64(n) << 60, tone >= 0 && hasCoda ? cores * (place == 0 ? 0.6 : 0.4) : cores)
            }
        }
    }

    /// Chữ gốc (0…25) ở vị trí `i` của bảng folded.
    private static func folded(_ i: Int) -> Int { Int(VNLexicon2Data.blob[VNLexicon2Data.sections.folded + i]) - 0x61 }
    private static func isVowel(_ c: Int) -> Bool { c == 0 || c == 4 || c == 8 || c == 14 || c == 20 || c == 24 }
}

/// Giữ `TouchContext` khớp với (từ trước, từ trước nữa) của bàn phím. Gọi trên MAIN; chỉ `prepare` chạy ở hàng
/// đợi nền và chỉ khi đó bộ đệm thuộc về nền. Từ trước đổi vì BẤT KỲ lý do gì (ô mới, dời con trỏ, hết câu,
/// ⌫…) ⇒ `current` so lại hai từ, lệch là nil ⇒ router như cũ — không nơi nào phải nhớ "xoá ngữ cảnh".
/// Song sinh Kotlin SentenceContext.
final class SentenceContext {
    typealias Run = (@escaping () -> Void) -> Void
    private let buffer = TouchContext()
    private let background: Run, main: Run
    private let model: () -> (SyllableLM, KeyTrie)?
    private var words: (String, String?)?          // bộ đệm đang ứng với
    private var wanted: (String, String?)?         // chờ soạn (từ mới tới khi nền đang bận)
    private var busy = false
    private var dropped = false                    // lượt đang chạy ở nền không còn cần

    /// `model` gọi ở nền; nil = dữ liệu chưa có ⇒ không làm gì.
    init(background: @escaping Run, main: @escaping Run, model: @escaping () -> (SyllableLM, KeyTrie)?) {
        self.background = background; self.main = main; self.model = model
    }

    /// Vừa sang từ mới sau (`prev2`, `prev`): soạn ở nền. prev nil ⇒ quên.
    func update(prev: String?, prev2: String?) {
        guard let prev else { reset(); return }
        if let w = words, w == (prev, prev2) { return }
        words = nil
        wanted = (prev, prev2)
        if !busy { start() }
    }

    private func start() {
        guard let w = wanted else { return }
        wanted = nil; busy = true
        background { [buffer, model, main, weak self] in
            var ok = false
            if let (lm, trie) = model() { ok = buffer.prepare(prev: w.0, prev2: w.1, lm: lm, trie: trie) }
            main {
                guard let self else { return }
                self.busy = false
                if self.wanted != nil { self.start() } else if ok, !self.dropped { self.words = w }
                self.dropped = false
            }
        }
    }

    /// Bỏ mọi thứ đang giữ (ô mới, ẩn bàn phím).
    func reset() { words = nil; wanted = nil; dropped = busy }

    /// Ngữ cảnh dùng được NGAY cho từ sau (`prev2`, `prev`), nil = chưa xong / lệch / không biết.
    func current(prev: String?, prev2: String?) -> TouchContext? {
        guard !busy, let prev, let w = words, w.0 == prev, w.1 == prev2 else { return nil }
        return buffer
    }
}

/// P(phím kế | chuỗi phím Telex đã gõ trong từ) từ trie tần suất.
final class TelexKeyPrior: @unchecked Sendable {
    let trie: KeyTrie
    init(trie: KeyTrie) { self.trie = trie }

    static let maxRaw = 12
    /// Thang tần suất vnlexicon: byte f ≈ 255·ln(count)/ln(max) ⇒ trọng số exp(λ·f).
    static let lambda: Float = 0.06
    /// Tỉ trọng từ tiếng Anh (enlexicon, cùng thang) so với âm tiết Việt.
    static let englishShare: Float = 0.1

    /// Prior theo kiểu gõ: trie dựng theo chuỗi phím TELEX (ee/aw/dd, s f r x j) — VNI
    /// (số là phím dấu) không khớp ⇒ nil, router gần-nhất như cũ. Android: forTyping.
    /// `context` = ngữ cảnh câu (TouchContext), nil ⇒ chỉ chuỗi phím trong từ.
    func forTyping(_ raw: String, vniMode: Bool, context: TouchContext? = nil) -> ((Character) -> Float?)? {
        vniMode ? nil : forRaw(raw, context: context)
    }

    /// Hàm prior cho router: nil nếu `raw` ngoài trie (không biết ⇒ không đổi phím).
    func forRaw(_ raw: String, context: TouchContext? = nil) -> ((Character) -> Float?)? {
        guard raw.unicodeScalars.count <= Self.maxRaw else { return nil }
        let n = trie.node(raw)
        guard n >= 0 else { return nil }
        let total = trie.weight(n)
        guard total > 0 else { return nil }
        let trie = self.trie
        if let context, context.count > 0 {
            var prefix: UInt64 = 0, len = 0
            for b in raw.utf8 { prefix |= UInt64((b | 0x20) - 0x61) << UInt64(5 * len); len += 1 }   // trie.node ≥ 0 ⇒ toàn a–z
            let added = context.weight(prefix, len)
            if added > 0 {
                let sum = total + added, n1 = len, p1 = prefix
                return { ch in
                    guard let a = ch.asciiValue, Self.isLetter(a) else { return nil }
                    let k = Int(a | 0x20) - 0x61
                    let c = trie.child(n, k)
                    let next = n1 < Self.maxRaw ? context.weight(p1 | UInt64(k) << UInt64(5 * n1), n1 + 1) : 0
                    return ((c < 0 ? 0 : trie.weight(c)) + next) / sum
                }
            }
        }
        return { ch in
            guard let a = ch.lowercased().unicodeScalars.first, ch.unicodeScalars.count == 1 else { return nil }
            let k = Int(a.value) - 0x61
            guard k >= 0 && k < 26 else { return nil }
            let c = trie.child(n, k)
            return c < 0 ? 0 : trie.weight(c) / total
        }
    }

    @inline(__always) private static func isLetter(_ a: UInt8) -> Bool { (a | 0x20) >= 0x61 && (a | 0x20) <= 0x7A }

    static func build(syllables: [(String, Int)], english: [(String, Int)] = [], chat: [(String, Int)] = [],
                      lambda: Float = lambda, englishShare: Float = englishShare) -> TelexKeyPrior {
        let b = KeyTrie.Builder()
        for (s, f) in syllables {
            let w = expf(lambda * Float(f - 255))
            for v in TelexSpell.variants(s) ?? [] { b.add(v.keys, w * v.share) }
        }
        if englishShare > 0 { for (word, f) in english { b.add(word, englishShare * expf(lambda * Float(f - 255))) } }
        for (word, f) in chat { b.add(word, expf(lambda * Float(f - 255))) }
        return TelexKeyPrior(trie: b.build())
    }

    /// Seed chat (log, max 50) → thang vnlexicon. Chỉ từ gõ nguyên phím a–z (ko, dc, ok…),
    /// sort theo chữ để thứ tự cộng trọng số giống Kotlin (LinkedHashMap theo file seed —
    /// thứ tự không đổi kết quả ngoài sai số float).
    static func chatWords(_ seed: [String: Int]) -> [(String, Int)] {
        seed.filter { w, _ in !w.isEmpty && w.unicodeScalars.allSatisfy { $0.value >= 0x61 && $0.value <= 0x7A } }
            .map { ($0.key, min(max($0.value * 51 / 10, 0), 255)) }
            .sorted { $0.0 < $1.0 }
    }

    /// Dựng từ vnlexicon + enlexicon + seed chat — vài chục ms, gọi ngoài main thread.
    static func fromLexicon(lambda: Float = lambda, englishShare: Float = englishShare) -> TelexKeyPrior {
        var syl: [(String, Int)] = []
        syl.reserveCapacity(VNLexicon2Data.count)
        for id in 0..<VNLexicon2Data.count { syl.append((VNSuggest.display(id), VNSuggest.freq(id: id))) }
        // Dùng chung SwipeEnglish.lexicon: từ 10/11/2026 nó đọc tại chỗ trên mmap (bảng offset
        // ~80 KB, không dựng bảng phím vuốt) và gợi ý / tự sửa đã nạp sẵn ⇒ parse riêng chỉ nhân đôi.
        // (Ghi chú cũ "parse riêng để không giữ lexicon khi tắt gõ vuốt" không còn đúng: lexicon
        // vốn được nạp gần như mọi phiên có gợi ý.) Đường này chỉ chạy khi thiếu keyprior.bin.
        let lx = SwipeEnglish.lexicon
        let en: [(String, Int)] = (0..<lx.count).map { (lx.word($0), Int(lx.freq[$0])) }
        let chat = chatWords(SeedData.unigrams).filter { !VNSuggest.contains($0.0) }
        return build(syllables: syl, english: en, chat: chat, lambda: lambda, englishShare: englishShare)
    }

    /// Trie dựng sẵn keyprior.bin (mmap: 0 heap, trang sạch, vài µs) — nil nếu thiếu / hỏng / sinh với tham
    /// số khác mặc định (khi đó warmUp dựng từ lexicon như cũ). = Kotlin fromAsset.
    static func fromAsset(_ url: URL? = assetURL) -> TelexKeyPrior? {
        guard let url, let d = try? NSData(contentsOf: url, options: .alwaysMapped),
              let h = KeyPriorBlob.header(d), h.lambda == lambda, h.englishShare == englishShare,
              let t = KeyTrie.mapped(d) else { return nil }
        return TelexKeyPrior(trie: t)
    }

    static var assetURL: URL? {
        final class BundleToken {}
        return Bundle(for: BundleToken.self).url(forResource: "keyprior", withExtension: "bin")
    }

    private static let lock = NSLock()
    nonisolated(unsafe) private static var cached: TelexKeyPrior?

    /// Bảng dùng chung; nil tới khi warmUp xong (router coi như tắt).
    static var sharedIfReady: TelexKeyPrior? { lock.lock(); defer { lock.unlock() }; return cached }

    /// Asset mmap (vài µs); asset thiếu ⇒ dựng từ lexicon (gọi ngoài main).
    @discardableResult
    static func warmUp() -> TelexKeyPrior {
        if let c = sharedIfReady { return c }
        let p = fromAsset() ?? fromLexicon()
        lock.lock(); defer { lock.unlock() }
        if let c = cached { return c }
        cached = p
        return p
    }

    /// Dựng nền (utility queue) nếu chưa có.
    static func warmUpInBackground() {
        guard sharedIfReady == nil else { return }
        DispatchQueue.global(qos: .utility).async { warmUp() }
    }
}
