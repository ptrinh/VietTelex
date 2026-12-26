package com.viettelex.telexcore

import org.junit.Assert.assertEquals
import org.junit.Test

// Issue #225: "f" for "ph" ("fá" = phá, "fải" = phải) is a teencode onset in VNI only — its
// tone keys are digits, so no English word reaches a toned "f…" syllable. In Telex the tone
// keys are letters and the common English "fair" would turn into "fải".
// Twin of TelexCore TeencodeTests.testVniTeencodeFOnsetSwitches and windows/engine/tests
// unit_tests.cpp; the plain cases are in SwiftPortedTests.testVniTeencodeFOnset.
class TeencodeFOnsetTest {

    private fun commit(keys: String, vni: Boolean, teen: Boolean, spell: Boolean): String {
        val e = engineWith { vniMode = vni; freeMarking = true; liveSpellCheck = spell; teencode = teen }
        for (ch in keys) e.feed(ch)
        return e.commitText(true)
    }

    @Test fun teencodeOffKeepsRawKeys() {
        for (spell in listOf(true, false)) {
            assertEquals("fa1", commit("fa1", vni = true, teen = false, spell = spell))
            assertEquals("fai3", commit("fai3", vni = true, teen = false, spell = spell))
        }
    }

    /** The report: with "check spelling" off, "fá" showed and the space put "fa1" back. */
    @Test fun teencodeOnKeepsTheWordAtTheBoundary() {
        for (spell in listOf(true, false)) {
            assertEquals("fá", commit("fa1", vni = true, teen = true, spell = spell))
            assertEquals("fải", commit("fai3", vni = true, teen = true, spell = spell))
        }
    }

    @Test fun telexIsUnchanged() {
        for (w in listOf("fas", "fair", "for", "fix")) assertEquals(w, commit(w, vni = false, teen = true, spell = true))
    }
}
