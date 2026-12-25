package com.viettelex.keyboard

import java.text.Normalizer
import kotlin.math.exp
import kotlin.math.ln

/*
 * TouchTarget.kt — CHỌN PHÍM THEO NGỮ CẢNH lúc chạm (thử nghiệm, kiểu iOS "dynamic touch
 * targets"). Song sinh iOS/Keyboard/TouchTarget.swift — sửa ở đây thì sửa y hệt bên kia.
 *
 * Router cũ chọn phím GẦN NHẤT. Ở đây, khi điểm chạm rơi vào VÙNG BIÊN giữa 2 phím, chọn
 * argmax P(điểm | phím) · P(phím | các phím Telex đã gõ trong từ) — P ngữ cảnh lấy từ trie
 * chuỗi phím Telex dựng từ vnlexicon (tần suất). Ràng buộc chống cướp phím:
 *  - điểm trong LÕI phím gần nhất ⇒ luôn phím đó (tâm phím luôn thắng);
 *  - chỉ xét phím kề mà điểm chạm nằm sát (≤ [TouchTargetParams.reach] bề rộng phím);
 *  - chỉ đổi khi log-điểm hơn ≥ [TouchTargetParams.margin];
 *  - chuỗi phím đang gõ không có trong trie (tên riêng, viết tắt, từ Anh lạ…) ⇒ không đổi.
 * Chữ đã chèn KHÔNG bao giờ bị thay: quyết định xảy ra đúng một lần lúc touchDown.
 * Tham số chọn bằng mô phỏng gõ chạm (TouchSimTests — câu Tatoeba giữ lại).
 * Android đọc trie dựng SẴN (asset keyprior.bin, [KeyPriorBlob] — RAM-AUDIT #1); iOS vẫn dựng
 * trong RAM từ lexicon — cùng thuật toán, cùng số (KeyPriorBlobTests chốt asset ≡ [TelexKeyPrior.fromLexicon]).
 */

/** Chuỗi phím Telex cho một âm tiết tiếng Việt (để dựng trie ngữ cảnh). */
object TelexSpell {
    private const val VOWELS = "aeiouy"

    /**
     * Các cách gõ Telex phổ biến của [syllable] (chữ thường) kèm tỉ trọng (tổng 1):
     * dấu thanh ở cuối (0.6) hoặc ngay sau nguyên âm trước phụ âm cuối (0.4); "ươ" gõ
     * "uwow" hoặc "uow". null nếu có ký tự ngoài chữ Việt.
     */
    fun variants(syllable: String): List<Pair<String, Float>>? {
        val d = Normalizer.normalize(syllable.lowercase(), Normalizer.Form.NFD)
        val chars = ArrayList<String>()      // phím cho từng chữ
        var tone = 0.toChar()
        for (ch in d) {
            when (ch.code) {
                0x302 -> { val k = chars.lastOrNull() ?: return null; chars[chars.size - 1] = k + k }
                0x306, 0x31B -> {
                    val k = chars.lastOrNull() ?: return null
                    chars[chars.size - 1] = k + "w"
                }
                0x301 -> tone = 's'
                0x300 -> tone = 'f'
                0x309 -> tone = 'r'
                0x303 -> tone = 'x'
                0x323 -> tone = 'j'
                0x111 -> chars.add("dd")
                in 'a'.code..'z'.code -> chars.add(ch.toString())
                else -> return null
            }
        }
        if (chars.isEmpty()) return null
        var lastVowel = -1
        for (i in chars.indices) if (chars[i][0] in VOWELS && !(chars[i] == "dd")) lastVowel = i
        val cores = ArrayList<List<String>>()
        cores.add(chars)
        for (i in 0 until chars.size - 1) {
            if (chars[i] == "uw" && chars[i + 1] == "ow") {
                cores.add(chars.toMutableList().also { it[i] = "u" })
            }
        }
        val out = ArrayList<Pair<String, Float>>()
        val share = 1f / cores.size
        for (c in cores) {
            val all = c.joinToString("")
            if (tone == 0.toChar()) { out.add(all to share); continue }
            val hasCoda = lastVowel >= 0 && lastVowel < c.size - 1
            if (!hasCoda) { out.add(all + tone to share); continue }
            out.add(all + tone to share * 0.6f)
            val head = c.subList(0, lastVowel + 1).joinToString("")
            val coda = c.subList(lastVowel + 1, c.size).joinToString("")
            out.add(head + tone + coda to share * 0.4f)
        }
        return out
    }
}

/**
 * Trie chuỗi phím a–z, mỗi nút mang tổng trọng số các chuỗi đi qua. Hai cách chứa, CÙNG kết
 * quả: [Builder] (mảng CSR trên heap — test/sweep tham số) và [mapped] (asset keyprior.bin
 * mmap — IME: 0 heap, trang sạch; xem [KeyPriorBlob]).
 */
abstract class KeyTrie {
    abstract val nodeCount: Int

    /** Con của [node] theo phím [key] (0…25), -1 nếu không có. */
    abstract fun child(node: Int, key: Int): Int

    abstract fun weight(node: Int): Float

    /** Nút của chuỗi [raw] (chữ a–z, hoa thường như nhau), -1 nếu không có. */
    fun node(raw: CharSequence): Int {
        var n = 0
        for (ch in raw) {
            val k = ch.lowercaseChar() - 'a'
            if (k !in 0 until 26) return -1
            n = child(n, k)
            if (n < 0) return -1
        }
        return n
    }

    /**
     * Phần trọng số của các chuỗi KẾT THÚC đúng ở [node] (0…1): 1 − Σ con / nút. Chỉ gọi khi chạm rơi
     * vào khe trên phím cách ([SpaceGap]) — không cần bảng "từ trọn" riêng.
     */
    fun endShare(node: Int): Float {
        val w = weight(node)
        if (w <= 0f) return 0f
        var sum = 0f
        for (k in 0 until 26) {
            val c = child(node, k)
            if (c >= 0) sum += weight(c)
        }
        return 1f - sum / w
    }

    /** CSR trên heap (thứ tự nút = thứ tự chèn). */
    private class Arrays(
        val edgeStart: IntArray,   // [node] → dải cạnh; size = nodes + 1
        val edgeKey: ByteArray,    // 0…25, tăng dần trong dải
        val edgeTo: IntArray,
        val weights: FloatArray,
    ) : KeyTrie() {
        override val nodeCount: Int get() = weights.size
        override fun child(node: Int, key: Int): Int {
            for (e in edgeStart[node] until edgeStart[node + 1]) {
                val k = edgeKey[e].toInt()
                if (k == key) return edgeTo[e]
                if (k > key) return -1
            }
            return -1
        }
        override fun weight(node: Int): Float = weights[node]
    }

    /**
     * Trie trên buffer [KeyPriorBlob] (little-endian, đọc absolute ⇒ thread-safe). Nút đánh số
     * BFS nên con của cạnh e là nút e + 1 — khỏi lưu edgeTo.
     */
    private class Mapped(private val b: java.nio.ByteBuffer, override val nodeCount: Int,
                         private val startOff: Int, private val weightOff: Int, private val keyOff: Int) : KeyTrie() {
        override fun child(node: Int, key: Int): Int {
            val end = b.getInt(startOff + 4 * (node + 1))
            var e = b.getInt(startOff + 4 * node)
            while (e < end) {
                val k = b.get(keyOff + e).toInt()
                if (k == key) return e + 1
                if (k > key) return -1
                e++
            }
            return -1
        }
        override fun weight(node: Int): Float = b.getFloat(weightOff + 4 * node)
    }

    class Builder {
        private val children = HashMap<Long, Int>()
        private val weights = ArrayList<Float>().apply { add(0f) }

        fun add(keys: String, w: Float) {
            if (w <= 0f || keys.isEmpty() || keys.any { it !in 'a'..'z' }) return
            var n = 0
            weights[0] = weights[0] + w
            for (ch in keys) {
                val key = n.toLong() * 32 + (ch - 'a')
                var c = children[key]
                if (c == null) { c = weights.size; weights.add(0f); children[key] = c }
                weights[c] = weights[c] + w
                n = c
            }
        }

        fun build(): KeyTrie {
            val n = weights.size
            val edges = children.entries.map { it.key to it.value }.sortedBy { it.first }
            val start = IntArray(n + 1)
            for ((k, _) in edges) start[(k / 32).toInt() + 1]++
            for (i in 0 until n) start[i + 1] += start[i]
            val key = ByteArray(edges.size); val to = IntArray(edges.size)
            for ((i, e) in edges.withIndex()) { key[i] = (e.first % 32).toByte(); to[i] = e.second }
            return Arrays(start, key, to, FloatArray(n) { weights[it] })
        }
    }

    companion object {
        /** Trie đọc tại chỗ từ blob [KeyPriorBlob] (null = sai magic/phiên bản/cỡ). */
        fun mapped(buf: java.nio.ByteBuffer): KeyTrie? {
            val b = buf.duplicate().order(java.nio.ByteOrder.LITTLE_ENDIAN)
            val h = KeyPriorBlob.header(b) ?: return null
            return Mapped(b, h.nodes, KeyPriorBlob.HEADER, KeyPriorBlob.HEADER + 4 * (h.nodes + 1),
                KeyPriorBlob.HEADER + 8 * h.nodes + 4)
        }
    }
}

/**
 * keyprior.bin — trie [TelexKeyPrior] dựng SẴN (sinh bằng `VT_REGEN_KEYPRIOR=1 ./gradlew
 * :keyboard:test --tests '*KeyPriorBlobTests*'`, test parity chặn asset lệch dữ liệu nguồn).
 * Little-endian:
 *   "VTKP" | version u32 | nodes u32 | edges u32 | crc32(vnlexicon ‖ enlexicon ‖ seed) u32 |
 *   lambda f32 | englishShare f32 | 0 u32                                  (32 byte)
 *   edgeStart[nodes + 1] u32 · weight[nodes] f32 · edgeKey[edges] u8
 * Nút đánh số BFS (gốc 0, con theo thứ tự phím) ⇒ cạnh e (xếp theo cha rồi phím) trỏ tới
 * nút e + 1. ~9 byte/nút (63k nút ≈ 570 KB), asset không nén ⇒ mmap.
 */
object KeyPriorBlob {
    const val MAGIC = 0x504B5456 // "VTKP" LE
    const val VERSION = 1
    const val HEADER = 32

    class Header(val nodes: Int, val edges: Int, val inputCrc: Int, val lambda: Float, val englishShare: Float)

    fun header(b: java.nio.ByteBuffer): Header? {
        if (b.capacity() < HEADER || b.getInt(0) != MAGIC || b.getInt(4) != VERSION) return null
        val n = b.getInt(8); val e = b.getInt(12)
        if (n <= 0 || e != n - 1 || b.capacity().toLong() < HEADER + 8L * n + 4 + e) return null
        return Header(n, e, b.getInt(16), b.getFloat(20), b.getFloat(24))
    }

    /** Mã hoá [t] (bất kỳ cách chứa) sang blob — đánh số lại nút theo BFS. */
    fun encode(t: KeyTrie, inputCrc: Int, lambda: Float, englishShare: Float): ByteArray {
        val n = t.nodeCount
        val order = IntArray(n)           // BFS id → nút gốc
        val start = IntArray(n + 1)
        val keys = java.io.ByteArrayOutputStream(n)
        var tail = 1
        for (id in 0 until n) {
            require(id < tail) { "trie không liên thông" }
            val node = order[id]
            start[id] = tail - 1
            for (k in 0 until 26) {
                val c = t.child(node, k)
                if (c >= 0) { order[tail++] = c; keys.write(k) }
            }
        }
        start[n] = tail - 1
        require(tail == n)
        val e = n - 1
        val out = java.nio.ByteBuffer.allocate(HEADER + 8 * n + 4 + e).order(java.nio.ByteOrder.LITTLE_ENDIAN)
        out.putInt(MAGIC).putInt(VERSION).putInt(n).putInt(e).putInt(inputCrc)
            .putFloat(lambda).putFloat(englishShare).putInt(0)
        for (i in 0..n) out.putInt(start[i])
        for (i in 0 until n) out.putFloat(t.weight(order[i]))
        out.put(keys.toByteArray())
        return out.array()
    }

    /** CRC32 các asset nguồn — asset keyprior.bin cũ hơn dữ liệu ⇒ test đỏ, sinh lại. */
    fun inputCrc(): Int {
        val crc = java.util.zip.CRC32()
        for (name in listOf(Keys.ASSET_LEXICON, Keys.ASSET_EN_LEXICON, Keys.ASSET_SEED)) {
            val d = KeyboardData.buffer(name).duplicate(); d.position(0)
            val a = ByteArray(d.remaining()); d.get(a); crc.update(a)
        }
        return crc.value.toInt()
    }
}

/** Tham số chọn phím (GIỮ Y HỆT bản Swift). Đơn vị: bề rộng / cao MẶT phím gần nhất. */
data class TouchTargetParams(
    /** σ Gaussian điểm chạm quanh tâm phím (theo bề rộng / cao phím). */
    val sigmaX: Float,
    val sigmaY: Float,
    /** Lõi phím: điểm cách mép mặt phím > core·bề rộng (cao) ⇒ không bao giờ đổi. */
    val coreX: Float,
    val coreY: Float,
    /** Phím kề chỉ được xét khi điểm cách mặt phím đó ≤ reach·bề rộng. */
    val reach: Float,
    /** Log-điểm phím kề phải hơn phím gần nhất ≥ margin (nat). */
    val margin: Float,
    /** Trộn đều: P = (1-floor)·P_trie + floor/26 — từ lạ không bị ép. */
    val floor: Float,
)

object TouchTarget {
    // σ dò lại 30/10/2026 (TouchSimTests.sigmaSweep, TOUCHSIM_SIGMA=1|test): σy < σx làm tăng lỗi khác hàng
    // (σ theo cao phím đã gồm phím cao hơn rộng); σx 0.33–0.35 bớt lỗi Việt nhưng tăng đổi nhầm + lỗi chat ⇒ giữ 0.30/0.30.
    val DEFAULT = TouchTargetParams(
        sigmaX = 0.30f, sigmaY = 0.30f, coreX = 0.25f, coreY = 0.25f,
        reach = 0.45f, margin = 1.0f, floor = 0.20f,
    )

    /**
     * Chọn phím chữ cho điểm [p] (đã qua [TouchGeometry.keySelectionPoint]) khi router
     * gần-nhất ra [nearest]. [keys] = ký tự từng phím (cùng thứ tự [rects]), [prior] trả
     * P(phím | ngữ cảnh) hoặc null nếu không biết. Trả index phím (== nearest nếu không đổi).
     */
    fun choose(
        p: KPoint, rects: List<KRect>, keys: CharArray, nearest: Int,
        prior: (Char) -> Float?, params: TouchTargetParams = DEFAULT,
    ): Int {
        if (nearest < 0 || nearest >= rects.size) return nearest
        val r = rects[nearest]
        val w = r.right - r.left; val h = r.bottom - r.top
        if (w <= 0f || h <= 0f || nearest >= keys.size || !isLetter(keys[nearest]) || inCore(p, r, params)) return nearest
        val p0 = prior(keys[nearest]) ?: return nearest
        val s0 = score(p, r, w, h, p0, params)
        var best = nearest; var bestS = s0 + params.margin
        val lim = params.reach * w
        for (i in rects.indices) {
            if (i == nearest || i >= keys.size || !isLetter(keys[i])) continue
            val f = rects[i]
            val dx = maxOf(f.left - p.x, 0f, p.x - f.right)
            val dy = maxOf(f.top - p.y, 0f, p.y - f.bottom)
            if (dx > lim || dy > lim) continue
            if (dx * dx + dy * dy > lim * lim) continue
            val pi = prior(keys[i]) ?: continue
            val s = score(p, f, w, h, pi, params)
            if (s > bestS) { best = i; bestS = s }
        }
        return best
    }

    /** Chỉ phím chữ a–z tham gia: "." "," "'"… KHÔNG bao giờ bị đổi sang chữ (hay ngược lại) dù prior nói gì. */
    private fun isLetter(c: Char) = c in 'a'..'z' || c in 'A'..'Z'

    /** [p] trong LÕI mặt phím [r] (cách mọi mép > core) ⇒ phím đó thắng, khỏi tính gì thêm. */
    fun inCore(p: KPoint, r: KRect, params: TouchTargetParams = DEFAULT): Boolean {
        val inX = minOf(p.x - r.left, r.right - p.x)
        val inY = minOf(p.y - r.top, r.bottom - p.y)
        return inX > params.coreX * (r.right - r.left) && inY > params.coreY * (r.bottom - r.top)
    }

    private fun score(p: KPoint, f: KRect, w: Float, h: Float, prior: Float, q: TouchTargetParams): Float {
        val ux = (p.x - (f.left + f.right) / 2) / (q.sigmaX * w)
        val uy = (p.y - (f.top + f.bottom) / 2) / (q.sigmaY * h)
        val pr = (1 - q.floor) * prior + q.floor / 26f
        return -0.5f * (ux * ux + uy * uy) + ln(pr)
    }
}

/**
 * KHE GIỮA HÀNG CHỮ CUỐI VÀ PHÍM CÁCH (26/12/2026). Nhắm phím cách mà chạm hơi cao thì rơi vào khe
 * này và ra một chữ ("anh em" → "anhvem"). Khi từ đang gõ ĐÃ TRỌN và không từ nào đi tiếp bằng chữ
 * mà cú chạm sẽ ra ⇒ cú chạm là DẤU CÁCH. Mọi trường hợp khác giữ nguyên router cũ.
 *  - Chỉ trong KHE: chạm trong khung nhìn thấy của phím chữ luôn ra chữ đó; hai hàng sát nhau ⇒ luật
 *    không bao giờ chạy. Dải = cả khe (đo: SpaceGapTests.experiment).
 *  - Từ trọn / đi tiếp: trie keyprior.bin đang có sẵn trong bộ nhớ, không dữ liệu mới.
 *  - Phím còn có thể là DẤU (Telex x, z…) hay phụ âm cuối của từ bỏ dấu sau ("duo" + c → được) ⇒ vẫn
 *    là chữ.
 * Thuần, không cấp phát; song sinh Swift SpaceGap, vector chung
 * iOS/KeyboardTests/Fixtures/space-gap.txt. Chỗ cho ngữ cảnh câu (từ đứng trước) sau này: thêm tham số
 * vào [endsWord], nơi gọi không đổi.
 */
object SpaceGap {
    enum class Mode { TELEX, VNI, ENGLISH }

    /** Từ một chữ ("a", "z") quá dễ là đầu của viết tắt ⇒ không xét. */
    const val MIN_LETTERS = 2
    /** Chuỗi coi là từ trọn khi ≥ 0.1% trọng số đi qua nút kết thúc ở đó (sai số float ≈ 1e-6). */
    const val MIN_END = 1e-3f

    /** Điểm chạm THÔ: dưới mép phím chữ router chọn, trên mép phím cách, trong bề ngang phím cách. */
    fun contains(x: Float, y: Float, letterBottom: Float, spaceLeft: Float, spaceTop: Float, spaceRight: Float): Boolean =
        y >= letterBottom && y < spaceTop && x >= spaceLeft && x < spaceRight

    /** Từ [raw] (phím thô đang gõ) đã trọn và phím [key] không thể đi tiếp? */
    fun endsWord(raw: CharSequence, key: Char, mode: Mode, trie: KeyTrie): Boolean {
        val k = letter(key)
        if (k < 0 || !has(BOTTOM_ROW, k)) return false
        // Chuỗi phím nén 5 bit mỗi phím (≤ 12 phím trong một Long): không cấp phát.
        var letters = 0L; var nl = 0
        var base = 0L; var nb = 0
        var tone = -1
        for (i in raw.indices) {
            val ch = raw[i]
            val c = letter(ch)
            if (c >= 0) {
                // VNI: chữ trùng phím dấu Telex (as, oo, w…) không phải dấu mà trie lại hiểu là dấu ⇒ bỏ.
                if (mode == Mode.VNI && isTelexOnly(c, letters, nl)) return false
                if (nl >= TelexKeyPrior.MAX_RAW || nb >= TelexKeyPrior.MAX_RAW) return false
                letters = insert(letters, c, nl++)
                base = insert(base, c, nb++)
            } else if (mode == Mode.VNI && ch in '1'..'5') {
                val t = when (ch) { '1' -> S; '2' -> F; '3' -> R; '4' -> X; else -> J }
                if (t == tone || !hasVowel(letters, nl)) return false          // lặp = bỏ dấu
                tone = t
            } else if (mode == Mode.VNI && ch == '0') {
                if (tone < 0) return false
                tone = -1
            } else if (mode == Mode.VNI && ch in '6'..'9') {
                // Phím số VNI → chuỗi Telex; không chắc engine hiểu thế nào ⇒ không đổi gì.
                val pos = markIndex(ch, base, nb)
                if (pos < 0 || nb >= TelexKeyPrior.MAX_RAW) return false
                base = insert(base, if (ch == '6' || ch == '9') at(base, pos) else W, pos + 1)
                nb++
            } else return false
        }
        if (nl < MIN_LETTERS || k == at(letters, nl - 1)) return false           // lặp chữ: "nhaa", nn → ng
        if (mode == Mode.TELEX && has(TONE_MARKS, k)) return false
        var n = 0
        for (i in 0 until nb) {
            n = trie.child(n, at(base, i))
            if (n < 0) return false
        }
        val w = if (tone < 0) n else trie.child(n, tone)
        if (w <= 0 || trie.child(w, k) >= 0 || trie.endShare(w) <= MIN_END) return false
        return mode == Mode.ENGLISH || !has(CODAS, k) || !isOpen(letters, nl)
    }

    // MARK: chữ cái = 0…25

    private const val D = 3; private const val F = 5; private const val J = 9
    private const val R = 17; private const val S = 18; private const val W = 22; private const val X = 23
    private val VOWELS = bits("aeiouy")
    private val TONE_MARKS = bits("sfrxjzw")
    private val DOUBLES = bits("aeod")
    private val CODAS = bits("cmn")
    /** Chỉ hàng chữ cuối kề phím cách; luật phụ âm cuối ([isOpen]) cũng chỉ đủ cho các phím này. */
    private val BOTTOM_ROW = bits("zxcvbnm")

    private fun bits(s: String): Int { var b = 0; for (c in s) b = b or (1 shl (c - 'a')); return b }
    private fun has(set: Int, k: Int) = (set ushr k) and 1 == 1
    private fun letter(c: Char): Int = when (c) { in 'a'..'z' -> c - 'a'; in 'A'..'Z' -> c - 'A'; else -> -1 }

    private fun at(run: Long, i: Int): Int = ((run ushr (5 * i)) and 31).toInt()
    private fun insert(run: Long, k: Int, i: Int): Long {
        val s = 5 * i
        return (run and ((1L shl s) - 1)) or (k.toLong() shl s) or ((run ushr s) shl (s + 5))
    }
    private fun lastIndex(run: Long, n: Int, k: Int): Int {
        var i = n - 1
        while (i >= 0 && at(run, i) != k) i--
        return i
    }
    private fun hasVowel(run: Long, n: Int): Boolean {
        for (i in 0 until n) if (has(VOWELS, at(run, i))) return true
        return false
    }

    /**
     * Âm tiết còn chỗ cho phụ âm cuối (c m n)? Bỏ qua phím dấu; vần đã đóng (ai, ao, iu…) hay đã có phụ
     * âm cuối ⇒ không. Cần vì người bỏ dấu sau gõ "duo" + "c" rồi mới w, j, d — trie không có thứ tự đó.
     */
    private fun isOpen(run: Long, n: Int): Boolean {
        var v1 = -1; var v2 = -1
        for (i in 0 until n) {
            val c = at(run, i)
            if (has(VOWELS, c)) {
                if (c == v2 && has(DOUBLES, c)) continue                         // aa ee oo = mũ
                v1 = v2; v2 = c
            } else if (v2 >= 0) {
                if (has(TONE_MARKS, c) || (c == D && at(run, 0) == D)) continue  // dấu; d thứ hai = đ
                return false
            }
        }
        return when (v2) {
            -1 -> false
            8 -> !(v1 == 0 || v1 == 14 || v1 == 20)                              // ai oi ui
            24 -> v1 != 0                                                        // ay
            14 -> !(v1 == 0 || v1 == 4)                                          // ao eo
            20 -> !(v1 == 0 || v1 == 4 || v1 == 8 || v1 == 14)                   // au eu iu ou
            else -> true
        }
    }

    private fun isTelexOnly(c: Int, run: Long, n: Int): Boolean {
        if (c == W || c == F || c == J || c == 25) return true                   // w f j z
        if (n == 0) return false
        if (c == at(run, n - 1)) return true                                     // aa ee oo dd
        return (c == S || c == R || c == X) && hasVowel(run, n)                  // s r x sau nguyên âm
    }

    /** Vị trí chữ mang dấu của phím số VNI 6 / 7 / 8 / 9 trong [run], -1 = không có / đã mang dấu. */
    private fun markIndex(d: Char, run: Long, n: Int): Int {
        if (d == '9') return if (n > 0 && at(run, 0) == D && !(n > 1 && at(run, 1) == D)) 0 else -1
        val o = lastIndex(run, n, 14)
        val i = when (d) {
            '6' -> maxOf(lastIndex(run, n, 0), lastIndex(run, n, 4), o)
            '7' -> if (o >= 0) o else lastIndex(run, n, 20)
            else -> lastIndex(run, n, 0)
        }
        if (i < 0 || (i > 0 && at(run, i - 1) == at(run, i))) return -1
        if (i + 1 < n && (at(run, i + 1) == at(run, i) || at(run, i + 1) == W)) return -1
        return i
    }
}

/**
 * NGỮ CẢNH CÂU cho chọn phím (26/12/2026): 1–2 từ trước ⇒ từ nào hay đứng kế ("mùa" → xuân, hè, thu…).
 * Dữ liệu = mô hình âm tiết vnlm.bin thanh gợi ý / gõ vuốt ĐÃ nạp, không tệp mới.
 *
 * Trộn hai phân bố TỪ: P(từ) = (1 − SHARE·m)·P_trie(từ) + SHARE·P(từ | từ trước), chỉ [MAX_WORDS] từ kế
 * nặng nhất, m = tổng xác suất của chúng (ngữ cảnh ít chắc ⇒ m nhỏ ⇒ kéo yếu). P(phím | chuỗi đang gõ) suy
 * ra từ phân bố trộn: gõ tới chỗ không từ dự đoán nào khớp ⇒ phần ngữ cảnh = 0 ⇒ ĐÚNG prior trong từ như cũ.
 * Lõi phím, reach, margin, floor của [TouchTarget] giữ nguyên ⇒ ngữ cảnh chỉ nghiêng vùng biên.
 *
 * Soạn một lần mỗi từ (ngoài main — [SentenceContext]) vào bộ đệm cố định; lúc chạm chỉ so số nguyên, không
 * cấp phát, không đọc tệp. Song sinh Swift TouchContext, vector chung Fixtures/touch-context.txt.
 */
class TouchContext {
    // Chuỗi phím gói: phím i ở bit 5i (≤ 12 phím), độ dài ở bit 60–63; trọng số cùng thang với trie.
    private val keys = LongArray(MAX_KEYS)
    private val weights = FloatArray(MAX_KEYS)
    var count = 0; private set
    // Chỗ xếp hạng (dùng lại, không cấp phát mỗi từ).
    private val topId = IntArray(MAX_WORDS)
    private val topScore = FloatArray(MAX_WORDS)

    /** Soạn cho từ kế sau ([prev2], [prev]). false = không biết gì (từ lạ, tiếng Anh…) ⇒ như chưa có ngữ cảnh. */
    fun prepare(prev: String, prev2: String?, lm: SyllableLM, trie: KeyTrie): Boolean {
        count = 0
        val id1 = VNSuggest.lexiconId(prev)
        val ctx = (if (id1 < 0) null else lm.context(if (prev2 == null) -1 else VNSuggest.lexiconId(prev2), id1)) ?: return false
        var n = 0
        ctx.forEachNext { id, pmi ->
            val s = pmi + TelexKeyPrior.LAMBDA * (VNSuggest.freq(id) - 255)
            if (n < MAX_WORDS || s > topScore[n - 1]) {
                var j = if (n < MAX_WORDS) n++ else n - 1
                while (j > 0 && topScore[j - 1] < s) { topScore[j] = topScore[j - 1]; topId[j] = topId[j - 1]; j-- }
                topScore[j] = s; topId[j] = id
            }
        }
        val total = trie.weight(0)
        if (n == 0 || total <= 0f) return false
        var sum = 0f
        for (i in 0 until n) { topScore[i] = exp(topScore[i]); sum += topScore[i] }
        val mass = sum / total; val m = minOf(1f, mass)
        val scale = SHARE * (m / mass) / (1 - SHARE * m)
        for (i in 0 until n) {
            val w = topScore[i] * scale
            spell(topId[i]) { packed, share ->
                if (count < MAX_KEYS) { keys[count] = packed; weights[count] = w * share; count++ }
            }
        }
        return count > 0
    }

    /** Tổng trọng số các chuỗi bắt đầu bằng [len] phím [prefix] (gói như trên, chưa có độ dài). */
    fun weight(prefix: Long, len: Int): Float {
        if (len > TelexKeyPrior.MAX_RAW) return 0f
        val mask = (1L shl (5 * len)) - 1
        var sum = 0f
        for (i in 0 until count) {
            val k = keys[i]
            if ((k and mask) == prefix && (k ushr 60).toInt() >= len) sum += weights[i]
        }
        return sum
    }

    companion object {
        /** Tỉ trọng của ngữ cảnh so với prior trong từ (chọn trên tập dev, docs/DATA-SOURCES.md). */
        const val SHARE = 0.5f
        const val MAX_WORDS = 64
        /** Tối đa 4 cách gõ mỗi từ ([TelexSpell.variants]). */
        const val MAX_KEYS = MAX_WORDS * 4

        /**
         * Các cách gõ của âm tiết [id], = TelexSpell.variants(display(id)) nhưng đọc thẳng từ lexicon, không dựng
         * chuỗi (test chốt trùng nhau trên cả lexicon). [body] (chuỗi gói kèm độ dài, tỉ trọng).
         */
        inline fun spell(id: Int, body: (packed: Long, share: Float) -> Unit) {
            val b = VNLexicon2Data.blob
            val lo = b.offsets[id]; val hi = b.offsets[id + 1]
            var tone = -1; var lastVowel = -1; var horned = -1
            for (i in lo until hi) {
                val c = b.foldedByte(i) - 97; val a = b.attr(i)
                when (a and 7) { 1 -> tone = 18; 2 -> tone = 5; 3 -> tone = 17; 4 -> tone = 23; 5 -> tone = 9 }   // s f r x j
                if (c == 0 || c == 4 || c == 8 || c == 14 || c == 20 || c == 24) lastVowel = i
                if (horned < 0 && i + 1 < hi && c == 20 && a shr 3 == 2 && b.foldedByte(i + 1) - 97 == 14 &&
                    b.attr(i + 1) shr 3 == 2) horned = i                                 // ươ: "uwow" hoặc "uow"
            }
            val hasCoda = lastVowel >= 0 && lastVowel < hi - 1
            val cores = if (horned >= 0) 0.5f else 1f
            for (core in 0 until (if (horned >= 0) 2 else 1))
                for (place in 0 until (if (tone >= 0 && hasCoda) 2 else 1)) {              // dấu cuối từ / ngay sau nguyên âm
                    var v = 0L; var n = 0
                    for (i in lo until hi) {
                        val c = b.foldedByte(i) - 97; val q = b.attr(i) shr 3
                        v = put(v, n++, c)
                        if (q == 1 || q == 3) v = put(v, n++, c) else if (q == 2 && !(core == 1 && i == horned)) v = put(v, n++, 22)
                        if (place == 1 && i == lastVowel) v = put(v, n++, tone)
                    }
                    if (place == 0 && tone >= 0) v = put(v, n++, tone)
                    if (n <= TelexKeyPrior.MAX_RAW)
                        body(v or (n.toLong() shl 60), if (tone >= 0 && hasCoda) cores * (if (place == 0) 0.6f else 0.4f) else cores)
                }
        }

        @PublishedApi internal fun put(v: Long, n: Int, k: Int): Long =
            if (n < TelexKeyPrior.MAX_RAW) v or (k.toLong() shl (5 * n)) else v
    }
}

/**
 * Giữ [TouchContext] khớp với (từ trước, từ trước nữa) của bàn phím. Gọi trên MAIN; chỉ `prepare` chạy ở hàng
 * đợi nền và chỉ khi đó bộ đệm thuộc về nền. Từ trước đổi vì BẤT KỲ lý do gì (ô mới, dời con trỏ, hết câu, ⌫…)
 * ⇒ [current] so lại hai từ, lệch là null ⇒ router như cũ — không nơi nào phải nhớ "xoá ngữ cảnh".
 * [model] gọi ở nền; null = dữ liệu chưa có ⇒ không làm gì. Song sinh Swift SentenceContext.
 */
class SentenceContext(
    private val background: (() -> Unit) -> Unit, private val main: (() -> Unit) -> Unit,
    private val model: () -> Pair<SyllableLM, KeyTrie>?,
) {
    private val buffer = TouchContext()
    private var words: Pair<String, String?>? = null       // bộ đệm đang ứng với
    private var wanted: Pair<String, String?>? = null      // chờ soạn (từ mới tới khi nền đang bận)
    private var busy = false

    /** Vừa sang từ mới sau ([prev2], [prev]): soạn ở nền. [prev] null ⇒ quên. */
    fun update(prev: String?, prev2: String?) {
        if (prev == null) { reset(); return }
        words?.let { if (it.first == prev && it.second == prev2) return }
        words = null
        wanted = prev to prev2
        if (!busy) start()
    }

    private fun start() {
        val w = wanted ?: return
        wanted = null; busy = true
        background {
            val m = model()
            val ok = m != null && buffer.prepare(w.first, w.second, m.first, m.second)
            main {
                busy = false
                if (wanted != null) start() else if (ok && !dropped) words = w
                dropped = false
            }
        }
    }

    /** Bỏ mọi thứ đang giữ (ô mới, ẩn bàn phím). */
    fun reset() { words = null; wanted = null; dropped = busy }
    private var dropped = false                            // lượt đang chạy ở nền không còn cần

    /** Ngữ cảnh dùng được NGAY cho từ sau ([prev2], [prev]), null = chưa xong / lệch / không biết. */
    fun current(prev: String?, prev2: String?): TouchContext? {
        val w = words ?: return null
        return if (!busy && w.first == prev && w.second == prev2) buffer else null
    }
}

/** P(phím kế | chuỗi phím Telex đã gõ trong từ) từ trie tần suất vnlexicon. */
class TelexKeyPrior(val trie: KeyTrie) {
    /**
     * Prior theo kiểu gõ: trie dựng theo chuỗi phím TELEX (ee/aw/dd, s f r x j) — VNI (số là
     * phím dấu) không khớp ⇒ null, router gần-nhất như cũ. iOS: forTyping(_:vniMode:).
     */
    fun forTyping(raw: CharSequence, vniMode: Boolean, context: TouchContext? = null): ((Char) -> Float?)? =
        if (vniMode) null else forRaw(raw, context)

    /**
     * Hàm prior cho router: null nếu [raw] ngoài trie (không biết ⇒ không đổi phím). [context] = ngữ cảnh câu
     * ([TouchContext]), null ⇒ chỉ chuỗi phím trong từ.
     */
    fun forRaw(raw: CharSequence, context: TouchContext? = null): ((Char) -> Float?)? {
        if (raw.length > MAX_RAW) return null
        val n = trie.node(raw)
        if (n < 0) return null
        val total = trie.weight(n)
        if (total <= 0f) return null
        if (context != null && context.count > 0) {
            var prefix = 0L
            for (i in raw.indices) prefix = prefix or ((raw[i].lowercaseChar() - 'a').toLong() shl (5 * i))   // node ≥ 0 ⇒ toàn a–z
            val len = raw.length; val p = prefix
            val added = context.weight(p, len)
            if (added > 0f) {
                val sum = total + added
                return { ch ->
                    val k = ch.lowercaseChar() - 'a'
                    if (k !in 0 until 26) null else {
                        val c = trie.child(n, k)
                        val next = if (len < MAX_RAW) context.weight(p or (k.toLong() shl (5 * len)), len + 1) else 0f
                        ((if (c < 0) 0f else trie.weight(c)) + next) / sum
                    }
                }
            }
        }
        return { ch ->
            val k = ch.lowercaseChar() - 'a'
            if (k !in 0 until 26) null else {
                val c = trie.child(n, k)
                if (c < 0) 0f else trie.weight(c) / total
            }
        }
    }

    companion object {
        const val MAX_RAW = 12
        /** Thang tần suất vnlexicon: byte f ≈ 255·ln(count)/ln(max) ⇒ trọng số exp(λ·f). */
        const val LAMBDA = 0.06f

        /** Tỉ trọng từ tiếng Anh (enlexicon, cùng thang tần suất) so với âm tiết Việt. */
        const val ENGLISH = 0.1f

        /**
         * [syllables]: âm tiết Việt + tần suất vnlexicon (0–255); [english]: từ Anh (cùng thang)
         * nhân [englishShare]; [chat]: từ chat/viết tắt gõ nguyên phím (ko, dc, ok…, cùng thang).
         */
        fun build(
            syllables: Sequence<Pair<String, Int>>, english: Sequence<Pair<String, Int>> = emptySequence(),
            chat: Sequence<Pair<String, Int>> = emptySequence(),
            lambda: Float = LAMBDA, englishShare: Float = ENGLISH,
        ): TelexKeyPrior {
            val b = KeyTrie.Builder()
            for ((s, f) in syllables) {
                val w = exp(lambda * (f - 255)).toFloat()
                for ((keys, share) in TelexSpell.variants(s) ?: continue) b.add(keys, w * share)
            }
            if (englishShare > 0f) for ((word, f) in english) b.add(word, englishShare * exp(lambda * (f - 255)).toFloat())
            for ((word, f) in chat) b.add(word, exp(lambda * (f - 255)).toFloat())
            return TelexKeyPrior(b.build())
        }

        /** Seed chat (log, max 50) → thang vnlexicon. Chỉ từ gõ nguyên phím a–z (ko, dc, ok, haha…). */
        fun chatWords(seed: Map<String, Int>): Sequence<Pair<String, Int>> =
            seed.asSequence().filter { (w, _) -> w.isNotEmpty() && w.all { it in 'a'..'z' } }
                .map { (w, c) -> w to (c * 51 / 10).coerceIn(0, 255) }

        /** Dựng từ vnlexicon + enlexicon + seed chat — vài chục ms, gọi ngoài main thread. */
        fun fromLexicon(lambda: Float = LAMBDA, englishShare: Float = ENGLISH): TelexKeyPrior {
            // Chỉ mục riêng (không giữ SwipeEnglish.lexicon khi tắt gõ vuốt).
            val en = try { SwipeEnglish.parse(KeyboardData.buffer(Keys.ASSET_EN_LEXICON)) } catch (e: Exception) { null }
                ?: SwipeEnglish.EMPTY
            val seed = try { SeedData.unigrams } catch (e: Exception) { emptyMap() }
            return build(
                (0 until VNLexicon2Data.count).asSequence().map { VNSuggest.display(it) to VNSuggest.freq(it) },
                (0 until en.count).asSequence().map { en.word(it) to en.freq(it) },
                chatWords(seed).filter { !VNSuggest.contains(it.first) }, lambda, englishShare,
            )
        }

        /**
         * Trie dựng sẵn trong asset [Keys.ASSET_KEY_PRIOR] (mmap: 0 heap, không rác) — null nếu
         * thiếu/hỏng hoặc sinh với tham số khác mặc định (khi đó [warmUp] dựng như cũ).
         */
        fun fromAsset(): TelexKeyPrior? = try {
            val b = KeyboardData.buffer(Keys.ASSET_KEY_PRIOR)
            val h = KeyPriorBlob.header(b)
            if (h == null || h.lambda != LAMBDA || h.englishShare != ENGLISH) null
            else KeyTrie.mapped(b)?.let { TelexKeyPrior(it) }
        } catch (e: Exception) { null }

        @Volatile private var cached: TelexKeyPrior? = null
        /** Bảng dùng chung; null tới khi [warmUp] xong (router coi như tắt). */
        val sharedIfReady: TelexKeyPrior? get() = cached
        /** Asset mmap (vài µs); asset thiếu ⇒ dựng từ lexicon (~31 MB rác, gọi ngoài main). */
        fun warmUp(): TelexKeyPrior = cached ?: synchronized(this) {
            cached ?: (fromAsset() ?: fromLexicon()).also { cached = it }
        }
        /** Tắt tính năng: bỏ tham chiếu (trang mmap sạch, kernel tự thu); [warmUp] mở lại khi cần. */
        fun release() { cached = null }
    }
}
