import XCTest
@testable import TelexCore

// Issue #183 (28/11/2026) — gõ tắt phụ âm: f/j/w đầu từ ra ph/gi/qu, g/h/k ngay sau nguyên
// âm ra ng/nh/ch. Tắt mặc định.

private func macEngine(_ on: Bool = true) -> TelexEngine {
    var e = TelexEngine()
    e.freeMarking = true; e.liveSpellCheck = true; e.contextualEnglish = true
    e.collisionPrefersVietnamese = true; e.teencode = false; e.eagerEnglishRestore = true
    e.consonantShorthand = on
    return e
}

private func plainEngine() -> TelexEngine { var e = TelexEngine(); e.consonantShorthand = true; return e }

/// Feed `w` (letters only); return (live composition, commitText at the boundary).
private func liveAndCommit(_ w: String, _ e0: TelexEngine) -> (String, String) {
    var e = e0
    for ch in w { _ = e.feed(ch) }
    let live = e.composed
    let peek = e.peekCommitText(autoRestore: true, boundary: " ")
    let c = e.commitText(autoRestore: true, boundary: " ")
    XCTAssertEqual(peek, c, "\(w): peekCommitText must equal commitText")
    return (live, c)
}

/// Type `s` like a host (replace actions on a screen buffer); "<" is backspace.
private func screen(_ s: String, _ e0: TelexEngine) -> String {
    var e = e0
    var out = ""
    func apply(_ a: TelexAction, _ ch: Character?) {
        switch a {
        case let .replace(bs, ins): out.removeLast(min(bs, out.count)); out += ins
        case .passthrough: if let ch { out.append(ch) } else if !out.isEmpty { out.removeLast() }
        case .none: break
        }
    }
    for ch in s {
        if ch == "<" { apply(e.backspace(), nil) } else { apply(e.feed(ch), ch) }
    }
    return out
}

final class ConsonantShorthandTests: XCTestCase {
    private func check(_ pairs: [(String, String)], _ e: TelexEngine,
                       file: StaticString = #filePath, line: UInt = #line) {
        for (keys, want) in pairs {
            let (live, commit) = liveAndCommit(keys, e)
            XCTAssertEqual(commit, want, "\(keys) (live \(live))", file: file, line: line)
        }
    }

    func testOnsetKeysTypeTheDigraph() {
        check([("fog", "phong"), ("fo", "pho"), ("fowr", "phở"), ("fuwowg", "phương"),
               ("jas", "giá"), ("jf", "gì"), ("jif", "gì"), ("jeets", "giết"), ("jieeg", "giêng"),
               ("jag", "giang"),
               ("was", "quá"), ("wen", "quen"), ("wy", "quy"), ("wuyeen", "quyên"),
               ("wyeenf", "quyền"), ("wag", "quang")], macEngine())
    }

    /// #199: with the shorthand on "wu" must still type ưu (ưu tiên, ưu đãi); a vowel
    /// after it shows the pair was the onset "qu".
    func testWUStaysUuUntilAVowelFollows() {
        check([("wu", "ưu"), ("Wu", "Ưu"), ("WU", "ƯU"), ("wus", "ứu"), ("wuf", "ừu"),
               ("wuy", "quy"), ("wuys", "quý"), ("wua", "qua"), ("wuee", "quê"), ("wuoocs", "quốc"),
               ("Wuy", "Quy"), ("WUY", "QUY"), ("wui", "qui")], macEngine())
        XCTAssertEqual(liveAndCommit("wu", macEngine()).0, "ưu")
        // Simple Telex shows the w as typed; a vowel after "wu" still makes it "qu".
        var simple = macEngine(); simple.simpleTelex = true
        check([("wuyf", "quỳ"), ("wuyeen", "quyên"), ("wua", "qua")], simple)
    }

    func testCodaKeysTypeTheDigraphAfterAVowel() {
        check([("nawg", "năng"), ("tihs", "tính"), ("tish", "tính"), ("thafh", "thành"),
               ("cask", "cách"), ("khoog", "không"), ("thuowg", "thương"),
               ("truowfg", "trường"), ("nghieeg", "nghiêng"), ("ddag", "đang"),
               ("beeh", "bênh"), ("lih", "linh"), ("quyh", "quynh"), ("uwg", "ưng"),
               ("hoag", "hoang"), ("ag", "ang"), ("ah", "anh")], macEngine())
    }

    /// The reporter's own examples, in both engine configurations.
    func testIssue183Examples() {
        for e in [macEngine(), plainEngine()] {
            check([("tihs", "tính"), ("nawg", "năng"), ("thafh", "thành"), ("tw", "tư"),
                   ("thwr", "thử"), ("cask", "cách"), ("fog", "phong")], e)
        }
    }

    func testCapitalsFollowTheKeys() {
        check([("Fo", "Pho"), ("FO", "PHO"), ("FOG", "PHONG"), ("Jas", "Giá"), ("JAS", "GIÁ"),
               ("Was", "Quá"), ("NAWG", "NĂNG"), ("Nawg", "Năng")], macEngine())
    }

    func testOnlyWhereTheRimeIsVietnamese() {
        // -ng / -nh / -ch do not exist after these vowels: the key stays the letter.
        for (keys, live) in [("ok", "ok"), ("ddawsk", "đắk"), ("big", "big"), ("oh", "oh"),
                             ("eh", "eh"), ("owg", "ơg"), ("hojk", "hojk")] {
            XCTAssertEqual(liveAndCommit(keys, macEngine()).0, live, keys)
        }
        // Already spelled out: nothing to expand.
        check([("phong", "phong"), ("tinhs", "tính"), ("cachs", "cách"), ("giaf", "già")], macEngine())
    }

    func testSameKeyAgainTypesTheLetter() {
        check([("ff", "f"), ("ffan", "fan"), ("jj", "j"), ("jjob", "job"), ("ww", "w"),
               ("wwin", "win"), ("bagg", "bag")], macEngine())
        // A doubled letter in the middle of a word is English, not the escape.
        check([("bagger", "bagger"), ("egging", "egging")], macEngine())
    }

    func testEnglishWordsShowAsTyped() {
        // Frozen by live spell-check: the keys come back on screen while typing.
        for w in ["from", "with", "what", "when", "will", "work", "want", "free", "file", "find",
                  "job", "join", "like", "make", "take", "high", "yeah", "think", "back"] {
            let (live, commit) = liveAndCommit(w, macEngine())
            XCTAssertEqual(live, w, "live \(w)")
            XCTAssertEqual(commit, w, "commit \(w)")
        }
        // Valid but uncommon syllable + a known English word: restored at the boundary.
        check([("for", "for"), ("just", "just"), ("first", "first"), ("week", "week"),
               ("feel", "feel"), ("food", "food"), ("look", "look"), ("book", "book"),
               ("f", "f"), ("j", "j")], macEngine())
        // A common syllable stays Vietnamese — the mode is opt-in for exactly this.
        check([("was", "quá"), ("we", "que"), ("way", "quay"), ("fan", "phan"), ("bag", "bang")],
              macEngine())
    }

    func testBackspaceRemovesTheWholeExpansion() {
        XCTAssertEqual(screen("fog<", macEngine()), "pho")
        XCTAssertEqual(screen("fog<<", macEngine()), "ph")
        XCTAssertEqual(screen("fog<<<", macEngine()), "")
        XCTAssertEqual(screen("fog<<<fa", macEngine()), "pha")
        XCTAssertEqual(screen("nawg<", macEngine()), "nă")
        XCTAssertEqual(screen("from<<", macEngine()), "fr")
        XCTAssertEqual(screen("from<<<", macEngine()), "ph")     // "f" alone is "ph" again
        XCTAssertEqual(screen("tihs<n", macEngine()), "tín")
    }

    /// Issue #184: w đứng riêng vẫn là w chuẩn (ư); chỉ khi theo sau là nguyên âm mới là "qu".
    func testLoneWStaysTheStandardW() {
        check([("w", "ư"), ("W", "Ư"), ("wng", "ưng"), ("ws", "ứ"),
               ("wa", "qua"), ("we", "que"), ("wi", "qui"), ("wy", "quy"),
               ("Wa", "Qua"), ("WA", "QUA"), ("wows", "quớ"), ("wans", "quán")], macEngine())
        XCTAssertEqual(liveAndCommit("w", macEngine()).0, "ư")
        XCTAssertEqual(liveAndCommit("wa", macEngine()).0, "qua")
        XCTAssertEqual(screen("wa<", macEngine()), "ư")
        XCTAssertEqual(screen("was<<", macEngine()), "")
        // Simple Telex: w đứng riêng là chữ w.
        var simple = macEngine(); simple.simpleTelex = true
        XCTAssertEqual(liveAndCommit("w", simple).0, "w")
        check([("was", "quá"), ("wen", "quen")], simple)
        // Từ tiếng Anh: w đầu từ hiện lại là w ngay khi từ bị đóng băng.
        for w in ["with", "what", "work", "want", "will"] {
            XCTAssertEqual(liveAndCommit(w, macEngine()).0, w, w)
        }
    }

    /// #188 / #184 (01/12/2026): cờ gõ tắt của từ vừa chốt không được sang từ sau, và phụ âm
    /// cuối gõ tắt vẫn chạy sau w đứng đầu.
    func testLoneWCommitsAndDoesNotLeakIntoTheNextWord() {
        // Chốt: w đứng riêng là "ư", không bị trả về "w".
        XCTAssertEqual(liveAndCommit("w", macEngine()).1, "ư")
        XCTAssertEqual(liveAndCommit("W", macEngine()).1, "Ư")
        // "wg" → ưng (g sau nguyên âm ư), cả lúc gõ lẫn lúc chốt.
        XCTAssertEqual(liveAndCommit("wg", macEngine()).0, "ưng")
        XCTAssertEqual(liveAndCommit("wg", macEngine()).1, "ưng")
        XCTAssertEqual(liveAndCommit("twg", macEngine()).1, "tưng")
        XCTAssertEqual(liveAndCommit("wgs", macEngine()).1, "ứng")
        // Nhiều từ liên tiếp trên CÙNG một engine.
        var e = macEngine()
        var out: [String] = []
        for w in ["w", "toi", "anh", "w", "em", "fa", "w", "wa", "an"] {
            for ch in w { _ = e.feed(ch) }
            out.append(e.commitText(autoRestore: true, boundary: " "))
        }
        XCTAssertEqual(out, ["ư", "toi", "anh", "ư", "em", "pha", "ư", "qua", "an"])
    }

    func testVNI() {
        var e = macEngine(); e.vniMode = true
        check([("fa2", "phà"), ("kih1", "kính"), ("ti1h", "tính"), ("na8g", "năng"), ("ja1", "giá")], e)
    }

    func testOffByDefault() {
        XCTAssertFalse(TelexEngine().consonantShorthand)
        check([("fog", "fog"), ("nawg", "nawg"), ("jas", "jas")], macEngine(false))
        XCTAssertEqual(liveAndCommit("tihs", macEngine(false)).0, "tihs")
    }
}
