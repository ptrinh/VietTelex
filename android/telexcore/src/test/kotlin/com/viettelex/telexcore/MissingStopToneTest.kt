package com.viettelex.telexcore

import org.junit.Assert.assertEquals
import org.junit.Test

// Issue #211 (Android 1.6.46): typing "sắp" fast, the tone key landed on "a" (the a/s gap):
// "s a a p w a" showed "sâp" (aa → â, w → ă, a → â again) and the space restored the raw
// keys "saapwa", wiping every mark. Both marks on one a/o (doubler AND w) + a stop coda with
// no tone now keep the screen; a single mark / English spelling restores as before.
// Twin of TelexCore MissingStopToneTests.swift and windows/engine/tests unit_tests.cpp.
class MissingStopToneTest {

    private val mac: TelexEngine.() -> Unit = {
        freeMarking = true; liveSpellCheck = true; contextualEnglish = true
        collisionPrefersVietnamese = true; teencode = false; eagerEnglishRestore = true
    }
    /** Android/iOS keyboard defaults (telex-simple) — the reporter's engine. */
    private val mobile: TelexEngine.() -> Unit = {
        simpleTelex = true; freeMarking = true; modernTone = true; liveSpellCheck = true
        contextualEnglish = true
    }
    private val engines: List<Pair<String, TelexEngine.() -> Unit>> = listOf(
        "mac" to mac, "defaults" to {}, "defaults+liveSpell" to { liveSpellCheck = true }, "mobile" to mobile,
    )

    private fun liveAndCommit(w: String, cfg: TelexEngine.() -> Unit): Pair<String, String> {
        val e = engineWith(cfg)
        for (ch in w) e.feed(ch)
        val live = e.composed
        val peek = e.peekCommitText(true, ' ')
        val c = e.commitText(true, ' ')
        assertEquals("$w: peek ≠ commit", peek, c)
        return live to c
    }

    /** Marks typed after the coda ("saap" + w) need free marking (Mac + mobile defaults). */
    private val freeMarking = setOf("mac", "mobile")

    @Test fun testRemarkedVowelMissingToneKeepsScreen() {
        val adjacent = listOf("sawap" to "sâp", "saawp" to "săp", "chaawc" to "chăc")
        val afterCoda = listOf("saapwa" to "sâp", "saapw" to "săp", "sapaw" to "săp", "sapwa" to "sâp")
        for ((name, cfg) in engines) for ((keys, want) in adjacent + (if (name in freeMarking) afterCoda else emptyList())) {
            val (live, commit) = liveAndCommit(keys, cfg)
            assertEquals("$name $keys live", want, live)
            assertEquals("$name $keys commit", want, commit)
        }
    }

    @Test fun testSingleMarkAndEnglishStillRestore() {
        val raw = listOf("saap", "sawp", "keep", "meet", "root", "boot", "deep", "quawt", "quatw", "lawt", "towt")
        for ((name, cfg) in engines) {
            for (w in raw) assertEquals("$name $w restores", w, liveAndCommit(w, cfg).second)
            // With the tone key the word composes as always.
            assertEquals(name, "sắp", liveAndCommit("sawps", cfg).second)
            if (name in freeMarking) {
                assertEquals(name, "sắp", liveAndCommit("saapws", cfg).second)
                assertEquals(name, "sấp", liveAndCommit("saapwas", cfg).second)
            }
        }
    }
}
