package com.viettelex.android.ime

import com.viettelex.keyboard.KPoint
import com.viettelex.keyboard.KRect
import com.viettelex.keyboard.SpaceGap
import com.viettelex.keyboard.TouchTarget

/**
 * Chọn phím theo ngữ cảnh (thử nghiệm) cho plane chữ — logic ở keyboard/TouchTarget.kt
 * (song sinh iOS). Router gần-nhất ra [hit]; chạm trong lõi phím ⇒ giữ ngay (0 alloc),
 * vùng biên ⇒ TouchTarget.choose với prior của từ đang gõ. Vài µs, không IPC.
 */
internal object SmartTouch {
    /** [x], [py]: điểm chọn phím (đã dời yOffset như KeyLayout.hit). */
    fun refine(keys: List<LaidKey>, hit: LaidKey, x: Float, py: Float, prior: ((Char) -> Float?)?): LaidKey {
        if (prior == null || hit.kind != KeyKind.LETTER || hit.label.length != 1) return hit
        val p = KPoint(x, py)
        if (TouchTarget.inCore(p, KRect(hit.left, hit.top, hit.right, hit.bottom))) return hit
        val letters = ArrayList<LaidKey>(32)
        for (k in keys) if (k.kind == KeyKind.LETTER && k.label.length == 1) letters.add(k)
        val idx = letters.indexOf(hit)
        if (idx < 0) return hit
        val rects = letters.map { KRect(it.left, it.top, it.right, it.bottom) }
        val chars = CharArray(letters.size) { letters[it].label[0] }
        return letters[TouchTarget.choose(p, rects, chars, idx, prior)]
    }

    /**
     * Khe giữa hàng chữ cuối và phím cách ([SpaceGap]): router ra phím chữ [hit] ⇒ trả phím cách khi
     * điểm chạm THÔ ([x], [y]) nằm trong khe và [ends] (từ đang gõ đã trọn, phím này không đi tiếp
     * được). Ngoài khe: một phép so. Không cấp phát.
     */
    fun spaceInGap(keys: List<LaidKey>, hit: LaidKey, x: Float, y: Float, ends: (Char) -> Boolean): LaidKey? {
        if (y < hit.bottom || hit.kind != KeyKind.LETTER || hit.label.length != 1) return null
        for (i in keys.indices) {
            val s = keys[i]
            if (s.kind == KeyKind.SPACE && SpaceGap.contains(x, y, hit.bottom, s.left, s.top, s.right))
                return if (ends(hit.label[0])) s else null
        }
        return null
    }
}
