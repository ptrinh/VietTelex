// Sửa dấu từ đã gõ xong trên iOS: ⌫ mở lại từ vừa chốt (reopenLastCommit) và
// phím dấu/mũ nạp lại từ ngay trước con trỏ (seed). Mọi ca lệch phải KHÔNG sửa
// màn hình (chỉ làm việc gốc của phím: ⌫ xoá 1 ký tự, chữ chèn literal).
import XCTest
import TelexCore

final class ReEditWordTests: XCTestCase {

    private func run(_ keys: String, on p: MockProxy, bridge b: EngineBridge) {
        for ch in keys {
            if ch == " " || ch == "." { b.boundary(String(ch), proxy: p) }
            else if ch == "⌫" { b.backspace(proxy: p) }
            else { b.letter(ch, proxy: p) }
        }
    }

    private func type(_ keys: String, initial: String = "",
                      settings: KeyboardSettings = KeyboardSettings()) -> String {
        let p = MockProxy(); p.text = initial
        run(keys, on: p, bridge: EngineBridge(settings: settings))
        return p.text
    }

    private var off: KeyboardSettings { var s = KeyboardSettings(); s.reEditWord = false; return s }

    // MARK: ⌫ mở lại từ vừa chốt

    func testReopenAddsCircumflex() {
        XCTAssertEqual(type("thays ⌫a"), "thấy")
        XCTAssertEqual(type("thays ⌫a "), "thấy ")
    }

    func testReopenAddsTone() {
        XCTAssertEqual(type("vieetj ⌫z"), "viêt")      // bỏ dấu cũng được
        XCTAssertEqual(type("hoa ⌫f "), "hòa ")
        XCTAssertEqual(type("xin chao ⌫f"), "xin chào")
    }

    func testReopenAfterPunctuation() {
        XCTAssertEqual(type("thays.⌫a"), "thấy")
    }

    func testReopenReportsAndOnlyOnce() {
        let p = MockProxy(); let b = EngineBridge(settings: KeyboardSettings())
        run("chao ", on: p, bridge: b)
        XCTAssertTrue(b.backspace(proxy: p))
        XCTAssertEqual(b.composedWord, "chao")
        // Xoá hết từ rồi ⌫ thêm: không có gì để mở lại nữa → xoá thường.
        run("⌫⌫⌫⌫", on: p, bridge: b)
        XCTAssertEqual(p.text, "")
        XCTAssertFalse(b.isComposing)
    }

    func testDoubleSpaceNoReopen() {
        // ⌫ xoá space thứ hai: engine rỗng lúc chốt lần 2 → không mở lại.
        XCTAssertEqual(type("chao  ⌫f"), "chao f")
    }

    func testReopenContextMismatchLeavesScreen() {
        let p = MockProxy(); let b = EngineBridge(settings: KeyboardSettings())
        run("thays ", on: p, bridge: b)
        p.fakeContext = "hello "                 // host báo chữ khác trước con trỏ
        XCTAssertFalse(b.backspace(proxy: p))
        XCTAssertEqual(p.text, "tháy")           // ⌫ chỉ xoá space
        XCTAssertFalse(b.isComposing)
        p.fakeContext = nil
        b.letter("n", proxy: p)
        XCTAssertEqual(p.text, "tháyn")          // không sửa từ cũ (phím chữ thường; a/e/o xem testVowelKeys…)
    }

    func testReopenNilContextDoesNothing() {
        let p = MockProxy(); let b = EngineBridge(settings: KeyboardSettings())
        run("thays ", on: p, bridge: b)
        p.fakeContext = .some(nil)
        XCTAssertFalse(b.backspace(proxy: p))
        XCTAssertEqual(p.text, "tháy")
        XCTAssertFalse(b.isComposing)
    }

    func testReopenNFDContextRejected() {
        let p = MockProxy(); let b = EngineBridge(settings: KeyboardSettings())
        run("thays ", on: p, bridge: b)
        p.fakeContext = "tha\u{301}y "           // cùng chữ nhưng NFD
        XCTAssertFalse(b.backspace(proxy: p))
        XCTAssertFalse(b.isComposing)
    }

    func testReopenSkippedWithSelection() {
        let p = MockProxy(); let b = EngineBridge(settings: KeyboardSettings())
        run("thays ", on: p, bridge: b)
        p.hasSelection = true
        XCTAssertFalse(b.backspace(proxy: p))
    }

    /// #148: thanh địa chỉ Safari/Chrome (.webSearch ⇒ reachBackAllowed = false): ⌫ mở lại
    /// từ VỪA CHỐT vẫn chạy — "go␣⌫s" ra "gó", không "gos". Seed (chữ có sẵn) vẫn tắt.
    func testOmniboxReopensButDoesNotSeed() {
        let p = MockProxy(); let b = EngineBridge(settings: KeyboardSettings())
        b.reachBackAllowed = false
        run("go ⌫s", on: p, bridge: b)
        XCTAssertEqual(p.text, "gó")
        let p2 = MockProxy(); let b2 = EngineBridge(settings: KeyboardSettings())
        b2.reachBackAllowed = false
        run("thays ⌫a", on: p2, bridge: b2)
        XCTAssertEqual(p2.text, "thấy")
        let p3 = MockProxy(); p3.text = "go"
        let b3 = EngineBridge(settings: KeyboardSettings()); b3.reachBackAllowed = false
        run("s", on: p3, bridge: b3)
        XCTAssertEqual(p3.text, "gos")
    }

    /// Omnibox hiện inline autocomplete dạng vùng chọn ngay lúc ⌫ ⇒ không mở lại.
    func testOmniboxInlineCompletionBlocksReopen() {
        let p = MockProxy(); let b = EngineBridge(settings: KeyboardSettings())
        b.reachBackAllowed = false
        run("go ", on: p, bridge: b)
        p.hasSelection = true
        XCTAssertFalse(b.backspace(proxy: p))
        XCTAssertFalse(b.isComposing)
    }

    /// Ô email: không mở lại từ đã chốt (giữ luật EmailTokenGuard).
    func testEmailFieldDoesNotReopen() {
        let p = MockProxy(); let b = EngineBridge(settings: KeyboardSettings())
        b.emailField = true; b.reachBackAllowed = false
        run("go ⌫", on: p, bridge: b)
        XCTAssertFalse(b.isComposing)
    }

    func testReopenForgottenAfterRewrite() {
        let p = MockProxy(); let b = EngineBridge(settings: KeyboardSettings())
        run("thays ", on: p, bridge: b)
        b.forgetLastCommit()
        XCTAssertFalse(b.backspace(proxy: p))
        XCTAssertEqual(p.text, "tháy")
    }

    /// Từ bị auto-restore (engine không capture) → reopen nil; ⌫ chỉ xoá space và
    /// engine rỗng — đúng điều kiện controller dùng để chào backspace-undo (restoreUndo).
    func testAutoRestoredWordNotReopened() {
        let p = MockProxy(); let b = EngineBridge(settings: KeyboardSettings())
        // "test" (tét → test ở space); google nay restore ngay giữa từ.
        for ch in "test" { b.letter(ch, proxy: p) }
        let composed = b.composedWord
        let committed = b.boundary(" ", proxy: p)
        XCTAssertNotEqual(composed, committed)   // restoreUndo sẽ được set
        XCTAssertFalse(b.backspace(proxy: p))
        XCTAssertEqual(p.text, "test")
        XCTAssertFalse(b.isComposing)            // → undoOfferActive vẫn bật như cũ
    }

    // MARK: Seed từ trước con trỏ

    func testSeedAddsTone() {
        XCTAssertEqual(type("j", initial: "viêt"), "việt")
        XCTAssertEqual(type("s", initial: "xin toan"), "xin toán")
        XCTAssertEqual(type("j", initial: "Viêt"), "Việt")
        XCTAssertEqual(type("z", initial: "việt"), "viêt")
    }

    func testSeedHornKey() {
        XCTAssertEqual(type("w", initial: "tu"), "tư")
    }

    /// a e o thêm dấu mũ cho từ liền trước con trỏ khi kết quả còn là tiếng Việt (bình luận
    /// 29/11/2026 ở issue #169; thay quyết định 26/09/2026 "to" + o = "too"). d vẫn không nạp lại.
    func testVowelKeysAddTheCircumflexToAVietnameseWord() {
        XCTAssertEqual(type("o", initial: "to"), "tô")
        XCTAssertEqual(type("e", initial: "viet"), "viêt")       // còn chờ dấu thanh
        XCTAssertEqual(type("ej", initial: "viet"), "việt")
        XCTAssertEqual(type("a", initial: "tha"), "thâ")
        XCTAssertEqual(type("a", initial: "man"), "mân")         // bỏ dấu tự do: với qua phụ âm cuối
        XCTAssertEqual(type("o", initial: "mới"), "mối")         // móc → mũ như khi gõ liền (lươn + o → luôn)
        XCTAssertEqual(type("d", initial: "d"), "dd")
        // Không phải tiếng Việt sau khi thêm mũ ⇒ gõ tiếp chữ thường.
        XCTAssertEqual(type("e", initial: "the"), "thê")
        XCTAssertEqual(type("o", initial: "blo"), "bloo")
        XCTAssertEqual(type("a", initial: "to"), "toa")          // phím không đặt được mũ
        // Từ tiếng Anh sửa dở vẫn được trả lại ở ranh giới như khi gõ liền.
        XCTAssertEqual(type("od ", initial: "go"), "good ")
        var vni = KeyboardSettings(); vni.vniMode = true
        XCTAssertEqual(type("o", initial: "to", settings: vni), "too")
    }

    func testSeedThenKeepsComposing() {
        XCTAssertEqual(type("sn ", initial: "toa"), "toán ")
    }

    // MARK: Công tắc

    func testToggleOffDisablesBoth() {
        XCTAssertEqual(type("thays ⌫a", settings: off), "tháya")
        XCTAssertEqual(type("hoa ⌫f", settings: off), "hoaf")
        XCTAssertEqual(type("j", initial: "viêt", settings: off), "viêtj")
        XCTAssertEqual(type("s", initial: "toan", settings: off), "toans")
    }

    func testSeedNoTransformIsLiteral() {
        XCTAssertEqual(type("a", initial: "ch"), "cha")
        XCTAssertEqual(type("s", initial: "google"), "googles")
    }

    func testSeedMidWordIsLiteral() {
        let p = MockProxy(); p.text = "vi"; p.textAfter = "et"
        EngineBridge(settings: KeyboardSettings()).letter("s", proxy: p)
        XCTAssertEqual(p.text, "vis")
    }

    func testSeedNilAfterContextTreatedAsEnd() {
        let p = MockProxy(); p.text = "viêt"; p.fakeAfter = .some(nil)
        EngineBridge(settings: KeyboardSettings()).letter("j", proxy: p)
        XCTAssertEqual(p.text, "việt")
    }

    func testSeedSkippedWhenUnknownOrUnsafe() {
        let p = MockProxy(); p.text = "viet"; p.fakeContext = .some(nil)
        EngineBridge(settings: KeyboardSettings()).letter("j", proxy: p)
        XCTAssertEqual(p.text, "vietj")

        let p2 = MockProxy(); p2.text = "viet"; p2.hasSelection = true
        EngineBridge(settings: KeyboardSettings()).letter("j", proxy: p2)
        XCTAssertEqual(p2.text, "vietj")

        let p3 = MockProxy(); p3.text = "viet"
        let b3 = EngineBridge(settings: KeyboardSettings()); b3.passthrough = true
        b3.letter("j", proxy: p3)
        XCTAssertEqual(p3.text, "vietj")

        let p4 = MockProxy(); p4.text = "viet"
        let b4 = EngineBridge(settings: KeyboardSettings()); b4.reachBackAllowed = false
        b4.letter("j", proxy: p4)
        XCTAssertEqual(p4.text, "vietj")

        let p5 = MockProxy(); p5.text = "vie\u{302}t"   // NFD
        EngineBridge(settings: KeyboardSettings()).letter("j", proxy: p5)
        XCTAssertEqual(p5.text, "vie\u{302}tj")
    }

    func testNewWordAfterSpaceUnaffected() {
        XCTAssertEqual(type("viet sao "), "viet sao ")
        XCTAssertEqual(type("ddi "), "đi ")
    }

    func testPureHelpers() {
        XCTAssertEqual(CompositionSync.trailingWord("xin chào"), "chào")
        XCTAssertNil(CompositionSync.trailingWord("xin "))
        XCTAssertNil(CompositionSync.trailingWord(""))
        XCTAssertTrue(CompositionSync.endsWithWord("xin chào", "chào"))
        XCTAssertTrue(CompositionSync.endsWithWord("chào", "chào"))
        XCTAssertFalse(CompositionSync.endsWithWord("xchào", "chào"))
        XCTAssertFalse(CompositionSync.endsWithWord("cha\u{300}o", "chào"))
    }

    // MARK: #209 — phím dấu khi con trỏ GIỮA từ

    /// Con trỏ đặt giữa `word` tại `at`, gõ `keys`; trả (chữ trước con trỏ, chữ sau con trỏ).
    private func midWord(_ word: String, at: Int, _ keys: String, prefix: String = "", suffix: String = "",
                         settings: KeyboardSettings = KeyboardSettings()) -> [String] {
        let p = MockProxy()
        p.text = prefix + String(word.prefix(at)); p.textAfter = String(word.dropFirst(at)) + suffix
        run(keys, on: p, bridge: EngineBridge(settings: settings))
        return [p.text, p.textAfter]
    }

    func testMidWordToneAppliesToWholeWord() {
        XCTAssertEqual(midWord("đau", at: 2, "s"), ["đáu", ""])
        XCTAssertEqual(midWord("đau", at: 1, "s"), ["đáu", ""])
        XCTAssertEqual(midWord("đau", at: 2, "s", prefix: "tôi ", suffix: " lắm"), ["tôi đáu", " lắm"])
        XCTAssertEqual(midWord("đáu", at: 2, "z", suffix: "."), ["đau", "."])     // z gỡ dấu
        XCTAssertEqual(midWord("đáu", at: 2, "j"), ["đạu", ""])                    // đổi dấu
        XCTAssertEqual(midWord("hoa", at: 2, "s"), ["hóa", ""])
    }

    func testMidWordHornMark() {
        var strict = KeyboardSettings(); strict.freeMarking = false
        XCTAssertEqual(midWord("tuong", at: 2, "w"), ["tương", ""])
        XCTAssertEqual(midWord("tuong", at: 2, "w", settings: strict), ["tương", ""])
    }

    func testMidWordCaretGoesToWordEndAndKeepsEditing() {
        XCTAssertEqual(midWord("đau", at: 2, "sj", suffix: " nhé"), ["đạu", " nhé"])
        XCTAssertEqual(midWord("đau", at: 2, "s ", suffix: " nhé"), ["đáu ", " nhé"])
        // phần sau con trỏ dính chữ khác ("đa|unhé" không phải một âm tiết) ⇒ s là chữ thường
        XCTAssertEqual(midWord("đau", at: 2, "s", suffix: "nhé"), ["đas", "unhé"])
    }

    func testMidWordVniDigit() {
        var vni = KeyboardSettings(); vni.vniMode = true
        let p = MockProxy(); p.text = "đa"; p.textAfter = "u"
        XCTAssertTrue(EngineBridge(settings: vni).vniDigit("1", proxy: p))
        XCTAssertEqual([p.text, p.textAfter], ["đáu", ""])
    }

    /// VNI: phím số `digit` với con trỏ giữa `word` tại `at`; trả (đã xử lý, chữ trước, chữ sau con trỏ).
    private func midWordVni(_ word: String, at: Int, _ digit: Character) -> (Bool, [String]) {
        var vni = KeyboardSettings(); vni.vniMode = true
        let p = MockProxy(); p.text = String(word.prefix(at)); p.textAfter = String(word.dropFirst(at))
        let handled = EngineBridge(settings: vni).vniDigit(digit, proxy: p)
        return (handled, [p.text, p.textAfter])
    }

    func testMidWordVniCircumflexAndStroke() {
        XCTAssertEqual(midWordVni("đau", at: 2, "6").1, ["đâu", ""])       // 6 (mũ) giữa từ
        XCTAssertEqual(midWordVni("tien", at: 2, "6").1, ["tiên", ""])
        XCTAssertEqual(midWordVni("dau", at: 2, "9").1, ["đau", ""])       // 9 (đ): từ bắt đầu bằng d
        XCTAssertEqual(midWordVni("dau", at: 1, "9").1, ["đau", ""])
        let noD = midWordVni("đau", at: 2, "9")                            // không có d để gạch ⇒ không sửa
        XCTAssertFalse(noD.0); XCTAssertEqual(noD.1, ["đa", "u"])
        let invalid = midWordVni("bng", at: 1, "6")                        // không phải tiếng Việt
        XCTAssertFalse(invalid.0); XCTAssertEqual(invalid.1, ["b", "ng"])
        // Cuối từ: 6 / 9 vẫn là số như cũ.
        var vni = KeyboardSettings(); vni.vniMode = true
        for d: Character in ["6", "9"] {
            let p = MockProxy(); p.text = "dau"
            XCTAssertFalse(EngineBridge(settings: vni).vniDigit(d, proxy: p))
            XCTAssertEqual(p.text, "dau")
        }
    }

    func testMidWordCircumflexNeedsSameVowelBeforeCaret() {
        XCTAssertEqual(midWord("đau", at: 2, "a"), ["đâu", ""])
        XCTAssertEqual(midWord("tien", at: 3, "e"), ["tiên", ""])
        XCTAssertEqual(midWord("bong", at: 2, "o"), ["bông", ""])
        XCTAssertEqual(midWord("đau", at: 2, "a", prefix: "tôi ", suffix: " nhé"), ["tôi đâu", " nhé"])
        XCTAssertEqual(midWord("ĐAU", at: 2, "A"), ["ĐÂU", ""])
        XCTAssertEqual(midWord("đáu", at: 2, "a"), ["đấu", ""])                  // "á" tính là a
        // Chữ ngay trước con trỏ không phải nguyên âm đó ⇒ chèn chữ như cũ.
        XCTAssertEqual(midWord("hong", at: 2, "a"), ["hoa", "ng"])
        XCTAssertEqual(midWord("đau", at: 1, "a"), ["đa", "au"])
        XCTAssertEqual(midWord("tin", at: 2, "e"), ["tie", "n"])
    }

    func testMidWordCircumflexKeepsEditing() {
        XCTAssertEqual(midWord("đau", at: 2, "as", suffix: " nhé"), ["đấu", " nhé"])
        XCTAssertEqual(midWord("đau", at: 2, "a ", suffix: " nhé"), ["đâu ", " nhé"])
    }

    func testMidWordStrokeOnlyAfterInitialD() {
        XCTAssertEqual(midWord("dau", at: 1, "d"), ["đau", ""])
        XCTAssertEqual(midWord("Dau", at: 1, "D"), ["Đau", ""])
        XCTAssertEqual(midWord("dau", at: 1, "ds"), ["đáu", ""])                 // engine giữ từ, sửa tiếp
        XCTAssertEqual(midWord("dau", at: 1, "d", prefix: "tôi ", suffix: " lắm"), ["tôi đau", " lắm"])
        // Phần trước con trỏ không đúng là "d" ⇒ chèn chữ như cũ.
        XCTAssertEqual(midWord("dung", at: 2, "d"), ["dud", "ng"])
        XCTAssertEqual(midWord("ban", at: 1, "d"), ["bd", "an"])
        // Cuối từ không đổi: "d|" + d vẫn là "dd" (gạch đ cuối từ cần từ ≥ 2 chữ, #169).
        XCTAssertEqual(type("d", initial: "d"), "dd")
    }

    func testMidWordKeyHelper() {
        XCTAssertTrue(EngineBridge.midWordReEditApplies("s", head: "đa"))
        XCTAssertTrue(EngineBridge.midWordReEditApplies("a", head: "đá"))
        XCTAssertTrue(EngineBridge.midWordReEditApplies("A", head: "ĐA"))
        XCTAssertFalse(EngineBridge.midWordReEditApplies("a", head: "đâ"))       // mũ rồi: không tính là a
        XCTAssertFalse(EngineBridge.midWordReEditApplies("a", head: "ho"))
        XCTAssertTrue(EngineBridge.midWordReEditApplies("d", head: "d"))
        XCTAssertFalse(EngineBridge.midWordReEditApplies("d", head: "du"))
        XCTAssertTrue(EngineBridge.midWordReEditApplies("6", head: "b", vni: true))
        XCTAssertTrue(EngineBridge.midWordReEditApplies("9", head: "da", vni: true))
        XCTAssertFalse(EngineBridge.midWordReEditApplies("9", head: "ba", vni: true))
        XCTAssertFalse(EngineBridge.midWordReEditApplies("n", head: "đa"))
    }

    func testMidWordPlainLetterInserts() {
        XCTAssertEqual(midWord("đau", at: 2, "n"), ["đan", "u"])
        XCTAssertEqual(midWord("to", at: 1, "a"), ["ta", "o"])       // a/e/o giữa từ = chữ chèn thêm
    }

    func testMidWordInvalidSyllableIsLiteral() {
        XCTAssertEqual(midWord("vietnam", at: 4, "j"), ["vietj", "nam"])
        XCTAssertEqual(midWord("street", at: 3, "s"), ["strs", "eet"])
        XCTAssertEqual(midWord("đau3", at: 2, "s"), ["đas", "u3"])
        XCTAssertEqual(midWord("gmail.com", at: 3, "s"), ["gmas", "il.com"])
    }

    func testMidWordRespectsExclusions() {
        XCTAssertEqual(midWord("đau", at: 2, "s", settings: off), ["đas", "u"])
        let p = MockProxy(); p.text = "đa"; p.textAfter = "u"; p.canMoveCaret = false
        EngineBridge(settings: KeyboardSettings()).letter("s", proxy: p)
        XCTAssertEqual([p.text, p.textAfter], ["đas", "u"])
        let p2 = MockProxy(); p2.text = "đa"; p2.textAfter = "u"; p2.hasSelection = true
        EngineBridge(settings: KeyboardSettings()).letter("s", proxy: p2)
        XCTAssertEqual(p2.textAfter, "u")
        let p3 = MockProxy(); p3.text = "đa"; p3.textAfter = "u"
        let b3 = EngineBridge(settings: KeyboardSettings()); b3.reachBackAllowed = false
        b3.letter("s", proxy: p3)
        XCTAssertEqual([p3.text, p3.textAfter], ["đas", "u"])
    }

    func testCaretAtWordStartInserts() {
        XCTAssertEqual(midWord("au", at: 0, "s"), ["s", "au"])
    }

    func testEndOfWordToneStillWorks() {
        XCTAssertEqual(midWord("đau", at: 3, "s"), ["đáu", ""])
        XCTAssertEqual(midWord("đau", at: 3, "s", suffix: " nhé"), ["đáu", " nhé"])
    }

    func testLeadingWordHelper() {
        XCTAssertEqual(CompositionSync.leadingWord("u nhé"), "u")
        XCTAssertEqual(CompositionSync.leadingWord("u."), "u")
        XCTAssertNil(CompositionSync.leadingWord(" u"))
        XCTAssertNil(CompositionSync.leadingWord("u3"))
        XCTAssertNil(CompositionSync.leadingWord("il.com"))
        XCTAssertNil(CompositionSync.leadingWord(String(repeating: "a", count: 13)))
    }

    // MARK: Ngữ cảnh tiếng Anh hết ở ⌫ vào chữ đã chốt và ở dòng mới (như macOS, Windows)

    func testEnglishContextEndsAtBackspaceAndNewline() {
        XCTAssertEqual(type("he is "), "he is ")
        XCTAssertEqual(type("he i⌫is "), "he is ")            // ⌫ trong từ đang gõ: ngữ cảnh còn nguyên
        XCTAssertEqual(type("tooi an d⌫⌫s "), "tôi án ")
        let q = MockProxy(); let c = EngineBridge(settings: KeyboardSettings())
        c.boundary("_", proxy: q)                             // "_" gõ nhầm rồi xoá: không còn dính vào đâu
        run("⌫vaf ", on: q, bridge: c)
        XCTAssertEqual(q.text, "và ")
        for before in ["he", "he "] {
            let p = MockProxy(); let b = EngineBridge(settings: KeyboardSettings())
            run(before, on: p, bridge: b)
            b.boundary("\n", proxy: p)
            run("is ", on: p, bridge: b)
            XCTAssertEqual(p.text, before + "\ní ")
        }
    }
}
