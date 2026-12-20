import XCTest
@testable import TelexCore

// Issue #211 (Android 1.6.46): typing "sắp" fast, the tone key landed on "a" (the a/s gap):
// "s a a p w a" showed "sâp" (aa → â, w → ă, a → â again) and the space restored the raw
// keys "saapwa", wiping every mark. Both marks on one a/o (doubler AND w) + a stop coda with
// no tone now keep the screen; a single mark / English spelling restores as before. The
// Kotlin (android/telexcore MissingStopToneTest.kt) and C++ (windows/engine/tests
// unit_tests.cpp) ports carry the same cases.

private func macEngine() -> TelexEngine {
    var e = TelexEngine()
    e.freeMarking = true; e.liveSpellCheck = true; e.contextualEnglish = true
    e.collisionPrefersVietnamese = true; e.teencode = false; e.eagerEnglishRestore = true
    return e
}

/// iOS/Android keyboard defaults (telex-simple) — the reporter's engine.
private func mobileEngine() -> TelexEngine {
    var e = TelexEngine()
    e.simpleTelex = true; e.freeMarking = true; e.modernTone = true; e.liveSpellCheck = true
    e.contextualEnglish = true
    return e
}

private func liveSpellDefaults() -> TelexEngine { var e = TelexEngine(); e.liveSpellCheck = true; return e }

/// (name, engine, free marking) — marks typed after the coda ("saap" + w) need free marking.
private func engines() -> [(String, TelexEngine, Bool)] { [
    ("mac", macEngine(), true), ("defaults", TelexEngine(), false),
    ("defaults+liveSpell", liveSpellDefaults(), false), ("mobile", mobileEngine(), true),
] }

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

final class MissingStopToneTests: XCTestCase {

    func testRemarkedVowelMissingToneKeepsScreen() {
        let adjacent = [("sawap", "sâp"), ("saawp", "săp"), ("chaawc", "chăc")]
        let afterCoda = [("saapwa", "sâp"), ("saapw", "săp"), ("sapaw", "săp"), ("sapwa", "sâp")]
        for (name, e, free) in engines() {
            for (keys, want) in adjacent + (free ? afterCoda : []) {
                let (live, commit) = liveAndCommit(keys, e)
                XCTAssertEqual(live, want, "\(name) \(keys) live")
                XCTAssertEqual(commit, want, "\(name) \(keys) commit")
            }
        }
    }

    func testSingleMarkAndEnglishStillRestore() {
        let raw = ["saap", "sawp", "keep", "meet", "root", "boot", "deep", "quawt", "quatw", "lawt", "towt"]
        for (name, e, free) in engines() {
            for w in raw { XCTAssertEqual(liveAndCommit(w, e).1, w, "\(name) \(w) restores") }
            // With the tone key the word composes as always.
            XCTAssertEqual(liveAndCommit("sawps", e).1, "sắp", name)
            if free {
                XCTAssertEqual(liveAndCommit("saapws", e).1, "sắp", name)
                XCTAssertEqual(liveAndCommit("saapwas", e).1, "sấp", name)
            }
        }
    }
}
