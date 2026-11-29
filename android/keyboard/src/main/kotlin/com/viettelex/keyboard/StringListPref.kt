package com.viettelex.keyboard

import java.text.BreakIterator

/**
 * Danh sách chuỗi ngắn do người dùng tự nhập, lưu dưới dạng MỘT chuỗi JSON mảng
 * (`["★","→"]`) để sao lưu / đồng bộ chép nguyên như các setting chuỗi khác.
 * Dùng cho: ký tự của tôi trong bảng emoji ([CustomSymbols]) và các ngôn ngữ dịch chọn nhanh
 * ([TranslateLangs.extraTargets]). Song sinh iOS Shared/StringListPref.swift — cùng luật.
 */
object StringListPref {
    /** Độ dài tính theo ký tự người dùng thấy (grapheme — như Swift `String.count`): 👨‍👩‍👧 = 1. */
    fun length(s: String): Int {
        val it = BreakIterator.getCharacterInstance()
        it.setText(s)
        var n = 0
        while (it.next() != BreakIterator.DONE) n++
        return n
    }

    /** Bỏ khoảng trắng hai đầu, bỏ mục rỗng / trùng / quá dài, cắt còn [maxItems] mục đầu. */
    fun clean(items: List<String>, maxItems: Int, maxLength: Int): List<String> {
        val seen = HashSet<String>()
        val out = ArrayList<String>()
        for (raw in items) {
            if (out.size >= maxItems) break
            val s = raw.trim()
            if (s.isEmpty() || length(s) > maxLength || !seen.add(s)) continue
            out.add(s)
        }
        return out
    }

    private fun parseArray(json: String?): List<*>? =
        json?.let { try { MiniJson.parse(it) as? List<*> } catch (e: IllegalArgumentException) { null } }

    /** Chuỗi lưu → danh sách đã làm sạch; null / hỏng ⇒ rỗng. */
    fun decode(json: String?, maxItems: Int, maxLength: Int): List<String> =
        clean(parseArray(json)?.filterIsInstance<String>() ?: emptyList(), maxItems, maxLength)

    /** Danh sách → chuỗi lưu chuẩn (đã làm sạch). */
    fun encode(items: List<String>, maxItems: Int, maxLength: Int): String =
        MiniJson.write(clean(items, maxItems, maxLength), pretty = false)

    /** Chuẩn hoá chuỗi nhận từ sao lưu / đồng bộ; null = không phải mảng JSON. */
    fun normalize(json: String, maxItems: Int, maxLength: Int): String? {
        parseArray(json) ?: return null
        return encode(decode(json, maxItems, maxLength), maxItems, maxLength)
    }
}

/**
 * "Ký tự của tôi": emoji / ký tự đặc biệt / kaomoji người dùng tự thêm, hiện thành nhóm đầu
 * của tab ký tự đặc biệt trong bảng emoji. Có trong sao lưu. Song sinh iOS `CustomSymbols`.
 */
object CustomSymbols {
    const val KEY = Keys.CUSTOM_SYMBOLS
    const val MAX_ITEMS = 60
    const val MAX_LENGTH = 40

    fun load(raw: String?): List<String> = StringListPref.decode(raw, MAX_ITEMS, MAX_LENGTH)
    fun encode(items: List<String>): String = StringListPref.encode(items, MAX_ITEMS, MAX_LENGTH)

    /** Thêm [text] vào CUỐI danh sách; null nếu rỗng / quá dài / đã có / đầy. */
    fun adding(text: String, items: List<String>): List<String>? {
        val out = StringListPref.clean(items + text, MAX_ITEMS, MAX_LENGTH)
        return if (out.size > items.size) out else null
    }

    /** Đổi chỗ mục [from] sang vị trí [to] (ngoài phạm vi ⇒ giữ nguyên). */
    fun moving(items: List<String>, from: Int, to: Int): List<String> {
        if (from !in items.indices || to !in items.indices || from == to) return items
        return items.toMutableList().apply { add(to, removeAt(from)) }
    }

    /** Nhóm của tab ký tự đặc biệt: "Của tôi" đứng ĐẦU khi danh sách có mục, rồi các nhóm sẵn có. */
    fun groups(mine: List<String>, base: List<EmojiData.KaomojiGroup>): List<EmojiData.KaomojiGroup> =
        if (mine.isEmpty()) base else listOf(EmojiData.KaomojiGroup(tr("Của tôi"), mine)) + base
}
