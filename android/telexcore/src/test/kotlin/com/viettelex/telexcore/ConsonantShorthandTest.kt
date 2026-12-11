package com.viettelex.telexcore

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Test

// Twin of TelexCore ConsonantShorthandTests.swift (issue #183, 28/11/2026): gõ tắt phụ âm —
// f/j/w đầu từ ra ph/gi/qu, g/h/k ngay sau nguyên âm ra ng/nh/ch. Tắt mặc định.
class ConsonantShorthandTest {

    private fun mac(on: Boolean = true): TelexEngine.() -> Unit = {
        freeMarking = true; liveSpellCheck = true; contextualEnglish = true
        collisionPrefersVietnamese = true; teencode = false; eagerEnglishRestore = true
        consonantShorthand = on
    }
    private val plain: TelexEngine.() -> Unit = { consonantShorthand = true }

    /** (live composition, commitText at a space boundary); peek must agree. */
    private fun liveAndCommit(w: String, cfg: TelexEngine.() -> Unit): Pair<String, String> {
        val e = engineWith(cfg)
        for (ch in w) e.feed(ch)
        val live = e.composed
        val peek = e.peekCommitText(true, ' ')
        val c = e.commitText(true, ' ')
        assertEquals("$w: peekCommitText must equal commitText", peek, c)
        return live to c
    }

    /** Type [s] like a host (actions on a screen buffer); '<' is backspace. */
    private fun screen(s: String, cfg: TelexEngine.() -> Unit): String {
        val e = engineWith(cfg)
        val sb = StringBuilder()
        fun apply(a: TelexAction, ch: Char?) {
            when (a) {
                TelexAction.Passthrough -> if (ch != null) sb.append(ch) else if (sb.isNotEmpty()) sb.setLength(sb.length - 1)
                TelexAction.None -> {}
                is TelexAction.Replace -> { sb.setLength(maxOf(0, sb.length - a.backspaces)); sb.append(a.insert) }
            }
        }
        for (ch in s) if (ch == '<') apply(e.backspace(), null) else apply(e.feed(ch), ch)
        return sb.toString()
    }

    private fun check(pairs: List<Pair<String, String>>, cfg: TelexEngine.() -> Unit) {
        for ((keys, want) in pairs) {
            val (live, commit) = liveAndCommit(keys, cfg)
            assertEquals("$keys (live $live)", want, commit)
        }
    }

    @Test fun onsetKeysTypeTheDigraph() {
        check(listOf("fog" to "phong", "fo" to "pho", "fowr" to "phở", "fuwowg" to "phương",
            "jas" to "giá", "jf" to "gì", "jif" to "gì", "jeets" to "giết", "jieeg" to "giêng",
            "jag" to "giang",
            "was" to "quá", "wen" to "quen", "wy" to "quy", "wuyeen" to "quyên",
            "wyeenf" to "quyền", "wag" to "quang"), mac())
    }

    /** #199: with the shorthand on "wu" must still type ưu; a vowel after it shows the pair was "qu". */
    @Test fun wuStaysUuUntilAVowelFollows() {
        check(listOf("wu" to "ưu", "Wu" to "Ưu", "WU" to "ƯU", "wus" to "ứu", "wuf" to "ừu",
            "wuy" to "quy", "wuys" to "quý", "wua" to "qua", "wuee" to "quê", "wuoocs" to "quốc",
            "Wuy" to "Quy", "WUY" to "QUY", "wui" to "qui"), mac())
    }

    @Test fun codaKeysTypeTheDigraphAfterAVowel() {
        check(listOf("nawg" to "năng", "tihs" to "tính", "tish" to "tính", "thafh" to "thành",
            "cask" to "cách", "khoog" to "không", "thuowg" to "thương",
            "truowfg" to "trường", "nghieeg" to "nghiêng", "ddag" to "đang",
            "beeh" to "bênh", "lih" to "linh", "quyh" to "quynh", "uwg" to "ưng",
            "hoag" to "hoang", "ag" to "ang", "ah" to "anh"), mac())
    }

    /** The reporter's own examples, in both engine configurations. */
    @Test fun issue183Examples() {
        for (cfg in listOf(mac(), plain)) {
            check(listOf("tihs" to "tính", "nawg" to "năng", "thafh" to "thành", "tw" to "tư",
                "thwr" to "thử", "cask" to "cách", "fog" to "phong"), cfg)
        }
    }

    @Test fun capitalsFollowTheKeys() {
        check(listOf("Fo" to "Pho", "FO" to "PHO", "FOG" to "PHONG", "Jas" to "Giá", "JAS" to "GIÁ",
            "Was" to "Quá", "NAWG" to "NĂNG", "Nawg" to "Năng"), mac())
    }

    @Test fun onlyWhereTheRimeIsVietnamese() {
        // -ng / -nh / -ch do not exist after these vowels: the key stays the letter.
        for ((keys, live) in listOf("ok" to "ok", "ddawsk" to "đắk", "big" to "big", "oh" to "oh",
            "eh" to "eh", "owg" to "ơg", "hojk" to "hojk")) {
            assertEquals(keys, live, liveAndCommit(keys, mac()).first)
        }
        // Already spelled out: nothing to expand.
        check(listOf("phong" to "phong", "tinhs" to "tính", "cachs" to "cách", "giaf" to "già"), mac())
    }

    @Test fun sameKeyAgainTypesTheLetter() {
        check(listOf("ff" to "f", "ffan" to "fan", "jj" to "j", "jjob" to "job", "ww" to "w",
            "wwin" to "win", "bagg" to "bag"), mac())
        // A doubled letter in the middle of a word is English, not the escape.
        check(listOf("bagger" to "bagger", "egging" to "egging"), mac())
    }

    @Test fun englishWordsShowAsTyped() {
        // Frozen by live spell-check: the keys come back on screen while typing.
        for (w in listOf("from", "with", "what", "when", "will", "work", "want", "free", "file", "find",
            "job", "join", "like", "make", "take", "high", "yeah", "think", "back")) {
            val (live, commit) = liveAndCommit(w, mac())
            assertEquals("live $w", w, live)
            assertEquals("commit $w", w, commit)
        }
        // Valid but uncommon syllable + a known English word: restored at the boundary.
        check(listOf("for" to "for", "just" to "just", "first" to "first", "week" to "week",
            "feel" to "feel", "food" to "food", "look" to "look", "book" to "book",
            "f" to "f", "j" to "j", "w" to "ư",
            "wng" to "ưng", "wa" to "qua", "Wa" to "Qua", "WA" to "QUA", "wans" to "quán"), mac())   // #184: w đứng riêng vẫn ra ư
        // A common syllable stays Vietnamese — the mode is opt-in for exactly this.
        check(listOf("was" to "quá", "we" to "que", "way" to "quay", "fan" to "phan", "bag" to "bang"), mac())
    }

    /** #188 / #184 (01/12/2026): cờ gõ tắt của từ vừa chốt không sang từ sau; "wg" ra ưng. */
    @Test fun loneWCommitsAndDoesNotLeakIntoTheNextWord() {
        check(listOf("w" to "ư", "W" to "Ư", "wg" to "ưng", "twg" to "tưng", "wgs" to "ứng"), mac())
        assertEquals("ưng", liveAndCommit("wg", mac()).first)
        val e = engineWith(mac())
        val out = listOf("w", "toi", "anh", "w", "em", "fa", "w", "wa", "an").map { w ->
            for (ch in w) e.feed(ch)
            e.commitText(true, ' ')
        }
        assertEquals(listOf("ư", "toi", "anh", "ư", "em", "pha", "ư", "qua", "an"), out)
    }

    @Test fun backspaceRemovesTheWholeExpansion() {
        assertEquals("pho", screen("fog<", mac()))
        assertEquals("ph", screen("fog<<", mac()))
        assertEquals("", screen("fog<<<", mac()))
        assertEquals("pha", screen("fog<<<fa", mac()))
        assertEquals("nă", screen("nawg<", mac()))
        assertEquals("fr", screen("from<<", mac()))
        assertEquals("ph", screen("from<<<", mac()))     // "f" alone is "ph" again
        assertEquals("tín", screen("tihs<n", mac()))
    }

    @Test fun vni() {
        val base = mac()
        val cfg: TelexEngine.() -> Unit = { base(); vniMode = true }
        check(listOf("fa2" to "phà", "kih1" to "kính", "ti1h" to "tính", "na8g" to "năng", "ja1" to "giá"), cfg)
    }

    @Test fun offByDefault() {
        assertFalse(TelexEngine().consonantShorthand)
        check(listOf("fog" to "fog", "nawg" to "nawg", "jas" to "jas"), mac(false))
        assertEquals("tihs", liveAndCommit("tihs", mac(false)).first)
    }
}
