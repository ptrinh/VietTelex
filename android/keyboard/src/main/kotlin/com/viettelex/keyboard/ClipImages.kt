package com.viettelex.keyboard

/**
 * Ảnh trong clipboard (#193 mục 4) — luật thuần, không I/O. IME lo đọc URI / ghi file / chèn.
 *
 * - Lịch sử clipboard giữ ảnh dưới dạng mục có khoá [key] (`img:<tên file>`) — cùng
 *   [ClipboardHistory.Item] với chữ ⇒ ghim / xoá / hạn / "Xoá hết" dùng chung một luồng. Byte
 *   ảnh chép vào thư mục riêng của app ([DIR]) vì quyền đọc URI của clip chỉ tạm thời.
 * - Trần: [MAX_IMAGES] ảnh trong lịch sử, mỗi ảnh ≤ [MAX_BYTES] (quá ⇒ giải mã thu nhỏ cạnh dài
 *   ≤ [MAX_SIDE] rồi nén lại; vẫn quá ⇒ bỏ).
 * - Không quyền mới: chỉ ảnh ĐANG nằm trong clipboard, không quét thư viện ảnh.
 */
object ClipImages {
    /** Số ảnh tối đa trong lịch sử (mục ghim tính cả). */
    const val MAX_IMAGES = 5
    /** Trần byte mỗi ảnh lưu. */
    const val MAX_BYTES = 2L * 1024 * 1024
    /** Cạnh dài tối đa khi phải thu nhỏ. */
    const val MAX_SIDE = 2048
    /** Thư mục (trong filesDir) chứa ảnh của lịch sử — FileProvider path "clip". */
    const val DIR = "clip-images"
    /** Thư mục (trong cacheDir) chứa bản chép tạm khi dán ảnh lúc lịch sử TẮT — chỉ một file. */
    const val PASTE_DIR = "clip-paste"
    /** Tiền tố khoá mục ảnh (Private Use — không thể là chữ người dùng copy thật). */
    const val KEY_PREFIX = "img:"
    /** Mục ảnh mới chép mà chưa vào lịch sử được giữ khỏi bị dọn trong chừng này (ms). */
    const val PENDING_GRACE_MS = 60_000L

    private val SAFE_NAME = Regex("[0-9a-f]{8,64}\\.(png|jpg|webp|gif)")

    fun key(name: String): String = KEY_PREFIX + name

    /** Tên file của mục ảnh; null nếu là mục chữ (hoặc tên lạ — không bao giờ ra ngoài thư mục). */
    fun nameOf(key: String): String? =
        if (key.startsWith(KEY_PREFIX)) key.substring(KEY_PREFIX.length).takeIf { isSafeName(it) } else null

    fun isImageKey(key: String): Boolean = key.startsWith(KEY_PREFIX)

    fun isSafeName(name: String): Boolean = SAFE_NAME.matches(name)

    /** Đuôi file giữ nguyên được (chép thẳng byte gốc); null = phải giải mã + nén lại. */
    fun extFor(mime: String?): String? = when (mime?.lowercase()) {
        "image/png" -> "png"
        "image/jpeg", "image/jpg" -> "jpg"
        "image/webp" -> "webp"
        "image/gif" -> "gif"
        else -> null
    }

    fun mimeFor(name: String): String = when (name.substringAfterLast('.', "")) {
        "png" -> "image/png"
        "gif" -> "image/gif"
        "webp" -> "image/webp"
        else -> "image/jpeg"
    }

    /** Tên file theo hash nội dung — cùng ảnh copy hai lần ⇒ một mục (đưa lên đầu). */
    fun fileName(hashHex: String, ext: String): String = hashHex.lowercase().take(32) + "." + ext

    /** Chép thẳng byte gốc khi định dạng giữ được và kích thước ≤ trần. */
    fun keepRaw(mime: String?, size: Long): Boolean = extFor(mime) != null && size in 1..MAX_BYTES

    /**
     * inSampleSize (luỹ thừa 2) nhỏ nhất để ảnh [w]×[h] giải mã ra vừa hộp [maxW]×[maxH] — không
     * cần scale thêm, RAM giải mã có trần. Kích thước lạ ⇒ 1.
     */
    fun sampleSize(w: Int, h: Int, maxW: Int, maxH: Int): Int {
        if (w <= 0 || h <= 0 || maxW <= 0 || maxH <= 0) return 1
        var s = 1
        while ((w + s - 1) / s > maxW || (h + s - 1) / s > maxH) s *= 2
        return s
    }

    /**
     * File trong thư mục ảnh cần xoá: không được lịch sử tham chiếu ([referenced]) và không phải
     * ảnh vừa chép còn chờ vào lịch sử ([pending] tên → lúc chép, trong [PENDING_GRACE_MS]).
     * File tạm (".tmp") cũ hơn hạn chờ cũng dọn.
     */
    fun orphans(files: Collection<String>, referenced: Set<String>, pending: Map<String, Long>, now: Long): List<String> =
        files.filter { f ->
            if (f in referenced) return@filter false
            val at = pending[f]
            if (at != null && now - at < PENDING_GRACE_MS) return@filter false
            true
        }

    /** Cách chèn ảnh vào ô đang gõ. */
    enum class Route {
        /** Ô khai báo nhận ảnh (EditorInfo contentMimeTypes) ⇒ commitContent. */
        COMMIT,
        /** Không nhận ảnh qua commitContent ⇒ lệnh Dán của chính ô (app tự đọc clipboard). */
        PASTE_MENU,
        /** Không cách nào ⇒ báo trên dải gợi ý. */
        NONE,
    }

    /** [accepted] = EditorInfoCompat.getContentMimeTypes; [hasConnection] = có InputConnection. */
    fun route(accepted: Array<String>?, mime: String, hasConnection: Boolean): Route = when {
        !hasConnection -> Route.NONE
        accepts(accepted, mime) -> Route.COMMIT
        else -> Route.PASTE_MENU
    }

    /** Một mẫu trong [accepted] khớp [mime] (hỗ trợ mẫu đại diện "image/…", "…/…") — như ClipDescription.compareMimeTypes. */
    fun accepts(accepted: Array<String>?, mime: String): Boolean =
        accepted?.any { mimeMatches(it, mime) } == true

    fun mimeMatches(pattern: String, mime: String): Boolean {
        val p = pattern.lowercase().split('/', limit = 2)
        val m = mime.lowercase().split('/', limit = 2)
        if (p.size != 2 || m.size != 2) return false
        return (p[0] == "*" || p[0] == m[0]) && (p[1] == "*" || p[1] == m[1])
    }
}
