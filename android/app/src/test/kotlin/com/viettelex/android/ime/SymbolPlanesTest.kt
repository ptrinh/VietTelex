package com.viettelex.android.ime

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertSame
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * #195 (người dùng Android): "`" không có trên bàn phím; nhiều ký tự lặp giữa các trang ký hiệu (bàn
 * 123 có "," "." cả ở lưới lẫn hàng đáy khi tắt "Hàng đáy kiểu iPhone") trong khi ký tự quen thuộc
 * thiếu; xin thêm bàn số lớn kiểu bàn quay số, phím trên bàn 123 đổi qua lại, NHỚ dạng dùng lần cuối.
 */
class SymbolPlanesTest {
    private val d = 2.625f
    private val W = 411f * d

    private fun cfg(plane: Plane, iphone: Boolean = false, numberRow: Boolean = false, tablet: Boolean = false,
                    split: Boolean = false, big: Boolean = false, kind: InputKind = InputKind.NORMAL,
                    globe: Boolean = false, wDp: Float = 411f, padKey: Boolean = true) =
        LayoutConfig(plane, wDp * d, d * KeyLayout.keyAreaDp(tablet, false, 0, numberRow), d, kind,
            needsGlobe = globe, tablet = tablet, numberRow = numberRow, split = split, iphoneBottomRow = iphone,
            bigNumbers = big, bigPadKey = padKey)

    /** Ký tự gõ được (phím CHAR / PUNCT) của một trang. */
    private fun typed(c: LayoutConfig) =
        KeyLayout.build(c).filter { it.kind == KeyKind.CHAR || it.kind == KeyKind.PUNCT }.map { it.insert }

    private val variants = buildList {
        for (iphone in listOf(false, true)) for (numberRow in listOf(false, true)) for (tablet in listOf(false, true))
            for (split in listOf(false, true)) {
                if (split && tablet) continue
                add(listOf(iphone, numberRow, tablet, split))
            }
    }

    private fun cfgOf(v: List<Boolean>, plane: Plane, big: Boolean = false) =
        cfg(plane, iphone = v[0], numberRow = v[1], tablet = v[2], split = v[3], big = big,
            wDp = if (v[3]) 900f else 411f)

    /**
     * Mỗi ký tự đúng MỘT phím trên một trang (lưới + hàng 3 + hàng đáy), mọi biến thể hàng đáy — trừ
     * "," "." của bàn 123: hàng 3 giữ đủ 5 phím như bàn phím gốc dù hàng đáy cũng có hai dấu đó.
     */
    @Test fun noDuplicateWithinAPage() {
        for (v in variants) for (plane in listOf(Plane.NUMBERS, Plane.SYMBOLS)) for (big in listOf(false, true)) {
            val t = typed(cfgOf(v, plane, big))
            val dup = t.groupingBy { it }.eachCount().filter { it.value > 1 }
            val allowed = if (plane == Plane.NUMBERS && !big) setOf(",", ".") else emptySet()
            assertTrue("$v $plane big=$big lặp: $dup", dup.keys.all { it in allowed } && dup.values.all { it == 2 })
        }
    }

    /** Hai trang 123 / #+= không lặp ký tự (trừ hàng số 1…0 và "," "." hàng đáy — khung chung mọi trang). */
    @Test fun noDuplicateAcrossSymbolPages() {
        for (v in variants) {
            fun grid(p: Plane): Set<String> {
                val bottomTop = KeyLayout.build(cfgOf(v, p)).maxOf { it.top }
                return KeyLayout.build(cfgOf(v, p))
                    .filter { it.kind == KeyKind.CHAR && it.top < bottomTop }
                    .map { it.insert }.filter { it !in KeyLayout.NUM1 || !v[1] }.toSet()
            }
            val n = grid(Plane.NUMBERS); val s = grid(Plane.SYMBOLS)
            assertTrue("$v lặp: ${n intersect s}", (n intersect s).isEmpty())
        }
    }

    /** "`" và bộ ký hiệu chuẩn (₫ cho người Việt) gõ được, mọi biến thể. */
    @Test fun backtickAndStandardSetReachable() {
        val want = listOf("`", "~", "^", "|", "\\", "{", "}", "[", "]", "<", ">", "€", "£", "¥", "₫", "•", "°", "§",
            "$", "%", "&", "@", "#", "*", "+", "=", "_", "-", "/", ":", ";", "(", ")", "\"", "'", "?", "!", ",", ".")
        for (v in variants) {
            val all = (typed(cfgOf(v, Plane.NUMBERS)) + typed(cfgOf(v, Plane.SYMBOLS))).toSet()
            for (ch in want) assertTrue("$v thiếu $ch", ch in all)
        }
        assertEquals(KeyKind.CHAR, KeyLayout.build(cfg(Plane.SYMBOLS)).single { it.insert == "`" }.kind)
    }

    /** Hồi quy 17/12/2026: hàng 3 bàn 123 luôn đủ ". , ? ! '" như bàn phím gốc, hàng đáy kiểu nào cũng vậy. */
    @Test fun numbersThirdRowKeepsFiveKeys() {
        assertEquals(listOf(".", ",", "?", "!", "'"), KeyLayout.thirdChars(true))
        assertEquals(listOf("`", "•", "°", "§", "©"), KeyLayout.thirdChars(false))
        assertEquals(setOf(",", "."), KeyLayout.symbolicBottomPuncts(cfg(Plane.NUMBERS), splitBuilt = false))
        assertTrue(KeyLayout.symbolicBottomPuncts(cfg(Plane.NUMBERS, iphone = true), splitBuilt = false).isEmpty())
        // Tách đôi: hàng đáy luôn có "," "." ⇒ như tắt.
        assertEquals(setOf(",", "."), KeyLayout.symbolicBottomPuncts(cfg(Plane.NUMBERS, iphone = true), splitBuilt = true))
        // Tablet bỏ qua kiểu iPhone.
        assertEquals(setOf(",", "."), KeyLayout.symbolicBottomPuncts(cfg(Plane.NUMBERS, iphone = true, tablet = true), splitBuilt = false))
    }

    // MARK: bàn số lớn

    @Test fun bigPadContents() {
        for (iphone in listOf(false, true)) {
            val keys = KeyLayout.build(cfg(Plane.NUMBERS, iphone = iphone, big = true))
            val chars = keys.filter { it.kind == KeyKind.CHAR }.map { it.insert }
            val sides = if (iphone) listOf(",", ".") else listOf("(", ")")
            assertEquals(listOf("+", "1", "2", "3", "-", "4", "5", "6", "%", "*", "7", "8", "9", "=",
                "/", sides[0], "0", sides[1]), chars)
            assertEquals(KeyLayout.bigPadRows(KeyLayout.symbolicBottomPuncts(cfg(Plane.NUMBERS, iphone = iphone), false))
                .flatten(), chars)
            // ⌫ góc trên-phải, phím về bàn 123 thường góc dưới-phải; hàng đáy có Enter, ABC, phím cách.
            assertEquals(1, keys.count { it.kind == KeyKind.BACKSPACE })
            val back = keys.single { it.kind == KeyKind.MORE }
            assertEquals(KeyLayout.TO_SYMBOL_PAD, back.insert)
            for (k in listOf(KeyKind.RETURN, KeyKind.SPACE, KeyKind.PLANE, KeyKind.EMOJI)) assertEquals(1, keys.count { it.kind == k })
            assertEquals("ABC", keys.single { it.kind == KeyKind.PLANE }.label)
            // Không chồng nhau.
            for (a in keys) for (b in keys) if (a !== b)
                assertFalse("$a ⨯ $b", a.left < b.right - 0.5f && b.left < a.right - 0.5f && a.top < b.bottom - 0.5f && b.top < a.bottom - 0.5f)
        }
    }

    /** Phím số bàn lớn rõ to hơn phím số trang 123 thường (bề ngang ≥ 2×, diện tích ≥ 1.5×). */
    @Test fun bigPadDigitsAreLarger() {
        for (numberRow in listOf(false, true)) {
            val normal = KeyLayout.build(cfg(Plane.NUMBERS, numberRow = numberRow)).first { it.insert == "5" }
            val big = KeyLayout.build(cfg(Plane.NUMBERS, numberRow = numberRow, big = true)).single { it.insert == "5" }
            assertTrue("$numberRow", big.width >= 2f * normal.width)
            assertTrue("$numberRow", big.width * big.height >= 1.5f * normal.width * normal.height)
        }
    }

    /** Hàng đáy bàn lớn = hàng đáy trang 123 thường, mọi biến thể (kiểu iPhone, 🌐, tablet, hàng số). */
    @Test fun bigPadKeepsBottomRow() {
        for (iphone in listOf(false, true)) for (globe in listOf(false, true)) for (tablet in listOf(false, true))
            for (numberRow in listOf(false, true)) {
                fun bottom(big: Boolean): List<String> {
                    val keys = KeyLayout.build(cfg(Plane.NUMBERS, iphone, numberRow, tablet, big = big, globe = globe,
                        wDp = if (tablet) 800f else 411f))
                    val top = keys.maxOf { it.top }
                    return keys.filter { it.top == top }.sortedBy { it.left }.map { it.toString() }
                }
                assertEquals("$iphone $globe $tablet $numberRow", bottom(false), bottom(true))
            }
    }

    /**
     * Tắt "Phím bàn số lớn" (thư góp ý 14/12/2026: phím ▦ làm bấm nhầm): plane 123 không có phím đổi
     * dạng, các phím ký hiệu hàng 3 rộng ra, và dạng bàn lớn đang nhớ cũng không áp dụng.
     */
    @Test fun bigPadKeyCanBeHidden() {
        assertTrue(LayoutConfig(Plane.NUMBERS, 411f, 224f, 1f).bigPadKey)   // mặc định BẬT
        fun thirdRowChars(c: LayoutConfig) = KeyLayout.build(c).filter { it.insert == "?" || it.insert == "!" }
        val on = cfg(Plane.NUMBERS)
        val off = cfg(Plane.NUMBERS, padKey = false)
        assertTrue(KeyLayout.build(on).any { it.insert == KeyLayout.TO_BIG_PAD })
        assertTrue(KeyLayout.build(off).none { it.insert == KeyLayout.TO_BIG_PAD || it.insert == KeyLayout.TO_SYMBOL_PAD })
        assertEquals(typed(on), typed(off))   // không mất ký tự nào
        val wOn = thirdRowChars(on).first().let { it.right - it.left }
        val wOff = thirdRowChars(off).first().let { it.right - it.left }
        assertTrue("phím hàng 3 rộng ra: $wOn → $wOff", wOff > wOn)
        val remembered = cfg(Plane.NUMBERS, big = true, padKey = false)
        assertFalse(KeyLayout.bigPadActive(remembered))
        assertEquals(KeyLayout.build(off).map { it.toString() }, KeyLayout.build(remembered).map { it.toString() })
    }

    /** Ô số / điện thoại (đã có bàn số riêng): không phím đổi dạng, dạng nhớ không áp dụng. */
    @Test fun bigPadOnlyInNormalFields() {
        for (kind in listOf(InputKind.NUMBER, InputKind.PHONE, InputKind.DATETIME)) {
            val c = cfg(Plane.NUMBERS, big = true, kind = kind)
            assertFalse(KeyLayout.bigPadActive(c))
            assertTrue(KeyLayout.build(c).none { it.insert == KeyLayout.TO_BIG_PAD || it.insert == KeyLayout.TO_SYMBOL_PAD })
        }
        // Plane #+= / chữ không đổi dạng.
        for (p in listOf(Plane.SYMBOLS, Plane.LETTERS)) assertFalse(KeyLayout.bigPadActive(cfg(p, big = true)))
        // Tách đôi: bàn lớn dựng đầy bề ngang (không tách).
        val split = cfg(Plane.NUMBERS, split = true, big = true, wDp = 900f)
        assertTrue(KeyLayout.build(split).any { it.insert == KeyLayout.TO_SYMBOL_PAD })
        // Bàn 123 thường (cả tách đôi, một tay, hàng số) có phím sang bàn lớn.
        for (c in listOf(cfg(Plane.NUMBERS), cfg(Plane.NUMBERS, split = true, wDp = 900f), cfg(Plane.NUMBERS, numberRow = true),
                cfg(Plane.NUMBERS).copy(oneHand = OneHandSide.LEFT)))
            assertEquals(1, KeyLayout.build(c).count { it.kind == KeyKind.MORE && it.insert == KeyLayout.TO_BIG_PAD })
    }

    /** Nhớ dạng: chạm phím đổi dạng ⇒ dạng đó; chữ → 123 mở đúng dạng nhớ; phím #+= / 123 không đổi. */
    @Test fun rememberedForm() {
        var remembered = false
        fun open() = KeyLayout.build(cfg(Plane.NUMBERS, big = remembered))
        fun tap(insert: String) { remembered = KeyLayout.bigNumbersAfter(insert, remembered) }
        val first = open()
        assertNull(first.firstOrNull { it.insert == KeyLayout.TO_SYMBOL_PAD })
        tap(first.single { it.insert == KeyLayout.TO_BIG_PAD }.insert)
        assertTrue(remembered)
        // ABC rồi 123 lại: vẫn bàn lớn.
        assertTrue(open().any { it.insert == KeyLayout.TO_SYMBOL_PAD })
        tap("#+="); tap("123")
        assertTrue("đổi 123 ⇄ #+= không đổi dạng nhớ", remembered)
        tap(KeyLayout.TO_SYMBOL_PAD)
        assertFalse(remembered)
        assertTrue(open().any { it.insert == KeyLayout.TO_BIG_PAD })
    }

    /** Số bàn lớn là phím CHAR như trang 123 thường (cùng đường chốt, giữ ra biến thể); chạm trúng phím. */
    @Test fun bigPadKeysUseCharCommitPath() {
        val c = cfg(Plane.NUMBERS, big = true)
        val keys = KeyLayout.build(c)
        for (n in KeyLayout.NUM1) {
            val k = keys.single { it.insert == n }
            assertEquals(KeyKind.CHAR, k.kind)
            assertFalse(k.side)
            assertSame(k, KeyLayout.hit(keys, Plane.NUMBERS, k.centerX, k.centerY, 4f * d, d))
        }
        assertTrue(keys.filter { it.insert in KeyLayout.BIG_LEFT }.all { it.side && it.kind == KeyKind.CHAR })
        assertEquals("Bàn số lớn", KeyA11y.describe(KeyKind.MORE, "", "", KeyLayout.TO_BIG_PAD, false, "return"))
        assertEquals("Số và ký hiệu", KeyA11y.describe(KeyKind.MORE, "!?#", "!?#", KeyLayout.TO_SYMBOL_PAD, false, "return"))
    }
}
