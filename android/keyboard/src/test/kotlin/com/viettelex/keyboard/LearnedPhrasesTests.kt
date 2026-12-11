package com.viettelex.keyboard

import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** Cụm tự học theo thói quen gõ (#191, [LearnedPhrases]) — song sinh iOS LearnedPhrasesTests.swift (cùng ca). */
class LearnedPhrasesTests {
    @After fun tearDown() = SeedPairs.setForTest(null)

    /** Mô hình trong bộ nhớ, mọi từ coi như có trong từ điển; [say] gõ một câu [times] lần. */
    private fun model() = UserLangModel().apply { isKnownWord = { true } }
    private fun UserLangModel.say(sentence: String, times: Int = 1) {
        repeat(times) {
            var p1: String? = null; var p2: String? = null
            for (w in sentence.split(" ")) { record(w, p1, p2); p2 = p1; p1 = w }
        }
    }
    private fun phrases(m: UserLangModel, vararg heads: String, limit: Int = 3, seed: Map<String, Int> = emptyMap(),
                        allowed: (String, String?, String?) -> Boolean = { _, _, _ -> true }) =
        LearnedPhrases.build(heads.toList(), m.learnedSource(seed), limit, allowed = allowed).map { it.text }

    @Test fun pairTypedOftenBecomesPhrase() {
        val m = model()
        m.say("học sinh", 2)
        assertEquals(emptyList<String>(), phrases(m, "học"))          // 2 lần: chưa đủ MIN_PAIR
        m.say("học sinh")
        assertEquals(listOf("học sinh"), phrases(m, "học"))
        assertEquals(emptyList<String>(), phrases(m, "sinh"))         // không có gì sau "sinh"
        assertEquals(emptyList<String>(), phrases(m, "học", limit = 0))
    }

    /** Đầu cụm đi với đủ thứ ⇒ không cặp nào đủ phần (MIN_SHARE); cặp trội thì có. */
    @Test fun shareFiltersFreeCombinations() {
        val m = model()
        for (w in listOf("một", "hai", "ba", "bốn", "năm", "sáu")) m.say("có $w", 3)
        assertEquals(emptyList<String>(), phrases(m, "có"))           // mỗi cặp 3/18 < 20%
        m.say("có thể", 9)
        assertEquals(listOf("có thể"), phrases(m, "có"))              // 9/27
    }

    /** Nối dài theo bộ ba tới MAX_PARTS; nhánh ít gặp so với mắt xích trước thì dừng. */
    @Test fun extendsAlongTrigrams() {
        val m = model()
        m.say("cảm ơn bạn nhiều lắm nhé", 4)
        assertEquals(listOf("cảm ơn bạn nhiều"), phrases(m, "cảm"))   // 4 âm tiết là trần
        val k = model()
        k.say("cảm ơn", 20); k.say("cảm ơn bạn", 3)
        assertEquals(listOf("cảm ơn"), phrases(k, "cảm"))             // 3 < 50% của 23
        val r = model()
        r.say("ha ha ha ha", 5)
        assertEquals(emptyList<String>(), phrases(r, "ha"))           // từ lặp không thành cụm
    }

    /** Hai nhánh sau cùng một đầu: nhiều lần hơn đứng trước; tối đa NEXT_PER_HEAD mỗi đầu. */
    @Test fun ranksByCountAcrossHeads() {
        val m = model()
        m.say("công ty", 6); m.say("công việc", 4); m.say("công nghệ", 3); m.say("cộng đồng", 5)
        assertEquals(listOf("công ty", "cộng đồng", "công việc"), phrases(m, "công", "cộng"))
        assertEquals(listOf("công ty"), phrases(m, "công", "cộng", limit = 1))
    }

    /** Phần seed của cặp từ không tính là thói quen của người dùng. */
    @Test fun seedCountsAreNotHabits() {
        val m = model()
        m.seedIfEmpty(mapOf("có" to 40, "thể" to 30), listOf(Triple("có", "thể", 50)))
        val seed = mapOf(SeedPairs.key("có", "thể") to 50)
        assertEquals(emptyList<String>(), phrases(m, "có", seed = seed))
        m.say("có thể", 3)
        assertEquals(listOf("có thể"), phrases(m, "có", seed = seed))
    }

    /** Từ ngoài từ điển phải đủ ngưỡng gợi ý; lọc nhạy cảm áp cho từng âm tiết. */
    @Test fun unknownAndFilteredWords() {
        val m = UserLangModel().apply { isKnownWord = { it != "zyx" } }
        m.say("anh zyx", 2); m.say("anh zyx")                          // "zyx" đủ 3 lần ⇒ gợi ý được
        assertEquals(listOf("anh zyx"), phrases(m, "anh"))
        assertEquals(emptyList<String>(), phrases(m, "anh") { w, _, _ -> w != "zyx" })
        val k = model(); k.say("cảm ơn bạn", 4)
        assertEquals(listOf("cảm ơn"), phrases(k, "cảm") { w, _, _ -> w != "bạn" })   // âm tiết nối bị lọc ⇒ dừng
    }

    @Test fun headsAndCombine() {
        assertEquals(listOf("cong", "công", "cộng", "cống"),
            LearnedPhrases.heads("Cong", listOf("công", "cộng", "Công", "cống", "cồng")))
        fun p(t: String, s: Double) = PhraseSuggest.Phrase(t.split(" "), s)
        val fixed = listOf(p("công ty", 20.0), p("công nghệ", 18.0))
        assertEquals(fixed, LearnedPhrases.combine(emptyList(), fixed, 1))
        assertEquals(listOf("công việc", "công ty"),
            LearnedPhrases.combine(listOf(p("công việc", 4.0), p("công ty", 3.0)), fixed, 2).map { it.text })
        assertEquals(listOf("công việc", "công ty", "công nghệ"),
            LearnedPhrases.combine(listOf(p("công việc", 4.0)), fixed, 3).map { it.text })
    }

    @Test fun seedPairsLoadOnce() {
        var loads = 0
        SeedPairs.setForTest(null)
        assertTrue(SeedPairs.ifLoaded == null)
        repeat(2) { SeedPairs.warm { loads++; SeedData.Seed(emptyMap(), listOf(Triple("có", "thể", 50))) } }
        assertEquals(1, loads)
        assertEquals(50, SeedPairs.ifLoaded!![SeedPairs.key("có", "thể")])
    }
}
