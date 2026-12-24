import XCTest
@testable import TelexCore

final class BenchmarkTests: XCTestCase {

    // Real-world benchmark corpus: a Vietnamese paragraph with capitalized words,
    // foreign proper nouns, digits and punctuation. All three cases derive their
    // keystroke streams from this one text (see helpers at the bottom).
    private static let corpusText = """
        Phil Trịnh (Trịnh Minh Phúc) là một nhà sáng lập đa lĩnh vực sinh ra tại \
        Hà Nội, hiện sống tại Singapore. Anh du học ngành Khoa học Máy tính tại \
        Đại học Drexel (Mỹ), sau đó làm kỹ sư phần mềm tại SIG, Zalora và Grab. \
        Hiện anh đồng điều hành ba công ty gồm SenPrints (SaaS thương mại điện \
        tử/print-on-demand), Printik (in ấn tại Mỹ) và AloRide (cho thuê xe máy), \
        với bề dày kinh nghiệm về kỹ thuật và xây dựng doanh nghiệp.
        """

    /// Case 1 — Vietnamese: each word as the raw Telex keystrokes that produce it
    /// (sáng → "sangs", điều → "ddieeuf", thương → "thuwowng"…).
    private static let vietnameseWords: [String] =
        words(of: corpusText).map(telexKeystrokes)

    /// Case 2 — English mode: the same words ASCII-folded (diacritics stripped),
    /// so the engine re-parses per key but (almost) nothing transforms.
    private static let englishWords: [String] =
        words(of: corpusText).map(asciiFolded)

    /// Case 3 — passthrough: every non-letter key in the text (space, punctuation,
    /// digits) — the engine returns .passthrough before touching any buffer.
    private static let passthroughKeys: [Character] =
        corpusText.filter { !$0.isLetter }

    // MARK: - Benchmarks

    /// CHI PHÍ KHỞI ĐỘNG LẠNH và tác dụng của `TelexEngine.prewarm()`. Các bảng tra dựng lười
    /// một lần mỗi tiến trình, nên con số "lạnh" chỉ đúng khi test này chạy ĐẦU TIÊN trong
    /// tiến trình — tên "00" để nó đứng đầu lớp, và lớp này đứng đầu lượt
    /// `swift test -c release --filter 'Benchmark|ZeroAllocation'` của CI. Chạy sau test khác
    /// thì dòng "prewarm lạnh" chỉ còn là chi phí gọi lại. Chỉ in số, không gác ngưỡng.
    func test00ColdStartCost() {
        var cfg = TelexEngine()   // cấu hình mặc định của app
        cfg.freeMarking = true; cfg.liveSpellCheck = true; cfg.contextualEnglish = true
        cfg.collisionPrefersVietnamese = true
        let clock = ContinuousClock()
        func micros(_ d: Duration) -> Double {
            (Double(d.components.seconds) * 1e9 + Double(d.components.attoseconds) / 1e9) / 1000
        }
        func typeWords(_ e: inout TelexEngine) {
            for w in ["tieengs", "his", "the", "vieejt"] {
                for ch in w { _ = e.feed(ch) }
                _ = e.commitBoundary(autoRestore: true)
            }
        }
        let cold = clock.measure { cfg.prewarm() }
        let again = clock.measure { cfg.prewarm() }
        var e = cfg
        let first = clock.measure { typeWords(&e) }
        let second = clock.measure { typeWords(&e) }
        print(String(format: "ColdStart: prewarm lạnh=%.1f µs  prewarm gọi lại=%.2f µs  "
                     + "4 từ đầu sau prewarm=%.2f µs  4 từ kế=%.2f µs",
                     micros(cold), micros(again), micros(first), micros(second)))
    }

    /// A/B trong CÙNG tiến trình: thanh + dấu chữ qua hằng số phẳng (Tables hiện tại) so với
    /// cách cũ (Dictionary<UInt32,[UInt32]> + giải mã Character) giữ lại ở đây làm mốc.
    func testToneAndMarkLookupVersusDictionaryBaseline() {
        let bases: [UInt8] = Array("aeoud".utf8)
        let marks: [Mark] = [.circumflex, .breve, .horn, .bar, .none]
        let tones: [Tone] = [.acute, .grave, .hook, .tilde, .dot]
        func oldMarked(_ base: UInt8, _ mark: Mark, _ upper: Bool) -> UInt32 {
            if mark == .none { return UInt32(upper ? base &- 32 : base) }
            let ch: Character
            switch (base, mark) {
            case (UInt8(ascii: "a"), .circumflex): ch = upper ? "Â" : "â"
            case (UInt8(ascii: "a"), .breve):      ch = upper ? "Ă" : "ă"
            case (UInt8(ascii: "e"), .circumflex): ch = upper ? "Ê" : "ê"
            case (UInt8(ascii: "o"), .circumflex): ch = upper ? "Ô" : "ô"
            case (UInt8(ascii: "o"), .horn):       ch = upper ? "Ơ" : "ơ"
            case (UInt8(ascii: "u"), .horn):       ch = upper ? "Ư" : "ư"
            case (UInt8(ascii: "d"), .bar):        ch = upper ? "Đ" : "đ"
            default: return UInt32(upper ? base &- 32 : base)
            }
            return ch.unicodeScalars.first!.value
        }
        func oldTone(_ scalar: UInt32, _ tone: Tone) -> UInt32 {
            if tone == .none { return scalar }
            guard let forms = Tables.tonedTable[scalar] else { return scalar }
            return forms[Int(tone.rawValue)]
        }
        func run(_ f: (UInt8, Mark, Bool, Tone) -> UInt32) -> (Double, UInt64) {
            var sum: UInt64 = 0
            var n = 0
            let clock = ContinuousClock()
            var best = Double.greatestFiniteMagnitude
            for _ in 0..<5 {
                n = 0
                let d = clock.measure {
                    for _ in 0..<4000 {
                        for b in bases { for m in marks { for t in tones {
                            sum &+= UInt64(f(b, m, false, t)) &+ UInt64(f(b, m, true, t))
                            n += 2
                        } } }
                    }
                }
                best = min(best, (Double(d.components.seconds) * 1e9
                                  + Double(d.components.attoseconds) / 1e9) / Double(n))
            }
            return (best, sum)
        }
        _ = oldTone(0x61, .acute)   // dựng tonedTable ngoài vùng đo
        let old = run { b, m, u, t in oldTone(oldMarked(b, m, u), t) }
        let new = run { b, m, u, t in Tables.applyTone(Tables.markedScalar(base: b, mark: m, upper: u), t) }
        XCTAssertEqual(old.1, new.1, "hai cách phải ra cùng mọi scalar")
        print(String(format: "Benchmark tone+mark lookup: cũ (Dictionary+Character)=%.2f ns  "
                     + "mới (hằng số phẳng)=%.2f ns  mỗi chữ", old.0, new.0))
    }

    /// Average engine latency per keystroke must stay under 50µs (Vietnamese case).
    func testPerKeystrokeLatencyUnder50Microseconds() {
        let micros = measureCase(name: "Vietnamese (Telex)", iterations: 2000) {
            feedWords(Self.vietnameseWords)
        }
        XCTAssertLessThan(micros, 50.0,
                          "avg keystroke latency \(micros)µs exceeds 50µs budget")
    }

    /// Baseline — English mode: real letters, engine still re-parses the word per
    /// key, but nothing transforms. The cost VietTelex adds while typing English.
    func testBaselineEnglishTextLatency() {
        _ = measureCase(name: "English mode (folded)", iterations: 2000) {
            feedWords(Self.englishWords)
        }
    }

    /// Baseline — pure passthrough: non-letter keys return .passthrough before
    /// touching any buffer. The engine's raw call overhead, "no logic at all".
    func testBaselinePassthroughLatency() {
        var e = TelexEngine()
        _ = measureCase(name: "Passthrough (non-letters)", iterations: 20_000) {
            var n = 0
            for ch in Self.passthroughKeys {
                _ = e.feed(ch)
                n += 1
            }
            return n
        }
    }

    // XCTest's own reporting harness for reference numbers.
    func testMeasureBlock() {
        measure {
            for _ in 0..<200 { feedWords(Self.vietnameseWords) }
        }
    }

    // Sanity: the generated Telex keystrokes really reproduce the original text's
    // Vietnamese words (commit-level). Guards the corpus generator itself. Pure-ASCII
    // words are skipped: their outcome legitimately depends on auto-restore edge
    // cases ("SaaS" → aa→â + s-tone → "Sấ", a VALID syllable, so no restore) —
    // that's engine behavior under test elsewhere, not a corpus property.
    func testCorpusRoundTrips() {
        for (word, keys) in zip(Self.words(of: Self.corpusText), Self.vietnameseWords) {
            guard word.contains(where: { $0.asciiValue == nil }) else { continue }
            var e = TelexEngine()
            for ch in keys { _ = e.feed(ch) }
            XCTAssertEqual(e.commitText(autoRestore: true), word,
                           "corpus word '\(word)' did not round-trip via '\(keys)'")
        }
    }

    // MARK: - Harness

    /// Runs `body` `iterations` times (after one warm-up call), prints and returns
    /// the average µs/keystroke. `body` returns the number of keystrokes fed.
    private func measureCase(name: String, iterations: Int, _ body: () -> Int) -> Double {
        _ = body()   // warm up (also warms the static tables)

        var total = 0
        let clock = ContinuousClock()
        let elapsed = clock.measure {
            for _ in 0..<iterations { total += body() }
        }
        let nanos = Double(elapsed.components.seconds) * 1_000_000_000
            + Double(elapsed.components.attoseconds) / 1_000_000_000
        let micros = nanos / Double(total) / 1000.0
        print(String(format: "Benchmark %@: %.4f µs/keystroke over %d keystrokes",
                     name, micros, total))
        return micros
    }

    /// Feed every word once (fresh engine per word, boundary commit). Returns keystrokes.
    @discardableResult
    private func feedWords(_ words: [String]) -> Int {
        var count = 0
        for w in words {
            var e = TelexEngine()
            for ch in w {
                _ = e.feed(ch)
                count += 1
            }
            _ = e.commitBoundary(autoRestore: true)
        }
        return count
    }

    // MARK: - Corpus generation (composed text -> keystroke streams)

    private static func words(of text: String) -> [String] {
        text.split(whereSeparator: { !$0.isLetter }).map(String.init)
    }

    private static let markExpansion: [Character: String] = [
        "â": "aa", "ă": "aw", "ê": "ee", "ô": "oo", "ơ": "ow", "ư": "uw", "đ": "dd",
    ]
    private static let baseFold: [Character: Character] = [
        "â": "a", "ă": "a", "ê": "e", "ô": "o", "ơ": "o", "ư": "u", "đ": "d",
    ]
    private static func toneKeyFor(_ t: Tone) -> Character? {
        switch t {
        case .acute: return "s"
        case .grave: return "f"
        case .hook:  return "r"
        case .tilde: return "x"
        case .dot:   return "j"
        case .none:  return nil
        }
    }

    /// Strip tone via the engine's own table; returns the toneless (marked) char.
    private static func detone(_ lower: Character) -> (Character, Tone) {
        guard lower.unicodeScalars.count == 1,
              let scalar = lower.unicodeScalars.first,
              let (base, t) = Tables.detoneTable[scalar.value]
        else { return (lower, .none) }
        return (Character(Unicode.Scalar(base)!), t)
    }

    /// "sáng" → "sangs", "điều" → "ddieeuf", "thương" → "thuwowng", "Mỹ" → "Myx".
    /// The tone key is appended at the end of the word (standard Telex habit).
    private static func telexKeystrokes(_ word: String) -> String {
        var out = ""
        var tone: Character?
        for ch in word {
            let isUpper = ch.isUppercase
            let (toneless, t) = detone(Character(ch.lowercased()))
            if t != .none { tone = toneKeyFor(t) }
            let expansion = markExpansion[toneless] ?? String(toneless)
            out += isUpper ? expansion.uppercased() : expansion
        }
        if let tone { out.append(tone) }
        return out
    }

    /// "sáng" → "sang", "điều" → "dieu" — the same text as plain ASCII letters.
    private static func asciiFolded(_ word: String) -> String {
        var out = ""
        for ch in word {
            let isUpper = ch.isUppercase
            let (toneless, _) = detone(Character(ch.lowercased()))
            let folded = baseFold[toneless] ?? toneless
            out.append(isUpper ? Character(folded.uppercased()) : folded)
        }
        return out
    }
}
