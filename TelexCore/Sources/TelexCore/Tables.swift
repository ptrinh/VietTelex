// Tables.swift
// Static lookup tables for Telex composition. Built once, no per-keystroke heap use.

/// Diacritic mark carried by a base letter.
enum Mark: UInt8 {
    case none = 0
    case circumflex // â ê ô
    case breve      // ă
    case horn       // ơ ư
    case bar        // đ
}

/// Vietnamese tone. Raw values match the ordering used in the toned-form tables.
public enum Tone: UInt8 {
    case none = 0
    case acute      // ´ (sắc)   s
    case grave      // ` (huyền) f
    case hook       // ̉ (hỏi)   r
    case tilde      // ~ (ngã)   x
    case dot        // . (nặng)  j
}

enum Tables {

    // MARK: - Toned forms

    // Each group: [base(toneless), acute, grave, hook, tilde, dot]. Lower + upper.
    private static let tonedGroups: [String] = [
        "aáàảãạ", "ăắằẳẵặ", "âấầẩẫậ", "eéèẻẽẹ", "êếềểễệ", "iíìỉĩị",
        "oóòỏõọ", "ôốồổỗộ", "ơớờởỡợ", "uúùủũụ", "ưứừửữự", "yýỳỷỹỵ",
        "AÁÀẢÃẠ", "ĂẮẰẲẴẶ", "ÂẤẦẨẪẬ", "EÉÈẺẼẸ", "ÊẾỀỂỄỆ", "IÍÌỈĨỊ",
        "OÓÒỎÕỌ", "ÔỐỒỔỖỘ", "ƠỚỜỞỠỢ", "UÚÙỦŨỤ", "ƯỨỪỬỮỰ", "YÝỲỶỸỴ",
    ]

    /// toneless vowel scalar -> [6 toned scalar values] indexed by Tone.rawValue.
    /// KHÔNG nằm trên đường phím nữa (xem `applyTone`): chỉ còn test dùng làm bảng đối chiếu.
    static let tonedTable: [UInt32: [UInt32]] = {
        var map: [UInt32: [UInt32]] = [:]
        map.reserveCapacity(24)
        for group in tonedGroups {
            let scalars = Array(group.unicodeScalars)
            let key = scalars[0].value
            map[key] = scalars.map { $0.value }
        }
        return map
    }()

    /// reverse: toned scalar -> (toneless scalar, tone). Includes the toneless form itself.
    nonisolated(unsafe) static let detoneTable: [UInt32: (base: UInt32, tone: Tone)] = {
        var map: [UInt32: (UInt32, Tone)] = [:]
        map.reserveCapacity(144)
        for group in tonedGroups {
            let scalars = Array(group.unicodeScalars)
            let base = scalars[0].value
            for (i, s) in scalars.enumerated() {
                map[s.value] = (base, Tone(rawValue: UInt8(i))!)
            }
        }
        return map
    }()

    // MARK: - Base + mark -> toneless scalar

    /// Compose a base ascii letter (lowercase) + mark into a toneless scalar value.
    @inline(__always)
    static func markedScalar(base: UInt8, mark: Mark, upper: Bool) -> UInt32 {
        // ascii fast path for mark == none
        if mark == .none {
            let a = upper ? base &- 32 : base
            return UInt32(a)
        }
        // Hằng số scalar (không dựng Character rồi giải mã lại mỗi chữ mỗi lần render).
        switch (base, mark) {
        case (UInt8(ascii: "a"), .circumflex): return upper ? 0x00C2 : 0x00E2   // Â â
        case (UInt8(ascii: "a"), .breve):      return upper ? 0x0102 : 0x0103   // Ă ă
        case (UInt8(ascii: "e"), .circumflex): return upper ? 0x00CA : 0x00EA   // Ê ê
        case (UInt8(ascii: "o"), .circumflex): return upper ? 0x00D4 : 0x00F4   // Ô ô
        case (UInt8(ascii: "o"), .horn):       return upper ? 0x01A0 : 0x01A1   // Ơ ơ
        case (UInt8(ascii: "u"), .horn):       return upper ? 0x01AF : 0x01B0   // Ư ư
        case (UInt8(ascii: "d"), .bar):        return upper ? 0x0110 : 0x0111   // Đ đ
        default:
            let a = upper ? base &- 32 : base
            return UInt32(a)
        }
    }

    /// Nhóm của một nguyên âm KHÔNG thanh trong `tonedForms` (0…23), -1 = không phải nguyên âm.
    /// Cùng thứ tự với `tonedGroups` (TablesTests đối chiếu từng ô với `tonedTable`).
    @inline(__always)
    private static func toneGroup(_ scalar: UInt32) -> Int {
        switch scalar {
        case 0x0061: return 0   // a
        case 0x0103: return 1   // ă
        case 0x00E2: return 2   // â
        case 0x0065: return 3   // e
        case 0x00EA: return 4   // ê
        case 0x0069: return 5   // i
        case 0x006F: return 6   // o
        case 0x00F4: return 7   // ô
        case 0x01A1: return 8   // ơ
        case 0x0075: return 9   // u
        case 0x01B0: return 10   // ư
        case 0x0079: return 11   // y
        case 0x0041: return 12   // A
        case 0x0102: return 13   // Ă
        case 0x00C2: return 14   // Â
        case 0x0045: return 15   // E
        case 0x00CA: return 16   // Ê
        case 0x0049: return 17   // I
        case 0x004F: return 18   // O
        case 0x00D4: return 19   // Ô
        case 0x01A0: return 20   // Ơ
        case 0x0055: return 21   // U
        case 0x01AF: return 22   // Ư
        case 0x0059: return 23   // Y
        default: return -1
        }
    }

    /// 24 nhóm × 5 thanh (sắc, huyền, hỏi, ngã, nặng), phẳng: ô = nhóm * 5 + (thanh - 1).
    /// Hằng số nguyên ⇒ không băm, không mảng lồng, không khởi tạo lúc chạy.
    private static let tonedForms: [UInt32] = [
        0x00E1, 0x00E0, 0x1EA3, 0x00E3, 0x1EA1,   // a
        0x1EAF, 0x1EB1, 0x1EB3, 0x1EB5, 0x1EB7,   // ă
        0x1EA5, 0x1EA7, 0x1EA9, 0x1EAB, 0x1EAD,   // â
        0x00E9, 0x00E8, 0x1EBB, 0x1EBD, 0x1EB9,   // e
        0x1EBF, 0x1EC1, 0x1EC3, 0x1EC5, 0x1EC7,   // ê
        0x00ED, 0x00EC, 0x1EC9, 0x0129, 0x1ECB,   // i
        0x00F3, 0x00F2, 0x1ECF, 0x00F5, 0x1ECD,   // o
        0x1ED1, 0x1ED3, 0x1ED5, 0x1ED7, 0x1ED9,   // ô
        0x1EDB, 0x1EDD, 0x1EDF, 0x1EE1, 0x1EE3,   // ơ
        0x00FA, 0x00F9, 0x1EE7, 0x0169, 0x1EE5,   // u
        0x1EE9, 0x1EEB, 0x1EED, 0x1EEF, 0x1EF1,   // ư
        0x00FD, 0x1EF3, 0x1EF7, 0x1EF9, 0x1EF5,   // y
        0x00C1, 0x00C0, 0x1EA2, 0x00C3, 0x1EA0,   // A
        0x1EAE, 0x1EB0, 0x1EB2, 0x1EB4, 0x1EB6,   // Ă
        0x1EA4, 0x1EA6, 0x1EA8, 0x1EAA, 0x1EAC,   // Â
        0x00C9, 0x00C8, 0x1EBA, 0x1EBC, 0x1EB8,   // E
        0x1EBE, 0x1EC0, 0x1EC2, 0x1EC4, 0x1EC6,   // Ê
        0x00CD, 0x00CC, 0x1EC8, 0x0128, 0x1ECA,   // I
        0x00D3, 0x00D2, 0x1ECE, 0x00D5, 0x1ECC,   // O
        0x1ED0, 0x1ED2, 0x1ED4, 0x1ED6, 0x1ED8,   // Ô
        0x1EDA, 0x1EDC, 0x1EDE, 0x1EE0, 0x1EE2,   // Ơ
        0x00DA, 0x00D9, 0x1EE6, 0x0168, 0x1EE4,   // U
        0x1EE8, 0x1EEA, 0x1EEC, 0x1EEE, 0x1EF0,   // Ư
        0x00DD, 0x1EF2, 0x1EF6, 0x1EF8, 0x1EF4,   // Y
    ]

    /// Apply a tone to a toneless (possibly marked) vowel scalar. Returns input unchanged
    /// if the scalar is not a known vowel or tone is none.
    /// Chạy mỗi lần render một từ đang mang thanh: một switch + một ô mảng phẳng, thay cho
    /// tra `Dictionary<UInt32, [UInt32]>` (băm + giữ/nhả mảng con) trước đây.
    @inline(__always)
    static func applyTone(_ scalar: UInt32, _ tone: Tone) -> UInt32 {
        if tone == .none { return scalar }
        let g = toneGroup(scalar)
        if g < 0 { return scalar }
        return tonedForms[g &* 5 &+ Int(tone.rawValue) &- 1]
    }
}

// MARK: - Letter classes (compact 33-letter alphabet for the trie machines)

extension Tables {
    /// 0-25 = bare a-z; 26-32 = â ă ê ô ơ ư đ. Everything the engine can compose,
    /// one byte each — the alphabet all tries and bitmasks below run on.
    static let classCount = 33

    /// Class of an engine letter (lowercase ascii base + mark).
    @inline(__always)
    static func letterClass(base: UInt8, mark: Mark) -> UInt8 {
        if mark == .none { return base &- UInt8(ascii: "a") }
        switch (base, mark) {
        case (UInt8(ascii: "a"), .circumflex): return 26  // â
        case (UInt8(ascii: "a"), .breve):      return 27  // ă
        case (UInt8(ascii: "e"), .circumflex): return 28  // ê
        case (UInt8(ascii: "o"), .circumflex): return 29  // ô
        case (UInt8(ascii: "o"), .horn):       return 30  // ơ
        case (UInt8(ascii: "u"), .horn):       return 31  // ư
        case (UInt8(ascii: "d"), .bar):        return 32  // đ
        default:                               return base &- UInt8(ascii: "a")
        }
    }

    /// Character → class, for building tries from the human-readable rule tables
    /// (and the String validation path). Lowercase toneless letters only.
    static let charClass: [Character: UInt8] = {
        var map: [Character: UInt8] = [:]
        for c in UInt8(ascii: "a")...UInt8(ascii: "z") {
            map[Character(Unicode.Scalar(c))] = c - UInt8(ascii: "a")
        }
        for (i, ch) in "âăêôơưđ".enumerated() { map[ch] = UInt8(26 + i) }
        return map
    }()

    /// Bit i set ⇔ class i is a vowel (a e i o u y â ă ê ô ơ ư). One shift+mask
    /// replaces the per-letter switch on the hot path.
    static let vowelClassMask: UInt64 = {
        var m: UInt64 = 0
        for ch in "aeiouyâăêôơư" { m |= 1 << UInt64(charClass[ch]!) }
        return m
    }()

    @inline(__always)
    static func isVowelClass(_ c: UInt8) -> Bool {
        (vowelClassMask >> UInt64(c)) & 1 == 1
    }
}

// MARK: - Character classification

/// Bitmask over 'a'…'z' with a e i o u y set — branch-free vowel test.
private let asciiVowelMask: UInt32 =
    (1 << 0) | (1 << 4) | (1 << 8) | (1 << 14) | (1 << 20) | (1 << 24)

@inline(__always)
func isVowelAscii(_ c: UInt8) -> Bool {
    let i = c &- UInt8(ascii: "a")
    return i < 26 && (asciiVowelMask >> UInt32(i)) & 1 == 1
}

@inline(__always)
func toneForKey(_ c: UInt8) -> Tone? {
    switch c {
    case UInt8(ascii: "s"): return .acute
    case UInt8(ascii: "f"): return .grave
    case UInt8(ascii: "r"): return .hook
    case UInt8(ascii: "x"): return .tilde
    case UInt8(ascii: "j"): return .dot
    default: return nil
    }
}
