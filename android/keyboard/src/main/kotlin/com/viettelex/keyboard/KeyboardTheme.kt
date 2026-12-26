package com.viettelex.keyboard

import kotlin.math.pow

/*
 * Theme bàn phím — MỌI token màu ở một chỗ (ARGB Int thuần, không phụ thuộc Android
 * để test JVM). Bảng màu y hệt iOS (iOS/Keyboard/KeyboardTheme.swift) — sửa màu thì
 * sửa cả hai. Vẽ phím vẫn phẳng: không bóng, không blur runtime.
 */

/** Tiện ích màu ARGB + tương phản WCAG 2.x. */
object ThemeColor {
    fun argb(a: Int, r: Int, g: Int, b: Int) = (a shl 24) or (r shl 16) or (g shl 8) or b
    fun rgb(hex: Int) = hex or (0xFF shl 24)
    fun alpha(c: Int) = (c ushr 24) and 0xFF
    fun red(c: Int) = (c shr 16) and 0xFF
    fun green(c: Int) = (c shr 8) and 0xFF
    fun blue(c: Int) = c and 0xFF
    fun withAlpha(c: Int, a: Float): Int =
        argb((alpha(c) * a).toInt().coerceIn(0, 255), red(c), green(c), blue(c))

    const val WHITE = -0x1          // 0xFFFFFFFF
    const val BLACK = -0x1000000    // 0xFF000000

    /** Trộn [fg] (có alpha) lên nền [bg] (coi như đục) → màu đục. */
    fun over(fg: Int, bg: Int): Int {
        val a = alpha(fg) / 255f
        fun ch(f: Int, b: Int) = (f * a + b * (1 - a) + 0.5f).toInt().coerceIn(0, 255)
        return argb(255, ch(red(fg), red(bg)), ch(green(fg), green(bg)), ch(blue(fg), blue(bg)))
    }

    fun luminance(c: Int): Double {
        fun ch(v: Int): Double { val s = v / 255.0; return if (s <= 0.03928) s / 12.92 else ((s + 0.055) / 1.055).pow(2.4) }
        return 0.2126 * ch(red(c)) + 0.7152 * ch(green(c)) + 0.0722 * ch(blue(c))
    }

    /** Tỉ lệ tương phản WCAG (1…21), bỏ qua alpha. */
    fun contrast(x: Int, y: Int): Double {
        val a = luminance(x); val b = luminance(y)
        return (maxOf(a, b) + 0.05) / (minOf(a, b) + 0.05)
    }
}

/** Bộ token đã giải (theo sáng/tối + ảnh nền). */
data class ThemePalette(
    /** Nền bàn phím; [bgBottom] ≠ null ⇒ gradient dọc (Kính giả lập — Android không có backdrop mờ). */
    val bg: Int,
    val bgBottom: Int? = null,
    val keyFill: Int,
    /** Phím chức năng (Android: nền riêng như bàn phím Android gốc). */
    val specialFill: Int,
    val ink: Int,
    val trail: Int,
    val balloon: Int,
    val popup: Int,
    val action: Int,
    val actionInk: Int,
    val chip: Int,
    /** Viền phím 1dp (tương phản cao / kính) — stroke thường, không offscreen. */
    val keyBorder: Int? = null,
    val isDark: Boolean,
    /** true ⇒ nền là ảnh nền (IME vẽ bitmap + lớp phủ thay cho [bg]). */
    val wallpaper: Boolean = false,
    /** Chữ/icon trên phím (ĐỤC) sau độ trong suốt phím; null = [ink]. Balloon/popup giữ [ink]. */
    val keyLabel: Int? = null,
    /** Alpha chữ/icon trên phím (độ trong suốt ký tự) — IME nhân vào alpha lúc vẽ. */
    val labelAlpha: Float = 1f,
    /**
     * Hệ số alpha bề mặt PHÍM theo độ trong suốt phím (1 = như cũ). KHÔNG áp cho ảnh nền —
     * ảnh nền có độ tối/mờ riêng ([wallpaperLayer]).
     */
    val surfaceAlpha: Float = 1f,
    /** Chữ trên phím do người dùng chọn ([KeyStyle]) — độ trong suốt không đổi sang đen/trắng. */
    val keyLabelPinned: Boolean = false,
    /**
     * Nền phím chức năng + phím cách khi theme tô riêng (Xanh lá); null = như cũ ([specialFill] cho
     * phím chức năng, [keyFill] cho phím cách). Cùng ý nghĩa iOS `functionFill`.
     */
    val functionFill: Int? = null,
    /** Chữ/icon phím chức năng (ĐỤC; alpha theo [labelAlpha] lúc vẽ) — null = [keyInk]. Trắng hồng. */
    val functionInk: Int? = null,
    /** Hoạ tiết nền (tim / hoa) vẽ MỘT lần ở nền IME — null = nền phẳng. */
    val decoration: ThemeDecoration? = null,
    /**
     * Người dùng chọn "Màu nhấn" ([KeyStyle.accentColor]) ⇒ ⇧ bật/Caps tô [action] +
     * [actionInk] (mặc định: Caps tô [chip]). Cùng ý nghĩa iOS `accentShift`.
     */
    val accentShift: Boolean = false,
    /**
     * Chữ/icon thanh gợi ý + bảng emoji/clipboard khi KHÁC chữ phím (theme nền tối phím sáng — Piano); null = như
     * cũ (theo chữ phím). Cùng ý nghĩa iOS `barInk` (ThemeSpec.palette đặt khi chữ không đọc được trên nền).
     */
    val barInk: Int? = null,
    /** Tông vùng không phải phím (thanh điều hướng, …) khi khác [isDark]; null = [isDark]. iOS `surfaceDark`. */
    val surfaceDark: Boolean? = null,
    /**
     * Viền phím cầu vồng (Gaming RGB, slot "borderFx":"rainbow"): MỘT lớp gradient che bằng viền mọi phím
     * (ime/RainbowBorderView) — chỉ trượt màu khi đang gõ, nghỉ thì đứng yên. iOS `rainbowBorder` cùng ý nghĩa.
     */
    val rainbowBorder: Boolean = false,
    /**
     * Viền phím gradient TĨNH + dải cực quang mép trên (theme AI, slot "borderFx":"aurora" — [AuroraFx]): cùng lớp viền
     * với cầu vồng (ime/RainbowBorderView chế độ tĩnh) + dải vẽ một lần trong nền; 0 chi phí mỗi phím. iOS `auroraBorder`.
     */
    val auroraBorder: Boolean = false,
    /**
     * Theme "Ảo giác" (slot "borderFx":"hueflow" — [HueFlow]): viền phím cầu vồng (cùng lớp viền, chạy chậm) + lớp nền đổi
     * sắc CHẬM khi đang gõ (một vòng 12 s ở tốc độ đầy) + gợn sóng màu đồng tâm khi gõ dồn. Nghỉ ⇒ dừng dần rồi 0 khung
     * hình. iOS `hueFlow` cùng ý nghĩa.
     */
    val hueFlow: Boolean = false,
    /**
     * Lỗ thoát âm trên phím cách (Ghi-ta, slot "spaceDeco":"soundhole"): hình tròn tối + hai vành hoa văn vẽ cùng
     * nền phím cách (Canvas, hình học [Soundhole]) — 0 chi phí mỗi phím. iOS `spaceSoundhole` cùng ý nghĩa.
     */
    val spaceSoundhole: Boolean = false,
    /** Ký hiệu mờ ở góc trên phải (theme Cung hoàng đạo: ♈…♓ dạng chữ) — vẽ một lần ở nền IME; null = không. iOS `cornerGlyph`. */
    val cornerGlyph: String? = null,
    /** Màu dải viền "aurora" thay [AuroraFx] (theme Tự hào: sọc cờ chia đều) — null = mặc định. iOS `auroraColors`. */
    val auroraColors: List<Int>? = null,
) {
    val keyInk: Int get() = keyLabel ?: ink
    /** Nền phím chức năng (⇧ ⌫ 123 🌐 😊…). */
    val fnFill: Int get() = functionFill ?: specialFill
    /** Nền phím cách. */
    val spaceFill: Int get() = functionFill ?: keyFill
    val fnInk: Int get() = functionInk ?: keyInk

    /** Lớp phủ ảnh nền: đen cho theme tối, trắng cho theme sáng. */
    val wallpaperOverlay: Int get() = if (isDark) ThemeColor.BLACK else ThemeColor.WHITE

    /**
     * Cách vẽ ảnh nền (mô hình vẽ thuần — IME + bản xem trước dùng chung): ảnh luôn ĐỤC, lớp phủ
     * theo "Độ tối lớp phủ". Độ trong suốt phím KHÔNG làm mất ảnh nền (bug 100% trước đây: ảnh +
     * lớp phủ nhân surfaceAlpha ⇒ 0 ⇒ ảnh biến mất).
     */
    fun wallpaperLayer(dim: Int): WallpaperLayer =
        WallpaperLayer(1f, ThemeColor.withAlpha(wallpaperOverlay, dim.coerceIn(0, 80) / 100f))

    /**
     * Có ảnh nền: phím hơi trong để ảnh lộ ra. Độ trong chọn sao cho chữ ≥ 4.5:1 (AA)
     * kể cả trên ảnh TỆ NHẤT (trắng dưới theme tối, đen dưới theme sáng), lớp phủ 0%.
     */
    fun overWallpaper(): ThemePalette {
        val worst = if (isDark) ThemeColor.WHITE else ThemeColor.BLACK
        fun legible(base: Int, label: Int = ink): Int {
            val translucent = ThemeColor.alpha(base) < 255
            val solid = if (translucent) (if (isDark) ThemeColor.BLACK else ThemeColor.WHITE) else base
            var a = if (translucent) 0.5f else WALLPAPER_KEY_ALPHA
            while (a < 1f && ThemeColor.contrast(label, ThemeColor.over(ThemeColor.withAlpha(solid, a), worst)) < 4.5) a += 0.05f
            return ThemeColor.withAlpha(solid, a.coerceAtMost(1f))
        }
        // Thanh gợi ý nằm trên lớp phủ ảnh (tông theo isDark) ⇒ chữ riêng của thanh (Piano) đổi cho đọc được.
        val bar = barInk?.let { KeyboardTransparency.readable(it, wallpaperOverlay) }
        return copy(keyFill = legible(keyFill), specialFill = legible(specialFill), functionFill = functionFill?.let { legible(it, functionInk ?: ink) },
            bgBottom = null, wallpaper = true, decoration = null, barInk = bar,
            surfaceDark = if (bar != null && bar != barInk) isDark else surfaceDark)
    }

    companion object { const val WALLPAPER_KEY_ALPHA = 0.8f }
}

/** Ảnh nền: alpha bitmap + màu lớp phủ (ARGB). */
data class WallpaperLayer(val imageAlpha: Float, val overlay: Int)

/**
 * Độ trong suốt (Cài đặt → Giao diện), hai thanh độc lập 0…100% — y hệt iOS
 * (KeyboardTransparency trong iOS/Keyboard/KeyboardTheme.swift):
 * - phím: nền phím + viền (+ nền theme khi KHÔNG có ảnh nền); 100% = phím vô hình, chỉ còn chữ.
 *   Ảnh nền luôn giữ nguyên (đã có độ tối/mờ riêng).
 * - ký tự: chữ/icon/nhãn phụ trên phím; 100% = phím trơn không chữ.
 * Áp bằng alpha của MÀU lúc dựng theme — không alpha nhóm, 0 chi phí mỗi phím.
 */
object KeyboardTransparency {
    /** Chữ phím ≥ 18sp = "chữ lớn" WCAG → 3:1; dưới ngưỡng mới đổi sang đen/trắng. */
    const val MIN_LABEL_CONTRAST = 3.0

    fun clamp(v: Int) = v.coerceIn(0, 100)
    /** 0% → 1 (như cũ), 100% → 0. */
    fun alpha(pct: Int) = 1f - clamp(pct) / 100f

    /**
     * Thứ lộ ra sau cửa sổ IME trong suốt: cửa sổ app (nền windowBackground — thường
     * trắng / tối Material). Không đo được từ IME → ước lượng theo sáng/tối hệ thống.
     */
    fun systemBackdrop(dark: Boolean) = if (dark) ThemeColor.rgb(0x121212) else ThemeColor.rgb(0xFFFFFF)

    /**
     * Nền bàn phím có lộ cửa sổ app phía sau không (#137) — tức kết quả TUỲ APP: chỉ app vẽ nội dung dưới
     * bàn phím (trình duyệt, app adjustPan / edge-to-edge) mới thấy nội dung xuyên qua; phần lớn app co
     * lại (adjustResize) nên phía sau chỉ là nền trơn của app (trắng/đen) ⇒ bàn phím chỉ nhạt đi.
     * Ảnh nền (ảnh tự đặt hoặc ảnh nền theme) luôn đục ⇒ [keyboard] chỉ đụng phím, giống nhau ở mọi app.
     * Cài đặt dùng để hiện lời giải thích đúng lúc.
     */
    fun revealsHostApp(keyboard: Int, opaqueBackdrop: Boolean): Boolean = clamp(keyboard) > 0 && !opaqueBackdrop

    /** Giữ [ink] nếu còn đọc được trên [bg]; không thì đen/trắng (cái tương phản hơn). */
    fun readable(ink: Int, bg: Int): Int {
        val c = ThemeColor
        if (c.contrast(ink, bg) >= MIN_LABEL_CONTRAST) return ink
        val alt = if (c.contrast(c.WHITE, bg) >= c.contrast(c.BLACK, bg)) c.WHITE else c.BLACK
        return if (c.contrast(alt, bg) > c.contrast(ink, bg)) alt else ink
    }
}

fun ThemePalette.withTransparency(keyboard: Int, labels: Int, systemDark: Boolean): ThemePalette {
    val t = KeyboardTransparency
    val k = t.clamp(keyboard); val l = t.clamp(labels)
    if (k == 0 && l == 0) return this
    var p = copy(labelAlpha = t.alpha(l))
    if (k > 0) {
        val s = t.alpha(k)
        val c = ThemeColor
        fun f(x: Int) = c.withAlpha(x, s)
        p = p.copy(bg = f(bg), bgBottom = bgBottom?.let(::f), keyFill = f(keyFill), specialFill = f(specialFill),
            action = f(action), chip = f(chip), keyBorder = keyBorder?.let(::f), surfaceAlpha = s,
            functionFill = functionFill?.let(::f), decoration = decoration?.let { it.copy(color = f(it.color)) })
        // Nền thật sau chữ ≈ lớp nền mới trên cửa sổ app. Ảnh nền vẫn hiện nguyên ⇒ ước lượng
        // bằng tông lớp phủ (tối cho theme tối, sáng cho theme sáng).
        val sys = t.systemBackdrop(systemDark)
        val behind = c.over(if (wallpaper) wallpaperOverlay else p.bg, sys)
        val label = if (keyLabelPinned) ink else t.readable(ink, c.over(p.keyFill, behind))
        val fnInk = if (keyLabelPinned) functionInk else functionInk?.let { t.readable(it, c.over(p.fnFill, behind)) }
        val bar = barInk?.let { t.readable(it, behind) }
        p = p.copy(keyLabel = label, functionInk = fnInk, actionInk = t.readable(actionInk, c.over(p.action, behind)),
            isDark = if (label != ink) c.luminance(label) > 0.5 else isDark, barInk = bar,
            surfaceDark = if (bar != null) c.luminance(bar) > 0.5 else surfaceDark)
    }
    return p
}

/**
 * Nền chip thanh gợi ý (thẻ Dán "Nội dung vừa copy", chip số clipboard, pill Khôi phục / Hoàn tác) khi vẽ
 * với độ mờ [opacity] (hoạt ảnh thu gọn, nhấn): NHÂN vào alpha gốc của [ThemePalette.chip], không ghi đè.
 * Bug 19/10/2026 (Android, theme tối): StripView đặt `paint.alpha = 255` ⇒ chip bán trong (Kính tối =
 * trắng 30%, chip sau độ trong suốt phím) thành trắng ĐẶC, chữ trắng trên đó biến mất.
 */
fun ThemePalette.chipFill(opacity: Float = 1f): Int = ThemeColor.withAlpha(chip, opacity.coerceIn(0f, 1f))

/**
 * Chữ / icon trên chip thanh gợi ý: [ThemePalette.keyInk] nếu đọc được (≥ 3:1) trên chip đã trộn lên nền
 * bar; không thì đen/trắng — tuỳ chỉnh màu chữ/phím đổi chữ nhưng không đổi chip.
 */
fun ThemePalette.chipInk(systemDark: Boolean): Int {
    val c = ThemeColor
    val behind = c.over(if (wallpaper) wallpaperOverlay else bg, KeyboardTransparency.systemBackdrop(systemDark))
    return KeyboardTransparency.readable(keyInk, c.over(chipFill(), behind))
}

enum class KeyboardTheme(val id: String, val viTitle: String, val isPlus: Boolean) {
    SYSTEM("system", "Hệ thống", false),
    OLED("oled", "Tối OLED", false),
    /** Trợ năng → luôn miễn phí. */
    CONTRAST("contrast", "Tương phản cao", false),
    PEACH("peach", "Hồng đào", true),
    MINT("mint", "Bạc hà", true),
    SKY("sky", "Trời xanh", true),
    LAVENDER("lavender", "Oải hương", true),
    GLASS("glass", "Kính", true),
    // Bộ 10/2026 (gợi ý từ các theme cộng đồng được thích nhất — thiết kế riêng, không dùng tài sản
    // của ai, không nhân vật có thương hiệu). id = giá trị lưu, trùng rawValue iOS.
    BLACK_HEART("blackHeart", "Tim đen", true),
    GREEN_FLORAL("greenFloral", "Hoa xanh", true),
    SAGE("sage", "Xanh lá", true),
    // "Trắng hồng" (pureWhite, 1.5.12) đã bỏ 10/2026: chỉ là Hệ thống + màu nhấn hồng ⇒ chuyển sang
    // Hệ thống + Màu nhấn D6336C ([KeyStyleStore.migrate]). Id lạ / đã bỏ luôn về Hệ thống ([of]).
    NEON("neon", "Neon", true),
    PINK("pink", "Hồng", true),
    // Lễ / mùa (10/2026, hình vẽ vector tự thiết kế) — id trùng iOS.
    TET("tet", "Tết", true), // l10n-key
    TET_MAI("tetMai", "Tết mai vàng", true), // l10n-key
    XMAS("xmas", "Giáng sinh", true), // l10n-key
    XMAS_SNOW("xmasSnow", "Giáng sinh tuyết", true), // l10n-key
    PIANO("piano", "Piano", true), // l10n-key
    // Sen Việt (19/10/2026): hồng sen + xanh lá sen, motif hoa sen, âm đàn tranh — id trùng iOS.
    SEN("sen", "Sen Việt", true), // l10n-key
    // Bộ đủ món 10/2026 (màu + trang trí + hiệu ứng + âm) — id trùng iOS.
    TYPEWRITER("typewriter", "Máy chữ cổ", true), // l10n-key
    RGB("rgb", "Gaming RGB", true), // l10n-key
    SPACE("space", "Vũ trụ", true), // l10n-key
    // Bộ đủ món 10/2026 (màu + hoạ tiết + hiệu ứng + âm) — id trùng iOS.
    TRUNG_THU("trungthu", "Trung Thu", true), // l10n-key
    VALENTINE("valentine", "Valentine", true), // l10n-key
    HALLOWEEN("halloween", "Halloween", true), // l10n-key
    // Bộ đủ món 10/2026: Ghi-ta (mặt đàn gỗ mật ong, phím gỗ hồng sắc, dây đàn + khảm, lỗ thoát âm trên phím cách,
    // âm ghi-ta mộc + hiệu ứng rung dây) — id trùng iOS.
    GUITAR("guitar", "Ghi-ta", true), // l10n-key
    // Trò chơi khi gõ 10/2026: Đập chuột (bãi cỏ + phím hang đất; "game":"mole" — [MoleGame]). Id trùng iOS.
    MOLE("mole", "Đập chuột", true), // l10n-key
    // Xám trung tính (issue #137, 30/10/2026): miễn phí, kiểu bàn phím Android gốc xám — cho người không thích tím Material You của
    // Hệ thống. Theo sáng/tối hệ thống. Id trùng iOS; THÊM CUỐI (id lưu, không đổi thứ tự).
    NEUTRAL("neutral", "Xám trung tính", false), // l10n-key
    // Bộ 11/2026 (Plus, THÊM CUỐI) — id trùng iOS: Pixel 8-bit (máy chơi game cầm tay, phím vuông, âm "chip"), Biển
    // (xanh biển + cát, sóng + bọt, Sóng nước), Theo giờ (bảng màu đổi theo giờ địa phương — "schedule" theme JSON).
    PIXEL("pixel", "Pixel 8-bit", true), // l10n-key
    SEA("sea", "Biển", true), // l10n-key
    TIME_OF_DAY("timeOfDay", "Theo giờ", true), // l10n-key
    // Theme "AI" (11/2026, Plus, THÊM CUỐI) — id trùng iOS: nền navy đen, phím kính mờ viền gradient ("borderFx":"aurora"
    // + dải cực quang mép trên), motif "neural", hiệu ứng Token AI, âm "ai". Mắt AI = nhân vật Bạn đồng hành.
    AI("ai", "AI", true), // l10n-key
    // Neon Night Club (11/2026, Plus, THÊM CUỐI) — id trùng iOS: nền đen, phím tối viền ống neon hồng + chữ chức năng lục
    // lam, Đèn rọi trên ảnh nền ("photoFx":"spotlight" — [SpotlightPolicy]), Sàn nhảy LED, âm "club", quả cầu disco.
    NIGHTCLUB("nightclub", "Neon Night Club", true), // l10n-key
    // "Ảo giác" (11/2026, Plus, THÊM CUỐI) — id trùng iOS: nền chàm tím, phím tối trong mờ viền cầu vồng, nền đổi sắc chậm
    // khi gõ ("borderFx":"hueflow" — [HueFlow]), motif "swirl", hiệu ứng Kính vạn hoa, âm "dream" (Mơ màng), nét vuốt cầu vồng.
    TRIPPY("trippy", "Ảo giác", true), // l10n-key
    // Lạc trôi (11/2026, Plus, THÊM CUỐI) — id trùng iOS: nền gradient lục lam đêm → tím ("bg2"), phím trong mờ viền sáng
    // dịu, bụi sao, Đường hầm + phím Lơ lửng ("keyMotion":"float" — [FloatPolicy]), âm "airy", nét vuốt bụi sao.
    DRIFT("drift", "Lạc trôi", true), // l10n-key
    // Gõ mõ (11/2026, Plus, THÊM CUỐI) — id trùng iOS: gỗ ấm + nhấn nghệ / vàng, hoạ tiết sen mờ, âm "mo" (mõ gỗ),
    // hiệu ứng Công đức ("+1 công đức" bay lên + đếm công đức trong ngày). Chỉ biểu tượng — không hình tượng tôn giáo.
    MO("mo", "Gõ mõ", true), // l10n-key
    // Kính màu (11/2026, Plus, THÊM CUỐI) — id trùng iOS: phím ô kính ruby / lam ngọc / lục bảo / hổ phách viền chì
    // ("keyShape":"glass" — [GlassKeys]), hiệu ứng Nắng qua kính, âm "bell" (chuông nhỏ). Chỉ hoa văn kính + tia nắng.
    STAINED_GLASS("stainedGlass", "Kính màu", true), // l10n-key
    // Mưa đêm (11/2026, Plus, THÊM CUỐI) — id trùng iOS: ô kính đêm mưa xanh xám (dải tối dần xuống đáy), phím kính tối
    // trong mờ, chữ kem, nhấn vàng hổ phách, motif "bokeh" (đốm đèn nhoè), hiệu ứng Mưa + âm Mưa — êm, ấm, chậm.
    RAINY_NIGHT("rainyNight", "Mưa đêm", true), // l10n-key
    // Gym (11/2026, Plus, THÊM CUỐI) — id trùng iOS: nền thép gunmetal + hoạ tiết sàn thép ("treadplate"), phím cao su tối
    // viền vàng chanh neon, chữ trắng; hiệu ứng "Rep" ([RepsFx]), âm "Tạ sắt".
    GYM("gym", "Gym", true), // l10n-key
    // Cung hoàng đạo (11/2026, Plus, THÊM CUỐI) — id trùng iOS: nền trời đêm, bảng màu theo nguyên tố của cung người dùng
    // chọn ("variant":"zodiac" — Zodiac.kt), ký hiệu cung mờ ở góc, hiệu ứng Chòm sao, âm "twinkle".
    ZODIAC("zodiac", "Cung hoàng đạo", true), // l10n-key
    // Tự hào (11/2026, Plus, THÊM CUỐI) — id trùng iOS: nền tối, viền phím gradient theo màu lá cờ người dùng chọn
    // ("variant":"pride" — Pride.kt), chữ trắng, hiệu ứng Cầu vồng (+ cờ phấp phới khi gõ từ khoá), âm "pop".
    PRIDE("pride", "Tự hào", true), // l10n-key
    // Bóng đá (11/2026, Plus, THÊM CUỐI) — id trùng iOS: sân cỏ sọc + vạch vôi (motif cảnh "pitch" — [ThemeScene]), phím
    // trắng / tối kiểu bảng tỉ số, hiệu ứng "Sút!" ([GoalFx], cụm cổ vũ [CheerWords]), âm "thump".
    FOOTBALL("football", "Bóng đá", true), // l10n-key
    // Bể cá (11/2026, Plus, THÊM CUỐI) — id trùng iOS: nước sâu + vệt nắng + cát + rong (cảnh "aquarium"), phím kính trong
    // mờ, hiệu ứng "Cho cá ăn" ([AquariumFx]), âm "bloop".
    AQUARIUM("aquarium", "Bể cá", true), // l10n-key
    // Cà phê sữa đá (11/2026, Plus, THÊM CUỐI) — id trùng iOS: gradient cà phê → sữa (cảnh "cafe"), phím như viên đá trong,
    // hiệu ứng "Đá lanh canh" ([CafeFx]), âm "clink".
    CAFE("cafe", "Cà phê sữa đá", true), // l10n-key
    // Kiểu iPhone (issue #193, 12/2026): miễn phí như Xám trung tính — cho người chuyển từ iPhone sang: nền xám nhạt, phím
    // chữ trắng, phím chức năng xám, bo góc nhỏ, phông hệ thống; bản tối xám than. Chỉ màu + bo góc (không hình, không
    // logo), 0 chi phí mỗi phím như theme màu phẳng. Theo sáng/tối hệ thống. Id trùng iOS; THÊM CUỐI.
    IPHONE("iphone", "Kiểu iPhone", false); // l10n-key

    /** Bo góc mặc định (% như [KeyStyle.corner]) khi người dùng chưa chỉnh — null = bo stock. iOS cùng giá trị. */
    val defaultCorner: Int? get() = spec?.corner

    /** Tên hiển thị theo ngôn ngữ giao diện ([L10n]); [viTitle] = khoá dịch. */
    val title: String get() = tr(viTitle)

    /**
     * Palette cố định của theme; SYSTEM trả null (IME dùng màu Material You trong
     * resources như trước — không đổi hình người dùng cũ).
     */
    fun palette(systemDark: Boolean): ThemePalette? {
        val c = ThemeColor
        return when (this) {
            SYSTEM -> null
            // Android không có backdrop mờ sau cửa sổ IME → giả lập: gradient dịu +
            // phím trắng bán trong + viền sáng mảnh.
            GLASS -> if (systemDark) ThemePalette(bg = c.rgb(0x2B3040), bgBottom = c.rgb(0x16181F),
                keyFill = c.withAlpha(c.WHITE, 0.16f), specialFill = c.withAlpha(c.WHITE, 0.08f),
                ink = c.WHITE, trail = c.withAlpha(c.WHITE, 0.6f), balloon = c.rgb(0x4A4A4E),
                popup = c.rgb(0x3A3D48), action = c.rgb(0xA8C7FA), actionInk = c.rgb(0x062E6F),
                chip = c.withAlpha(c.WHITE, 0.3f), keyBorder = c.withAlpha(c.WHITE, 0.18f), isDark = true)
            else ThemePalette(bg = c.rgb(0xDCE6F2), bgBottom = c.rgb(0xC5D0DE),
                keyFill = c.withAlpha(c.WHITE, 0.55f), specialFill = c.withAlpha(c.WHITE, 0.3f),
                ink = c.rgb(0x1F1F1F), trail = c.withAlpha(c.rgb(0x0B57D0), 0.6f), balloon = c.WHITE,
                popup = c.WHITE, action = c.rgb(0x0B57D0), actionInk = c.WHITE,
                chip = c.withAlpha(c.WHITE, 0.8f), keyBorder = c.withAlpha(c.WHITE, 0.6f), isDark = false)
            // Theme có sẵn khác: dữ liệu JSON (themes/builtin-themes.json → BuiltinThemes, đọc MỘT lần).
            // Thiếu (không xảy ra — test khoá) ⇒ null ⇒ IME vẽ như Hệ thống, không crash.
            else -> spec?.palette(systemDark)
        }
    }

    /** Thẻ / xem trước trong app: theme có lịch ⇒ bảng màu của giờ hiện tại; theme khác = [palette] (không đọc giờ). */
    fun paletteNow(systemDark: Boolean): ThemePalette? =
        palette(systemDark, if (spec?.schedule != null) ThemeSchedule.minuteOfDay() else null)

    /** Palette ở phút [minute] trong ngày (theme có lịch "schedule" — Theo giờ); theme khác / null ⇒ [palette]. */
    fun palette(systemDark: Boolean, minute: Int?): ThemePalette? {
        val s = spec
        return if (s?.schedule != null && minute != null) s.palette(systemDark, minute) else palette(systemDark)
    }
    /** Như [palette] + lựa chọn biến thể ("variant": cung hoàng đạo…); theme không có biến thể ⇒ như cũ. */
    fun palette(systemDark: Boolean, minute: Int?, choice: ThemeVariantChoice): ThemePalette? {
        val s = spec
        return if (s?.variant != null) s.palette(systemDark, minute, choice) else palette(systemDark, minute)
    }

    /** Đặc tả JSON của theme có sẵn (null = Hệ thống / Kính — vẽ theo nền tảng). */
    val spec: ThemeSpec? get() = BuiltinThemes.specs[id]
    /** Theme tương tác (nhãn "interactive" trong builtin-themes.json) — Hệ thống / Kính không có JSON ⇒ false. */
    val isInteractive: Boolean get() = spec?.isInteractive == true

    companion object {
        fun of(id: String?): KeyboardTheme = entries.firstOrNull { it.id == id } ?: SYSTEM
    }
}

/**
 * Hoạ tiết nền theme (Tim đen: tim; Hoa xanh: hoa) — MỘT Path vẽ trong Drawable nền IME (display
 * list ghi một lần, dựng lại khi cỡ / hàng phím đổi). 0 chi phí mỗi phím, không ảnh. Motif CHỈ nằm
 * trong khe GIỮA các hàng phím (không ở thanh gợi ý, không dưới nhãn phím). Hình học y hệt iOS
 * (KeyboardDecoration trong iOS/Keyboard/KeyboardTheme.swift), đơn vị dp.
 */
/** [density] % ("Giao diện JSON" deco.density, 50…200): bước ngang = STEP_X × 100 / density. */
data class ThemeDecoration(val motif: String, val color: Int, val density: Int = 100,
                           /** Motif thứ hai xen kẽ (deco.alt; motif lẻ dùng alt) — iOS KeyboardDecoration.alt. */
                           val alt: String? = null) {
    data class Gap(val center: Double, val height: Double)
    data class Placement(val x: Double, val y: Double, val size: Double)

    /** Motif của vị trí thứ [k] (theo thứ tự [placements]). */
    fun motifAt(k: Int): String = if (k % 2 == 1) alt ?: motif else motif

    /** Có dây đàn (motif chính hoặc alt = strings) ⇒ path thêm mỗi khe một dây ngang. */
    val hasStrings: Boolean get() = motif == STRINGS || alt == STRINGS

    /** Một dây đàn: hình chữ nhật mảnh [x0, x1] × [y − h/2, y + h/2]. */
    data class StringLine(val x0: Double, val x1: Double, val y: Double, val h: Double)

    companion object {
        const val HEARTS = "hearts"
        const val FLOWERS = "flowers"
        const val MAI = "mai"
        const val DAO = "dao"
        const val SNOWFLAKE = "snowflake"
        const val STAR = "star"
        const val NOTES = "notes"
        const val LOTUS = "lotus"
        const val STARFIELD = "starfield"
        /** Danh sách trắng motif (theme JSON chỉ nhận các id này) — iOS KeyboardDecoration.Motif y hệt. */
        // Trung Thu / Halloween (10/2026, vector tự vẽ).
        const val LANTERN = "lantern"
        const val MOON = "moon"
        const val PUMPKIN = "pumpkin"
        const val BAT = "bat"
        // Ghi-ta (10/2026): dây đàn kéo NGANG HẾT khe hàng (một lần mỗi khe, dày dần ở khe dưới) + chấm khảm xà cừ.
        const val STRINGS = "strings"
        const val INLAY = "inlay"
        // Bộ 11/2026: trái tim điểm ảnh 7×6 (Pixel 8-bit); ngọn sóng + cụm bọt (Biển).
        const val PIXEL = "pixel"
        const val WAVES = "waves"
        const val BUBBLES = "bubbles"
        // Theme "AI" (11/2026): ba nút nối dây kiểu mạng nơ-ron + hàng chấm lưới trải ngang trong khe.
        const val NEURAL = "neural"
        // Theme "Ảo giác" (11/2026): dải xoắn ốc mảnh (1,75 vòng, dày dần ra ngoài) + vài chấm trải ngang trong khe.
        const val SWIRL = "swirl"
        // Theme "Mưa đêm" (11/2026): vài đốm đèn tròn nhoè cỡ khác nhau trải ngang trong khe (đèn phố qua kính mưa);
        // motif này kèm dải tối dần xuống đáy trên nền ([BOKEH_SHADE]) — ô cửa kính về đêm.
        const val BOKEH = "bokeh"
        // Theme "Gym" (11/2026): hàng gân thép chéo kiểu sàn thép chống trượt (gân xen ±45°) trải ngang khe.
        const val TREADPLATE = "treadplate"
        // Bộ 11/2026 — CẢNH ([ThemeScene], vẽ trọn nền một lần, không theo khe hàng): "pitch" = sân cỏ (Bóng đá).
        const val PITCH = "pitch"
        // "aquarium" = bể cá (gradient nước sâu + vệt nắng + cát + rong).
        const val AQUARIUM = "aquarium"
        // "cafe" = ly cà phê sữa đá (gradient cà phê → sữa + giọt nước đọng li ti).
        const val CAFE = "cafe"
        /** Danh sách trắng motif (theme JSON chỉ nhận các id này) — iOS KeyboardDecoration.Motif y hệt. */
        val MOTIFS = listOf(HEARTS, FLOWERS, MAI, DAO, SNOWFLAKE, STAR, NOTES,
            LOTUS, STARFIELD, LANTERN, MOON, PUMPKIN, BAT, STRINGS, INLAY, PIXEL, WAVES, BUBBLES, NEURAL, SWIRL, BOKEH, TREADPLATE, PITCH, AQUARIUM, CAFE)
        /**
         * Motif "swirl": xoắn ốc Archimedes r = r0 + (r1 − r0)·θ/Θ, θ ∈ [0, Θ] (Θ = 1,75 vòng), dải dày 2·w(θ) với
         * w = w0 + (w1 − w0)·θ/Θ, [SWIRL_STEPS] + 1 mẫu mỗi mép; chấm hình thoi (x, y, bán kính). iOS swirl* y hệt.
         */
        const val SWIRL_TURNS = 1.75
        const val SWIRL_R0 = 0.04
        const val SWIRL_R1 = 0.40
        const val SWIRL_W0 = 0.012
        const val SWIRL_W1 = 0.04
        const val SWIRL_STEPS = 36
        val SWIRL_DOTS = arrayOf(doubleArrayOf(-1.9, -0.18, 0.06), doubleArrayOf(-1.1, 0.22, 0.05), doubleArrayOf(1.1, -0.22, 0.05),
            doubleArrayOf(1.9, 0.18, 0.06))
        /** Đốm đèn của motif "bokeh" (x, y, bán kính) — không chồng nhau, |y| + r ≤ 0.5. iOS bokehDots y hệt. */
        val BOKEH_DOTS = arrayOf(doubleArrayOf(-2.0, 0.06, 0.4), doubleArrayOf(-0.9, -0.2, 0.22), doubleArrayOf(0.0, 0.02, 0.46),
            doubleArrayOf(1.1, -0.16, 0.28), doubleArrayOf(2.1, 0.1, 0.36))
        /** Dải phủ nền của motif "bokeh" (trên → dưới): vị trí 0…1 + ARGB — đỉnh hơi sáng, đáy tối dần. iOS bokehShade y hệt. */
        val BOKEH_SHADE_STOPS = doubleArrayOf(0.0, 0.55, 1.0)
        val BOKEH_SHADE = intArrayOf(0x14FFFFFF, 0x00000000, 0x2E000000)
        /** Motif có dải phủ nền ([BOKEH_SHADE]) không. */
        fun hasShade(motif: String?, alt: String?): Boolean = motif == BOKEH || alt == BOKEH
        /** Motif "neural": nút (x, y, bán kính), dây nối cặp nút, bề dày nửa dây, chấm lưới (x, y, bán kính) — iOS neural* y hệt. */
        val NEURAL_NODES = arrayOf(doubleArrayOf(-0.34, 0.2, 0.12), doubleArrayOf(0.0, -0.24, 0.13), doubleArrayOf(0.34, 0.2, 0.12))
        val NEURAL_LINKS = arrayOf(intArrayOf(0, 1), intArrayOf(1, 2), intArrayOf(0, 2))
        const val NEURAL_LINK_WIDTH = 0.03
        val NEURAL_DOTS = arrayOf(doubleArrayOf(-2.4, 0.0, 0.07), doubleArrayOf(-1.6, 0.0, 0.06), doubleArrayOf(-0.9, 0.0, 0.05),
            doubleArrayOf(0.9, 0.0, 0.05), doubleArrayOf(1.6, 0.0, 0.06), doubleArrayOf(2.4, 0.0, 0.07))
        /** Motif "treadplate": gân thép (x, y, góc radian) hình thoi dài [TREAD_LENGTH], nửa bề dày [TREAD_HALF_WIDTH] — iOS tread* y hệt. */
        val TREAD_BARS = arrayOf(doubleArrayOf(-2.4, 0.0, Math.PI / 4), doubleArrayOf(-1.6, 0.0, -Math.PI / 4),
            doubleArrayOf(-0.8, 0.0, Math.PI / 4), doubleArrayOf(0.0, 0.0, -Math.PI / 4), doubleArrayOf(0.8, 0.0, Math.PI / 4),
            doubleArrayOf(1.6, 0.0, -Math.PI / 4), doubleArrayOf(2.4, 0.0, Math.PI / 4))
        const val TREAD_LENGTH = 0.62
        const val TREAD_HALF_WIDTH = 0.09
        /** Trái tim điểm ảnh của motif "pixel": (hàng, cột đầu, cột cuối loại trừ) trên lưới 7×6 — iOS pixelRuns y hệt. */
        val PIXEL_RUNS: List<IntArray> = listOf(intArrayOf(0, 1, 3), intArrayOf(0, 4, 6), intArrayOf(1, 0, 7), intArrayOf(2, 0, 7),
            intArrayOf(3, 1, 6), intArrayOf(4, 2, 5), intArrayOf(5, 3, 4))

        /** Độ dày dây ở khe thứ [i] (0 = khe trên cùng; dp) — dây dưới dày hơn như dây trầm. iOS y hệt. */
        fun stringThickness(i: Int): Double = minOf(0.6 + 0.3 * i, 1.5)
        /** Lề hai đầu dây (dp). */
        const val STRING_INSET = 6.0

        /**
         * Dây đàn: mỗi khe có motif (tâm y khác nhau của [placements]) một hình chữ nhật mảnh từ [STRING_INSET] tới
         * [width] − [STRING_INSET] (null ⇒ motif xa nhất + [INSET]). iOS KeyboardDecoration.strings y hệt.
         */
        fun strings(placements: List<Placement>, width: Double?): List<StringLine> {
            val ys = placements.map { it.y }.distinct().sorted()
            if (ys.isEmpty()) return emptyList()
            val right = width ?: ((placements.maxOfOrNull { it.x + it.size / 2 } ?: 0.0) + INSET)
            val x0 = STRING_INSET; val x1 = right - STRING_INSET
            if (x1 <= x0) return emptyList()
            return ys.mapIndexed { i, y -> StringLine(x0, x1, y, stringThickness(i)) }
        }

        /** Chấm sao nhỏ của motif "starfield": (x, y, bán kính) theo đơn vị motif — iOS starDots y hệt. */
        val STAR_DOTS = arrayOf(doubleArrayOf(-2.6, -0.3, 0.1), doubleArrayOf(-1.4, 0.34, 0.07), doubleArrayOf(1.5, -0.24, 0.08),
            doubleArrayOf(2.7, 0.3, 0.11), doubleArrayOf(0.8, 0.4, 0.05))
        const val STEP_X = 64.0
        const val MOTIF_SIZE = 8.0
        const val INSET = 14.0
        const val MIN_MOTIF_SIZE = 5.0
        /** Cách mép phím tối thiểu (motif không chạm phím). */
        const val CLEARANCE = 1.0
        const val MAX_MOTIFS = 120

        /**
         * Khe giữa các HÀNG phím từ khung phím [top, bottom]: gộp phím cùng hàng (chồng dọc), khe = từ
         * đáy hàng trên tới đỉnh hàng dưới. Không tính phía trên hàng đầu (thanh gợi ý).
         */
        fun rowGaps(spans: List<DoubleArray>): List<Gap> {
            val rows = ArrayList<DoubleArray>()
            for (sp in spans.sortedBy { it[0] }) {
                if (sp[1] <= sp[0]) continue
                val last = rows.lastOrNull()
                if (last != null && sp[0] < last[1]) last[1] = maxOf(last[1], sp[1]) else rows.add(doubleArrayOf(sp[0], sp[1]))
            }
            return (1 until rows.size).mapNotNull { i ->
                val h = rows[i][0] - rows[i - 1][1]
                if (h > 0) Gap(rows[i - 1][1] + h / 2, h) else null
            }
        }

        /** Motif dọc từng khe (so le giữa các khe), cỡ vừa khe (chừa [CLEARANCE] mỗi bên); khe quá hẹp bỏ. */
        fun placements(w: Double, gaps: List<Gap>, density: Int = 100): List<Placement> {
            if (w <= 2 * INSET) return emptyList()
            fun layout(step: Double): List<Placement> {
                val out = ArrayList<Placement>()
                gaps.forEachIndexed { i, g ->
                    val size = minOf(MOTIF_SIZE, g.height - 2 * CLEARANCE)
                    if (size < MIN_MOTIF_SIZE) return@forEachIndexed
                    var x = INSET + size / 2 + if (i % 2 == 1) step / 2 else 0.0
                    while (x + size / 2 <= w - INSET) { out.add(Placement(x, g.center, size)); x += step }
                }
                return out
            }
            var step = STEP_X * 100 / density.coerceIn(50, 200).toDouble()   // kẹp lại: bước luôn > 0
            var pts = layout(step)
            while (pts.size > MAX_MOTIFS) { step *= 1.15; pts = layout(step) }
            return pts
        }

        /**
         * Đường tim theo đơn vị motif (tâm 0,0; y xuống): điểm đầu rồi 6 đoạn cubic
         * (c1x, c1y, c2x, c2y, x, y) — y hệt iOS.
         */
        val HEART_START = doubleArrayOf(0.0, 0.45)
        val HEART_CUBICS = arrayOf(
            doubleArrayOf(-0.35, 0.2, -0.5, 0.0, -0.5, -0.18),
            doubleArrayOf(-0.5, -0.38, -0.36, -0.5, -0.22, -0.5),
            doubleArrayOf(-0.1, -0.5, -0.03, -0.43, 0.0, -0.33),
            doubleArrayOf(0.03, -0.43, 0.1, -0.5, 0.22, -0.5),
            doubleArrayOf(0.36, -0.5, 0.5, -0.38, 0.5, -0.18),
            doubleArrayOf(0.5, 0.0, 0.35, 0.2, 0.0, 0.45),
        )

        /** Hoa: 5 cánh tròn (tâm, bán kính) không chồng nhau + nhuỵ — [cx, cy, r] theo đơn vị motif. */
        val FLOWER_CIRCLES: List<DoubleArray> = (0 until 5).map { i ->
            val a = i * 2 * Math.PI / 5 - Math.PI / 2
            doubleArrayOf(0.32 * Math.cos(a), 0.32 * Math.sin(a), 0.18)
        } + listOf(doubleArrayOf(0.0, 0.0, 0.12))

        /**
         * Hình motif dạng dữ liệu (đơn vị motif: tâm 0,0, trong ô ±0.5, y xuống) — Y HỆT iOS
         * KeyboardDecoration.shape. Mọi đường con cùng chiều quay ⇒ tô nonzero = hợp, không thủng. Tim / hoa ⇒ rỗng.
         */
        fun shape(motif: String): List<MotifSub> {
            fun pol(r: Double, a: Double) = doubleArrayOf(r * Math.cos(a), r * Math.sin(a))
            fun rect(bx: Double, by: Double, ang: Double, len: Double, w: Double): MotifSub {
                val dx = Math.cos(ang); val dy = Math.sin(ang); val nx = -dy; val ny = dx
                return MotifSub(bx - nx * w, by - ny * w, listOf(
                    doubleArrayOf(bx + dx * len - nx * w, by + dy * len - ny * w),
                    doubleArrayOf(bx + dx * len + nx * w, by + dy * len + ny * w),
                    doubleArrayOf(bx + nx * w, by + ny * w)))
            }
            fun ell(cx: Double, cy: Double, rx: Double, ry: Double): MotifSub {
                val k = 0.5523
                return MotifSub(cx + rx, cy, listOf(
                    doubleArrayOf(cx + rx, cy + k * ry, cx + k * rx, cy + ry, cx, cy + ry),
                    doubleArrayOf(cx - k * rx, cy + ry, cx - rx, cy + k * ry, cx - rx, cy),
                    doubleArrayOf(cx - rx, cy - k * ry, cx - k * rx, cy - ry, cx, cy - ry),
                    doubleArrayOf(cx + k * rx, cy - ry, cx + rx, cy - k * ry, cx + rx, cy)))
            }
            fun poly(vararg q: DoubleArray) = MotifSub(q[0][0], q[0][1], q.drop(1))
            fun d(vararg v: Double) = v
            return when (motif) {
                MAI -> (0 until 5).map { i ->
                    val a = i * 2 * Math.PI / 5 - Math.PI / 2
                    MotifSub(0.0, 0.0, listOf(pol(0.74, a - 0.6) + pol(0.74, a + 0.6) + doubleArrayOf(0.0, 0.0)))
                }
                DAO -> (0 until 5).map { i ->
                    val a = i * 2 * Math.PI / 5 - Math.PI / 2
                    MotifSub(0.0, 0.0, listOf(pol(0.5, a - 0.62) + pol(0.58, a - 0.28) + pol(0.4, a),
                        pol(0.58, a + 0.28) + pol(0.5, a + 0.62) + doubleArrayOf(0.0, 0.0)))
                }
                SNOWFLAKE -> (0 until 6).flatMap { i ->
                    val a = i * Math.PI / 3 - Math.PI / 2
                    val b = pol(0.27, a)
                    listOf(rect(0.0, 0.0, a, 0.48, 0.055)) +
                        listOf(-1.0, 1.0).map { sg -> rect(b[0], b[1], a + sg * Math.PI / 3, 0.17, 0.045) }
                }
                STAR -> {
                    val pts = (0 until 10).map { k -> pol(if (k % 2 == 0) 0.5 else 0.21, k * Math.PI / 5 - Math.PI / 2) }
                    listOf(MotifSub(pts[0][0], pts[0][1], pts.drop(1)))
                }
                STARFIELD -> {
                    // Vũ trụ: sao lấp lánh 4 cánh + vài chấm sao nhỏ trải ngang trong khe (dọc ±0.45 — không chạm phím).
                    val pts = (0 until 8).map { k -> pol(if (k % 2 == 0) 0.5 else 0.13, k * Math.PI / 4 - Math.PI / 2) }
                    listOf(MotifSub(pts[0][0], pts[0][1], pts.drop(1))) + STAR_DOTS.map { d ->
                        MotifSub(d[0] + d[2], d[1], listOf(doubleArrayOf(d[0], d[1] + d[2]), doubleArrayOf(d[0] - d[2], d[1]),
                            doubleArrayOf(d[0], d[1] - d[2])))
                    }
                }
                NOTES -> {
                    val k = 0.5523; val cx = -0.14; val cy = 0.3; val rx = 0.19; val ry = 0.14
                    listOf(
                        MotifSub(cx + rx, cy, listOf(
                            doubleArrayOf(cx + rx, cy + k * ry, cx + k * rx, cy + ry, cx, cy + ry),
                            doubleArrayOf(cx - k * rx, cy + ry, cx - rx, cy + k * ry, cx - rx, cy),
                            doubleArrayOf(cx - rx, cy - k * ry, cx - k * rx, cy - ry, cx, cy - ry),
                            doubleArrayOf(cx + k * rx, cy - ry, cx + rx, cy - k * ry, cx + rx, cy))),
                        MotifSub(0.01, 0.3, listOf(doubleArrayOf(0.01, -0.48), doubleArrayOf(0.07, -0.48), doubleArrayOf(0.07, 0.3))),
                        MotifSub(0.07, -0.48, listOf(doubleArrayOf(0.1, -0.3, 0.38, -0.3, 0.3, -0.02),
                            doubleArrayOf(0.3, -0.2, 0.18, -0.26, 0.07, -0.28))))
                }
                LOTUS -> {
                    // Hoa sen (tự vẽ): 5 cánh nhọn toả từ gốc + đài / mặt nước hình thấu kính — y hệt iOS.
                    val by = 0.28; val up = -Math.PI / 2
                    fun petal(a: Double, r: Double, d: Double) = MotifSub(0.0, by, listOf(doubleArrayOf(
                        r * Math.cos(a - d), by + r * Math.sin(a - d), r * Math.cos(a + d), by + r * Math.sin(a + d), 0.0, by)))
                    listOf(petal(up, 0.95, 0.3), petal(up - 0.5, 0.8, 0.3), petal(up + 0.5, 0.8, 0.3),
                        petal(up - 1.1, 0.6, 0.32), petal(up + 1.1, 0.6, 0.32),
                        MotifSub(-0.38, by, listOf(doubleArrayOf(-0.15, by - 0.1, 0.15, by - 0.1, 0.38, by),
                            doubleArrayOf(0.15, by + 0.16, -0.15, by + 0.16, -0.38, by))))
                }
                LANTERN -> listOf(
                    poly(d(-0.015, -0.5), d(0.015, -0.5), d(0.015, -0.36), d(-0.015, -0.36)),
                    poly(d(-0.13, -0.38), d(0.13, -0.38), d(0.13, -0.27), d(-0.13, -0.27)),
                    ell(0.0, 0.0, 0.37, 0.3),
                    poly(d(-0.13, 0.26), d(0.13, 0.26), d(0.13, 0.36), d(-0.13, 0.36)),
                    poly(d(-0.03, 0.35), d(0.03, 0.35), d(0.07, 0.5), d(-0.07, 0.5)))
                MOON -> {
                    val rr = 0.44; val r = 0.37; val cx = 0.17; val cy = -0.12
                    val dd = Math.sqrt(cx * cx + cy * cy); val dir = Math.atan2(cy, cx)
                    val a = (rr * rr - r * r + dd * dd) / (2 * dd)
                    val al = Math.acos(a / rr); val ga = Math.acos((dd - a) / r)
                    val q = ArrayList<DoubleArray>()
                    for (i in 0..24) q.add(pol(rr, dir + al + i / 24.0 * (2 * Math.PI - 2 * al)))
                    for (i in 1 until 16) {
                        val t = dir + Math.PI + ga - i / 16.0 * 2 * ga
                        q.add(doubleArrayOf(cx + r * Math.cos(t), cy + r * Math.sin(t)))
                    }
                    listOf(MotifSub(q[0][0], q[0][1], q.drop(1)))
                }
                PUMPKIN -> listOf(
                    ell(-0.2, 0.07, 0.22, 0.29), ell(0.2, 0.07, 0.22, 0.29), ell(0.0, 0.05, 0.23, 0.33),
                    poly(d(-0.01, -0.45), d(0.07, -0.42), d(0.04, -0.24), d(-0.04, -0.24)),
                    MotifSub(0.03, -0.31, listOf(d(0.1, -0.45, 0.24, -0.44, 0.29, -0.36), d(0.21, -0.35, 0.11, -0.31, 0.03, -0.31))))
                BAT -> listOf(
                    ell(0.0, 0.04, 0.11, 0.17), ell(0.0, -0.14, 0.1, 0.1),
                    poly(d(-0.09, -0.18), d(-0.08, -0.3), d(-0.02, -0.22)),
                    poly(d(0.02, -0.22), d(0.08, -0.3), d(0.09, -0.18)),
                    MotifSub(0.06, -0.08, listOf(d(0.18, -0.22, 0.36, -0.24, 0.48, -0.12), d(0.44, -0.04, 0.4, -0.04, 0.36, 0.02),
                        d(0.32, -0.04, 0.26, -0.02, 0.22, 0.06), d(0.18, 0.0, 0.12, 0.02, 0.08, 0.1))),
                    MotifSub(-0.08, 0.1, listOf(d(-0.12, 0.02, -0.18, 0.0, -0.22, 0.06), d(-0.26, -0.02, -0.32, -0.04, -0.36, 0.02),
                        d(-0.4, -0.04, -0.44, -0.04, -0.48, -0.12), d(-0.36, -0.24, -0.18, -0.22, -0.06, -0.08))))
                INLAY -> listOf(ell(0.0, 0.0, 0.22, 0.22))   // chấm khảm xà cừ tròn nhỏ
                // Trái tim điểm ảnh: mỗi hàng ô liền = MỘT hình chữ nhật (trên-trái → trên-phải → dưới-phải → dưới-trái).
                PIXEL -> {
                    val c = 1.0 / 7; val top = -3.0 / 7
                    PIXEL_RUNS.map { r ->
                        val x0 = -0.5 + r[1] * c; val x1 = -0.5 + r[2] * c; val y0 = top + r[0] * c; val y1 = y0 + c
                        poly(d(x0, y0), d(x1, y0), d(x1, y1), d(x0, y1))
                    }
                }
                // Ngọn sóng: dải lượn hình sin dày 0.14 (mép trên trái → phải, mép dưới phải → trái).
                WAVES -> {
                    val w = 0.14
                    listOf(MotifSub(-0.5, 0.0, listOf(d(-0.33, -0.3, -0.17, -0.3, 0.0, 0.0), d(0.17, 0.3, 0.33, 0.3, 0.5, 0.0),
                        d(0.5, w), d(0.33, 0.3 + w, 0.17, 0.3 + w, 0.0, w), d(-0.17, -0.3 + w, -0.33, -0.3 + w, -0.5, w))))
                }
                // Cụm bọt: một bọt to + hai bọt nhỏ lệch phải.
                BUBBLES -> listOf(ell(-0.12, 0.14, 0.3, 0.3), ell(0.27, -0.2, 0.15, 0.15), ell(0.36, 0.26, 0.09, 0.09))
                // Mạng nơ-ron: dây (chữ nhật mảnh giữa tâm hai nút) + nút tròn + chấm lưới hình thoi — cùng chiều quay.
                NEURAL -> NEURAL_LINKS.map { l ->
                    val p = NEURAL_NODES[l[0]]; val q = NEURAL_NODES[l[1]]
                    rect(p[0], p[1], Math.atan2(q[1] - p[1], q[0] - p[0]), Math.hypot(q[0] - p[0], q[1] - p[1]), NEURAL_LINK_WIDTH)
                } + NEURAL_NODES.map { n -> ell(n[0], n[1], n[2], n[2]) } + NEURAL_DOTS.map { d ->
                    MotifSub(d[0] + d[2], d[1], listOf(doubleArrayOf(d[0], d[1] + d[2]), doubleArrayOf(d[0] - d[2], d[1]),
                        doubleArrayOf(d[0], d[1] - d[2])))
                }
                // Dải xoắn: mép ngoài θ tăng, mép trong quay về ⇒ MỘT đa giác đơn, chiều quay dương — y hệt iOS.
                SWIRL -> {
                    val span = SWIRL_TURNS * 2 * Math.PI; val n = SWIRL_STEPS
                    fun edge(i: Int, sign: Double): DoubleArray {
                        val u = i.toDouble() / n; val th = u * span
                        val r = SWIRL_R0 + (SWIRL_R1 - SWIRL_R0) * u + sign * (SWIRL_W0 + (SWIRL_W1 - SWIRL_W0) * u)
                        return pol(r, th)
                    }
                    val outer = (0..n).map { edge(it, 1.0) }; val inner = (n downTo 0).map { edge(it, -1.0) }
                    listOf(MotifSub(outer[0][0], outer[0][1], outer.drop(1) + inner)) + SWIRL_DOTS.map { d ->
                        MotifSub(d[0] + d[2], d[1], listOf(doubleArrayOf(d[0], d[1] + d[2]), doubleArrayOf(d[0] - d[2], d[1]),
                            doubleArrayOf(d[0], d[1] - d[2])))
                    }
                }
                // Đốm đèn nhoè: vài hình tròn rời nhau cỡ khác nhau — cùng chiều quay.
                BOKEH -> BOKEH_DOTS.map { d -> ell(d[0], d[1], d[2], d[2]) }
                // Sàn thép: mỗi gân một hình thoi (đầu + → cạnh +n → đầu − → cạnh −n) — cùng chiều quay với chấm neural.
                TREADPLATE -> TREAD_BARS.map { b ->
                    val dx = Math.cos(b[2]); val dy = Math.sin(b[2]); val nx = -dy; val ny = dx
                    val l = TREAD_LENGTH / 2; val w = TREAD_HALF_WIDTH
                    MotifSub(b[0] + dx * l, b[1] + dy * l, listOf(doubleArrayOf(b[0] + nx * w, b[1] + ny * w),
                        doubleArrayOf(b[0] - dx * l, b[1] - dy * l), doubleArrayOf(b[0] - nx * w, b[1] - ny * w)))
                }
                else -> emptyList()
            }
        }
    }
}

/**
 * Lỗ thoát âm trên phím cách (theme Ghi-ta, "spaceDeco":"soundhole") — hình học thuần, iOS Soundhole y hệt. Tâm =
 * tâm phím; R = min(0.34 × cao, 0.18 × rộng); hai vành hoa văn đồng tâm vẽ nét (bán kính, độ dày theo bội R).
 */
object Soundhole {
    const val HOLE_RATIO = 0.34
    const val MAX_WIDTH_RATIO = 0.18
    const val HOLE_ALPHA = 0.55
    /** (bán kính / R, độ dày nét / R): vành ngoài (màu nhấn) rồi vành trong (màu chữ mờ). */
    val RINGS = listOf(doubleArrayOf(1.28, 0.12), doubleArrayOf(1.13, 0.06))
    fun radius(w: Double, h: Double): Double = maxOf(0.0, minOf(HOLE_RATIO * h, MAX_WIDTH_RATIO * w))
    fun outerExtent(w: Double, h: Double): Double {
        val r = radius(w, h)
        return RINGS.maxOf { (it[0] + it[1] / 2) * r }
    }
}

/** Một đường con khép kín của motif: điểm đầu + các đoạn ([x, y] thẳng / [c1x, c1y, c2x, c2y, x, y] cubic). */
class MotifSub(val sx: Double, val sy: Double, val segs: List<DoubleArray>)

/**
 * Danh sách trắng id "sound" / "effect" của theme JSON = đúng danh sách kiểu âm dựng sẵn / hiệu ứng của app
 * ([KeySoundStyle.PRESET_IDS], [KeyEffect]) — iOS ThemeExtraIds y hệt (fixture chung chốt).
 */
object ThemeExtraIds {
    val SOUNDS: Set<String> get() = KeySoundStyle.PRESET_IDS.toSet()
    val EFFECTS: Set<String> get() = KeyEffect.entries.map { it.id }.toSet()
    /** "swipe": kiểu nét vuốt cụ thể (không có "theme" — theme không trỏ về chính nó). */
    val SWIPES: Set<String> get() = SwipeTrailStyle.THEME_IDS.toSet()
    /** "swipeSound": kiểu âm nét vuốt tổng hợp (không có "none" / "custom" — file riêng không đi theo theme). iOS swipeSounds. */
    // Mọi kiểu trừ Tắt / Âm của bạn — KHÔNG lấy SYNTHESIZED (thiếu "notes": Piano/Ghi-ta bị từ chối, 13/11/2026).
    val SWIPE_SOUNDS: Set<String> get() = SwipeSoundStyle.entries.filter { it != SwipeSoundStyle.NONE && it != SwipeSoundStyle.CUSTOM }.map { it.id }.toSet()
    /** "game": trò chơi khi gõ (iOS ThemeExtraIds.games y hệt). */
    val GAMES: Set<String> = setOf(MoleGame.THEME_GAME)
    /** "keyShape": dáng phím (iOS ThemeExtraIds.keyShapes y hệt). */
    val KEY_SHAPES: Set<String> = setOf(PixelKeys.SHAPE, GlassKeys.SHAPE)
    /** "photoFx": hiệu ứng trên ảnh nền (iOS ThemeExtraIds.photoFx y hệt). */
    const val SPOTLIGHT = "spotlight"
    val PHOTO_FX: Set<String> = setOf(SPOTLIGHT)
    /** "keyMotion": chuyển động nền của phím (iOS ThemeExtraIds.keyMotions y hệt). */
    const val FLOAT_MOTION = "float"
    val KEY_MOTIONS: Set<String> = setOf(FLOAT_MOTION)
    /** "buddy.character": mọi nhân vật trừ "off" (iOS ThemeExtraIds.buddies y hệt). */
    val BUDDIES: Set<String> get() = BuddyCharacter.IDS - BuddyCharacter.OFF.id
}

/** "buddy" của theme JSON: nhân vật (id [BuddyCharacter], không "off") + cỡ tuỳ chọn ([BuddyPlacement.SIZE_RANGE]). iOS y hệt. */
data class ThemeBuddy(val character: String, val size: Int? = null)

/** Nhãn theme ("tags") — danh sách trắng; iOS ThemeTags y hệt (fixture chung chốt). */
object ThemeTags {
    const val INTERACTIVE = "interactive"
    val KNOWN: Set<String> = setOf(INTERACTIVE)
}

/**
 * "sound" / "effect" đi kèm theme: áp MỘT lần ĐÚNG LÚC người dùng chọn theme (chạm thẻ "Chọn giao diện", dán rồi áp
 * theme tự tạo). Đổi tay sau đó thì giữ tới lần chọn theme kế; theme không khai báo ⇒ không đổi gì. KHÔNG BAO GIỜ
 * bật âm thanh phím: tắt thì chỉ lưu kiểu âm + [Outcome.soundHint] để app gợi ý "Bật". Id máy chưa có / bị khoá
 * Plus ⇒ bỏ qua. "swipe" / "swipeSound": cùng lúc đó, CHỈ khi Gõ vuốt đang bật — ghi nét vuốt (cài đặt đang "Theo
 * giao diện" ⇒ giữ) + âm thanh nét vuốt; Gõ vuốt tắt ⇒ không đổi gì, không bao giờ bật Gõ vuốt. iOS ThemeExtras y hệt.
 */
object ThemeExtras {
    data class Outcome(
        val effect: String?, val sound: String?, val soundHint: Boolean,
        /** Nét vuốt / âm thanh nét vuốt cần ghi (null = không đổi) — chỉ khi Gõ vuốt đang bật. */
        val swipeTrail: String? = null, val swipeSound: String? = null,
    )

    /**
     * Logic thuần: [st] = kiểu thực dùng của theme vừa chọn ([ThemeSettings.effectiveKeyStyle]). Gõ vuốt bật ([swipeOn])
     * ⇒ "swipe" / "swipeSound" (được phép) cũng được ghi; [currentTrail] = "theme" ⇒ giữ nét vuốt (đã tự theo theme).
     */
    fun plan(
        st: KeyStyle, soundOn: Boolean, effectAllowed: (String) -> Boolean, soundAllowed: (String) -> Boolean,
        swipeOn: Boolean = false, currentTrail: String? = null,
        swipeTrailAllowed: (String) -> Boolean = { false }, swipeSoundAllowed: (String) -> Boolean = { false },
    ): Outcome {
        val e = st.effect?.takeIf(effectAllowed)
        val snd = st.sound?.takeIf(soundAllowed)
        val r = Outcome(e, snd, snd != null && !soundOn)
        if (!swipeOn) return r
        val trail = if (currentTrail == SwipeTrailStyle.THEME.id) null else st.swipe?.takeIf(swipeTrailAllowed)
        return r.copy(swipeTrail = trail, swipeSound = st.swipeSound?.takeIf(swipeSoundAllowed))
    }

    /** Hiệu ứng có trên máy + được phép (Plus) — id chưa có ⇒ bỏ qua. */
    fun effectAllowed(id: String): Boolean = KeyEffect.entries.firstOrNull { it.id == id }?.let(KeyEffectGate::allows) ?: false
    /** Kiểu âm dựng sẵn (kiểu âm không thuộc Plus — trang Âm thanh gõ chọn tự do). */
    fun soundAllowed(id: String): Boolean = id in KeySoundStyle.PRESET_IDS
    /** Nét vuốt cụ thể có trên máy + được phép (Plus — như trang Hiệu ứng nét vuốt); "theme" / id lạ ⇒ bỏ qua. */
    fun swipeTrailAllowed(id: String): Boolean =
        SwipeTrailStyle.entries.firstOrNull { it.id == id && it != SwipeTrailStyle.THEME }?.let { SwipeTrailGate.allows(it) } ?: false
    /** Âm nét vuốt tổng hợp có trên máy + được phép (Plus — như trang Âm thanh nét vuốt); "none" / "custom" / lạ ⇒ bỏ qua. */
    fun swipeSoundAllowed(id: String): Boolean =
        SwipeSoundStyle.SYNTHESIZED.firstOrNull { it.id == id }?.let { SwipeSoundGate.allows(it) } ?: false

    /**
     * Gọi NGAY sau khi lưu theme vừa chọn — đọc/ghi qua hai hàm (SharedPreferences ở app). [swipeOn] = công tắc Gõ vuốt
     * ([Keys.SWIPE_TYPING]), [currentTrail] = giá trị [Keys.SWIPE_TRAIL] hiện tại.
     */
    fun applyOnSelect(
        st: KeyStyle, soundOn: Boolean, swipeOn: Boolean = false, currentTrail: String? = null,
        write: (key: String, value: String) -> Unit,
    ): Outcome {
        val r = plan(st, soundOn, ::effectAllowed, ::soundAllowed, swipeOn, currentTrail, ::swipeTrailAllowed, ::swipeSoundAllowed)
        r.effect?.let { write(Keys.KEY_EFFECT, it) }
        r.sound?.let { write(Keys.KEY_SOUND_STYLE, it) }
        r.swipeTrail?.let { write(Keys.SWIPE_TRAIL, it) }
        r.swipeSound?.let { write(Keys.SWIPE_SOUND, it) }
        return r
    }

    const val HINT = "Giao diện này có âm thanh riêng — bật Âm thanh phím để nghe." // l10n-key

    /** "buddy" của theme vừa chọn (thuần): nhân vật được phép (Plus) ⇒ trả lại để ghi; không ⇒ null (bỏ cả cỡ). */
    fun planBuddy(b: ThemeBuddy?, allowed: (BuddyCharacter) -> Boolean): ThemeBuddy? {
        b ?: return null
        val c = BuddyCharacter.entries.firstOrNull { it.id == b.character } ?: return null
        return b.takeIf { c != BuddyCharacter.OFF && allowed(c) }
    }

    /**
     * Gọi NGAY sau khi lưu theme vừa chọn (cùng lúc [applyOnSelect]): ghi MỘT lần nhân vật + cỡ ("Vị trí & cỡ") của theme.
     * Đổi tay sau đó thì giữ; theme không khai báo "buddy" ⇒ không đổi gì. iOS y hệt.
     */
    fun applyBuddyOnSelect(b: ThemeBuddy?, writeString: (String, String) -> Unit, writeInt: (String, Int) -> Unit): ThemeBuddy? {
        val r = planBuddy(b) { BuddyGate.allows(it) } ?: return null
        writeString(Keys.KEYBOARD_BUDDY, r.character)
        r.size?.let { writeInt(Keys.BUDDY_SIZE, it) }
        return r
    }
}

/**
 * Màu Hệ thống (Android): Material You (values-v31 / values-night-v31, theo hình nền) hay bảng tĩnh xám + nhấn xanh
 * (values/ + values-night/ ime_colors.xml — [static] y hệt, test khoá). Công tắc "Dùng màu hình nền (Material You)"
 * chỉ có nghĩa từ Android 12 (API 31); máy cũ vốn đã dùng bảng tĩnh.
 */
object SystemColors {
    const val DYNAMIC_MIN_SDK = 31

    /** Máy có màu động (Material You) ⇒ mới hiện công tắc. */
    fun dynamicAvailable(sdk: Int) = sdk >= DYNAMIC_MIN_SDK

    /** true ⇒ IME đọc màu resource (Material You); false ⇒ dùng [static]. */
    fun useDynamic(materialYou: Boolean, sdk: Int) = materialYou && dynamicAvailable(sdk)

    /** Bảng tĩnh = values/ime_colors.xml (sáng) / values-night/ime_colors.xml (tối). */
    fun static(dark: Boolean): ThemePalette = if (dark)
        ThemePalette(bg = 0xFF1F1F1F.toInt(), keyFill = 0xFF3C3C3F.toInt(), specialFill = 0xFF2B2F36.toInt(),
            ink = 0xFFE3E3E3.toInt(), trail = 0xFFA8C7FA.toInt(), balloon = 0xFF4A4A4E.toInt(), popup = 0xFF3C3C3F.toInt(),
            action = 0xFFA8C7FA.toInt(), actionInk = 0xFF062E6F.toInt(), chip = 0xFF004A77.toInt(), isDark = true)
    else ThemePalette(bg = 0xFFEEF0F4.toInt(), keyFill = 0xFFFFFFFF.toInt(), specialFill = 0xFFD6DBE3.toInt(),
        ink = 0xFF1F1F1F.toInt(), trail = 0xFF0B57D0.toInt(), balloon = 0xFFFFFFFF.toInt(), popup = 0xFFFFFFFF.toInt(),
        action = 0xFF0B57D0.toInt(), actionInk = 0xFFFFFFFF.toInt(), chip = 0xFFD3E3FD.toInt(), isDark = false)
}

/** Trang "Chọn giao diện" (logic thuần — test JVM; iOS: ThemePicker trong KeyboardTheme.swift). */
object ThemePicker {
    data class Section(val title: String, val themes: List<KeyboardTheme>)
    /**
     * Thứ tự trong nhóm "Tương tác" (theme có nhãn "interactive" trong builtin-themes.json). Theme có nhãn nhưng không có
     * trong danh sách ⇒ cuối nhóm theo thứ tự khai báo. iOS ThemePicker.interactiveOrder y hệt.
     */
    val INTERACTIVE_ORDER = listOf("nightclub", "ai", "trippy", "sea", "mole", "piano", "space", "rgb", "tet", "tetMai", "guitar",
        "drift", "mo", "stainedGlass", "football", "aquarium", "cafe", "zodiac", "pride", "gym")

    data class Groups(val free: List<KeyboardTheme>, val interactive: List<KeyboardTheme>, val rest: List<KeyboardTheme>)
    /**
     * Thứ tự lưới (thuần): miễn phí (thứ tự khai báo) → tương tác (theo [INTERACTIVE_ORDER]) → còn lại (thứ tự khai báo).
     * Theme miễn phí có nhãn vẫn ở nhóm miễn phí. iOS `ThemePicker.groups` cùng kết quả (fixture "picker").
     */
    fun groups(all: List<KeyboardTheme> = KeyboardTheme.entries): Groups {
        fun rank(t: KeyboardTheme) = INTERACTIVE_ORDER.indexOf(t.id).let { if (it < 0) INTERACTIVE_ORDER.size else it }
        return Groups(all.filter { !it.isPlus },
            all.filter { it.isPlus && it.isInteractive }.sortedBy { rank(it) },   // sortedBy ổn định
            all.filter { it.isPlus && !it.isInteractive })
    }
    fun ordered(all: List<KeyboardTheme> = KeyboardTheme.entries): List<KeyboardTheme> =
        groups(all).let { it.free + it.interactive + it.rest }

    /** "Miễn phí" (Hệ thống, OLED, Tương phản cao, Xám trung tính, Kiểu iPhone) → "Tương tác" → "Plus" (còn lại). */
    val sections: List<Section> get() = groups().let { g ->
        listOf(Section("Miễn phí", g.free), Section("Tương tác", g.interactive), Section("Plus", g.rest))
            .filter { it.themes.isNotEmpty() }
    }

    /** Chip "Tương tác" trên thẻ theme (null = không gắn). Theme tự tạo có nhãn cũng có chip. */
    fun badge(t: KeyboardTheme): String? = if (t.isInteractive) tr("Tương tác") else null
    fun badge(custom: ThemeSpec): String? = if (custom.isInteractive) tr("Tương tác") else null
    /** Chạm thẻ: chọn ngay nếu được phép; theme Plus bị khoá ⇒ null (IME/app không đổi gì). */
    fun select(t: KeyboardTheme, s: ThemeSettings): ThemeSettings? =
        if (ThemeGate.allows(t)) s.copy(theme = t, custom = null) else null
    /** Chạm thẻ theme tự tạo: cần Plus ⇒ không có thì null (mở màn Plus). */
    fun select(custom: ThemeSpec, s: ThemeSettings): ThemeSettings? =
        if (ThemeGate.allowsCustom) s.copy(theme = KeyboardTheme.SYSTEM, custom = custom) else null
}

/**
 * Cổng Plus cho theme — dùng [PlusGate] thật: [PlusFeature.PREMIUM_THEMES] gồm theme
 * cao cấp + ảnh nền. Hệ thống/OLED/tương phản cao/xám trung tính luôn miễn phí.
 */
object ThemeGate {
    fun allows(t: KeyboardTheme) = !t.isPlus || PlusGate.isUnlocked(PlusFeature.PREMIUM_THEMES)
    val allowsWallpaper: Boolean get() = PlusGate.isUnlocked(PlusFeature.PREMIUM_THEMES)
    /** "Tuỳ chỉnh nâng cao" đi cùng quyền theme cao cấp (Plus). */
    val allowsAdvanced: Boolean get() = PlusGate.isUnlocked(PlusFeature.PREMIUM_THEMES)
    /** Theme tự tạo / dán / sửa JSON (Plus). "Chép JSON" luôn miễn phí. */
    val allowsCustom: Boolean get() = PlusGate.isUnlocked(PlusFeature.PREMIUM_THEMES)
}

/** Cài đặt giao diện — app ghi, IME đọc mỗi lần dựng input view. */
data class ThemeSettings(
    val theme: KeyboardTheme = KeyboardTheme.SYSTEM,
    val wallpaper: Boolean = false,
    /** % lớp phủ 0…80. */
    val dim: Int = 30,
    /** Bán kính mờ 0…20 — app áp lúc lưu ảnh, IME chỉ hiện. */
    val blur: Int = 0,
    /** Đổi mỗi lần lưu ảnh → IME bỏ bitmap cũ. */
    val version: Long = 0,
    /** Độ trong suốt phím / ký tự 0…100 (miễn phí, mọi theme). */
    val keyboardTransparency: Int = 0,
    val labelTransparency: Int = 0,
    /**
     * Khung cắt đã chỉnh (null = ảnh cũ / chưa chỉnh → cắt giữa). Thuộc về ẢNH (như file) nên
     * "Khôi phục giao diện gốc" giữ nguyên.
     */
    val crop: WallpaperCrop? = null,
    /**
     * "Tuỳ chỉnh nâng cao" (Plus) RIÊNG từng theme: id theme → [KeyStyle] (= bản vá "Giao diện JSON");
     * theme chưa chỉnh không có mục. Lưu nguyên kể cả khi hết quyền; áp qua [effectiveKeyStyle].
     */
    val keyStyles: Map<String, KeyStyle> = emptyMap(),
    /**
     * Theme tự tạo ĐANG CHỌN ("Giao diện JSON", Plus) — có thì thay [theme] (khi đó [theme] = SYSTEM làm dự
     * phòng). IME chỉ đọc theme này ([CustomThemeStore.ACTIVE_KEY]), không đọc cả kho.
     */
    val custom: ThemeSpec? = null,
    /**
     * Hệ thống: "Dùng màu hình nền (Material You)" (Android 12+, mặc định bật = như cũ). Tắt ⇒ bảng tĩnh
     * [SystemColors.static] (xám, nhấn xanh) thay màu theo hình nền ([basePalette] với sdk).
     */
    val materialYou: Boolean = true,
    /** Lựa chọn cho theme có "variant" (cung hoàng đạo…) — chỉ id, khoá riêng; giữ khi khôi phục gốc. iOS `variantChoice`. */
    val variantChoice: ThemeVariantChoice = ThemeVariantChoice(),
) {
    /** Id theme đang chọn (có sẵn hoặc tự tạo) — khoá của [keyStyles]. */
    val themeId: String get() = custom?.id ?: theme.id
    /** Tuỳ chỉnh của theme ĐANG CHỌN (màn Giao diện đọc qua đây; ghi bằng [withKeyStyle]). */
    val keyStyle: KeyStyle get() = keyStyles[themeId] ?: KeyStyle.DEFAULT
    fun styleFor(t: KeyboardTheme): KeyStyle = keyStyles[t.id] ?: KeyStyle.DEFAULT
    /** Đặt tuỳ chỉnh cho theme đang chọn; mặc định ⇒ xoá mục ("Đặt lại về mặc định của giao diện"). */
    fun withKeyStyle(st: KeyStyle): ThemeSettings = withKeyStyle(st, themeId)
    fun withKeyStyle(st: KeyStyle, t: KeyboardTheme): ThemeSettings = withKeyStyle(st, t.id)
    fun withKeyStyle(st: KeyStyle, id: String): ThemeSettings =
        copy(keyStyles = if (st.isDefault) keyStyles - id else keyStyles + (id to st))

    /**
     * "Khôi phục giao diện gốc": mọi chỉnh ở màn Giao diện về mặc định. Ảnh nền chỉ bỏ
     * chọn (file giữ để bật lại); version giữ nguyên (không vứt bitmap cache vô cớ).
     */
    fun resetToDefaults() = ThemeSettings(version = version, crop = crop, variantChoice = variantChoice)
    val isDefault: Boolean get() = this == resetToDefaults()

    val effectiveTheme: KeyboardTheme get() = if (ThemeGate.allows(theme)) theme else KeyboardTheme.SYSTEM
    /** Theme tự tạo thực dùng: hết Plus ⇒ null (vẽ Hệ thống; dữ liệu giữ để mua lại là có lại). */
    val effectiveCustom: ThemeSpec? get() = if (ThemeGate.allowsCustom) custom else null
    fun wallpaperActive(fileExists: Boolean) = wallpaper && fileExists && ThemeGate.allowsWallpaper
    /** Tuỳ chỉnh nâng cao thực dùng: hết quyền Plus ⇒ mặc định (giá trị lưu giữ nguyên). */
    /** Đặc tả JSON của theme đang chọn (tự tạo, hoặc có sẵn — null với Hệ thống / Kính). iOS `selectedSpec`. */
    val selectedSpec: ThemeSpec? get() = custom ?: theme.spec
    /** Đặc tả theme đang dùng sau cổng Plus (tự tạo, hoặc có sẵn) — null với Hệ thống / Kính. iOS `effectiveSpec`. */
    val effectiveSpec: ThemeSpec? get() = effectiveCustom ?: effectiveTheme.spec
    val effectiveKeyStyle: KeyStyle get() = effectiveCustom?.let { effectiveStyleFor(it.id ?: "", it.typography) }
        ?: effectiveStyleFor(effectiveTheme)
    /** Như [effectiveKeyStyle] cho theme [t] bất kỳ (thẻ "Chọn giao diện" xem trước tuỳ chỉnh riêng). */
    fun effectiveStyleFor(t: KeyboardTheme): KeyStyle = effectiveStyleFor(t.id, t.spec?.typography)
    fun effectiveStyleFor(id: String, typography: KeyStyle?): KeyStyle {
        var s = if (ThemeGate.allowsAdvanced) keyStyles[id] ?: KeyStyle.DEFAULT else KeyStyle.DEFAULT
        if (typography != null) {
            // Phông người dùng chọn (hệ thống hoặc tải về) thắng phông của theme — iOS effectiveStyle y hệt.
            val userSystemFont = s.font != KeyLabelFont.DEFAULT && s.assets.font == null
            if (s.corner == null) s = s.copy(corner = typography.corner)
            if (s.fontScale == null) s = s.copy(fontScale = typography.fontScale)
            if (s.font == KeyLabelFont.DEFAULT) s = s.copy(font = typography.font)
            if (s.weight == KeyLabelWeight.REGULAR) s = s.copy(weight = typography.weight)
            if (s.sound == null) s = s.copy(sound = typography.sound)
            if (s.effect == null) s = s.copy(effect = typography.effect)
            if (s.swipe == null) s = s.copy(swipe = typography.swipe)
            if (s.swipeSound == null) s = s.copy(swipeSound = typography.swipeSound)
            if (s.game == null) s = s.copy(game = typography.game)
            if (s.keyShape == null) s = s.copy(keyShape = typography.keyShape)
            if (s.photoFx == null) s = s.copy(photoFx = typography.photoFx)
            if (s.keyMotion == null) s = s.copy(keyMotion = typography.keyMotion)
            var a = s.assets.mergedOver(typography.assets)
            if (userSystemFont) a = a.copy(font = null)
            s = s.copy(assets = a)
            if (a.font != null) s = s.copy(font = KeyLabelFont.DEFAULT)
        }
        return s
    }

    /** Palette gốc thực dùng (theme tự tạo hoặc có sẵn); null = Hệ thống (màu resource — app/IME cấp). */
    fun basePalette(dark: Boolean): ThemePalette? = basePaletteAt(dark, null)
    /** Xem trước trong app: theme có lịch theo giờ (Theo giờ) ⇒ bảng màu của giờ hiện tại; theme khác = [basePalette]. */
    fun basePaletteNow(dark: Boolean): ThemePalette? = basePaletteAt(dark, scheduleMinuteNow())

    /** Đặc tả có lịch theo giờ của theme ĐANG dùng (Theo giờ / theme tự tạo có "schedule"); null = không đọc giờ. */
    val scheduledSpec: ThemeSpec? get() = (effectiveCustom ?: effectiveTheme.spec)?.takeIf { it.schedule != null }
    /** Phút hiện tại nếu theme đang dùng có lịch (đọc đồng hồ MỘT lần — IME gọi lúc dựng theme); không lịch ⇒ null. */
    fun scheduleMinuteNow(): Int? = scheduledSpec?.let { ThemeSchedule.minuteOfDay() }
    /** Như [basePalette] ở phút [minute] (theme có lịch đổi bảng màu theo giờ). */
    fun basePaletteAt(dark: Boolean, minute: Int?): ThemePalette? =
        effectiveCustom?.palette(dark, minute, variantChoice) ?: effectiveTheme.palette(dark, minute, variantChoice)
    /** Thẻ "Chọn giao diện": palette của theme [t] theo giờ hiện tại + lựa chọn biến thể (cung đã chọn…). */
    fun cardPalette(t: KeyboardTheme, dark: Boolean): ThemePalette? =
        t.palette(dark, if (t.spec?.schedule != null) ThemeSchedule.minuteOfDay() else null, variantChoice)

    /**
     * Như [basePalette] nhưng giải luôn Hệ thống theo [materialYou] trên máy API [sdk]: null CHỈ khi Hệ thống dùng màu
     * Material You (IME/app đọc resource v31); Hệ thống tắt Material You (hoặc máy < 12) ⇒ [SystemColors.static].
     */
    fun basePalette(dark: Boolean, sdk: Int, minute: Int? = null): ThemePalette? = basePaletteAt(dark, minute)
        ?: if (SystemColors.useDynamic(materialYou, sdk)) null else SystemColors.static(dark)

    /** Theme + tuỳ chỉnh RIÊNG của nó (vá chế độ → màu chữ/phím → màu nhấn), trước ảnh nền / độ trong suốt. */
    fun styled(t: KeyboardTheme, base: ThemePalette, dark: Boolean): ThemePalette = styled(effectiveStyleFor(t), base, dark)
    fun styledCustom(c: ThemeSpec, dark: Boolean): ThemePalette =
        styled(effectiveStyleFor(c.id ?: "", c.typography), c.palette(dark), dark)
    /** Thẻ / xem trước theme tự tạo: như [styledCustom] + giờ hiện tại + lựa chọn biến thể. */
    fun styledCustomNow(c: ThemeSpec, dark: Boolean): ThemePalette =
        styled(effectiveStyleFor(c.id ?: "", c.typography),
            c.palette(dark, if (c.schedule != null) ThemeSchedule.minuteOfDay() else null, variantChoice), dark)
    /** Theme ĐANG dùng (IME): [base] = [basePalette] hoặc màu resource cho Hệ thống. */
    fun styledCurrent(base: ThemePalette, dark: Boolean): ThemePalette = styled(effectiveKeyStyle, base, dark)

    /** "Chép JSON": theme thực thấy (gồm tuỳ chỉnh) dạng đặc tả đầy đủ — miễn phí. */
    fun exportSpec(t: KeyboardTheme, baseLight: ThemePalette, baseDark: ThemePalette): ThemeSpec =
        ThemeSpec.export(t.id, t.spec?.nameVi ?: t.viTitle, t.spec?.nameEn ?: if (t == KeyboardTheme.GLASS) "Glass" else "System",
            styled(t, baseLight, false), styled(t, baseDark, true), effectiveStyleFor(t))
            .let { e ->   // Kính: gradient giả lập riêng Android (không phải "bg2" của theme) ⇒ không xuất, như iOS
                if (t != KeyboardTheme.GLASS) e else e.copy(light = e.light.copy(bg2 = null), dark = e.dark?.copy(bg2 = null))
            }
            .copy(schedule = t.spec?.schedule, tags = t.spec?.tags, buddy = t.spec?.buddy, variant = t.spec?.variant,   // đi nguyên (bản vá không có)
                particles = t.spec?.particles, keywords = t.spec?.keywords)
    fun exportSpec(c: ThemeSpec): ThemeSpec = ThemeSpec.export(c.id, c.nameVi, c.nameEn, styledCustom(c, false),
        styledCustom(c, true), effectiveStyleFor(c.id ?: "", c.typography)).copy(schedule = c.schedule, tags = c.tags, buddy = c.buddy,
        variant = c.variant, particles = c.particles, keywords = c.keywords)

    fun toMap(): Map<String, Any> = mapOf(Keys.KEYBOARD_THEME to themeId, Keys.WALLPAPER_ENABLED to wallpaper,
        Keys.WALLPAPER_DIM to dim, Keys.WALLPAPER_BLUR to blur, Keys.WALLPAPER_VERSION to version,
        Keys.KEYBOARD_TRANSPARENCY to keyboardTransparency, Keys.KEY_LABEL_TRANSPARENCY to labelTransparency,
        Keys.SYSTEM_MATERIAL_YOU to materialYou,
        ZodiacSign.KEY to variantChoice.zodiac.id, PrideFlag.KEY to variantChoice.pride.id,
        Keys.KEY_STYLES to KeyStyleStore.serialize(keyStyles),
        // IME chỉ đọc theme tự tạo đang chọn — bản chuẩn hoá ở khoá riêng ("" = không có).
        Keys.ACTIVE_THEME_SPEC to (custom?.canonical ?: "")) +
        (crop?.let { mapOf(Keys.WALLPAPER_CROP to it.serialize()) } ?: emptyMap())

    companion object {
        /** Palette sau tuỳ chỉnh (vá → màu chữ/phím → màu nhấn) — y hệt iOS ThemeSettings.styled. */
        fun styled(st: KeyStyle, base: ThemePalette, dark: Boolean): ThemePalette =
            st.applyAccent(st.applyColors(st.applyPatch(base, dark)))

        /**
         * Đọc + chuyển đổi trong bộ nhớ ([KeyStyleStore.migrate] — thuần; IME gọi mỗi lần dựng view).
         * App ghi bản đã chuyển một lần ([needsMigration] ⇒ lưu lại, xoá khoá cũ).
         */
        fun load(get: (String) -> Any?): ThemeSettings {
            val m = KeyStyleStore.migrate(get(Keys.KEYBOARD_THEME) as? String,
                KeyStyleStore.parse(get(Keys.KEY_STYLES) as? String), KeyStyleStore.loadLegacy(get))
            return loadWith(get, m)
        }

        /** Cần ghi bản chuyển đổi (khoá chung cũ còn / theme "Trắng hồng"). */
        fun needsMigration(get: (String) -> Any?) =
            KeyStyleStore.needsMigration(get(Keys.KEYBOARD_THEME) as? String, KeyStyleStore.hasLegacy(get))

        private fun loadWith(get: (String) -> Any?, m: KeyStyleStore.Migrated): ThemeSettings {
            // Id có sẵn ⇒ theme đó; id theme tự tạo ⇒ đọc (và kiểm lại) bản app đã chuẩn hoá; id lạ / đã bỏ /
            // dữ liệu hỏng ⇒ Hệ thống, không crash.
            val raw = m.theme
            val builtin = KeyboardTheme.entries.firstOrNull { it.id == raw }
            val custom = if (builtin == null && raw != null && KeyStyleStore.validId(raw))
                CustomThemeStore.active(get(Keys.ACTIVE_THEME_SPEC) as? String, raw) else null
            return ThemeSettings(
                theme = builtin ?: KeyboardTheme.SYSTEM,
                custom = custom,
                keyStyles = m.styles,
                wallpaper = get(Keys.WALLPAPER_ENABLED) as? Boolean ?: false,
                dim = ((get(Keys.WALLPAPER_DIM) as? Number)?.toInt() ?: 30).coerceIn(0, 80),
                blur = ((get(Keys.WALLPAPER_BLUR) as? Number)?.toInt() ?: 0).coerceIn(0, 20),
                version = (get(Keys.WALLPAPER_VERSION) as? Number)?.toLong() ?: 0,
                keyboardTransparency = KeyboardTransparency.clamp((get(Keys.KEYBOARD_TRANSPARENCY) as? Number)?.toInt() ?: 0),
                labelTransparency = KeyboardTransparency.clamp((get(Keys.KEY_LABEL_TRANSPARENCY) as? Number)?.toInt() ?: 0),
                crop = WallpaperCrop.parse(get(Keys.WALLPAPER_CROP) as? String),
                materialYou = get(Keys.SYSTEM_MATERIAL_YOU) as? Boolean ?: true,
                variantChoice = ThemeVariantChoice.load(get),
            )
        }

        /**
         * App (khởi động): theme tự tạo đang chọn đồng bộ lại với kho (sửa / xoá qua sao lưu); mất khỏi kho
         * ⇒ về Hệ thống. Trả bản cần ghi, hoặc null nếu không đổi.
         */
        fun refreshCustom(get: (String) -> Any?): ThemeSettings? {
            val raw = get(Keys.KEYBOARD_THEME) as? String ?: return null
            if (KeyboardTheme.entries.any { it.id == raw } || raw == KeyStyleStore.REMOVED_PURE_WHITE) return null
            val s = load(get)
            val fresh = CustomThemeStore.parse(get(Keys.CUSTOM_THEMES) as? String)[raw]
            if (fresh == s.custom) return null
            return if (fresh != null) s.copy(theme = KeyboardTheme.SYSTEM, custom = fresh) else s.copy(theme = KeyboardTheme.SYSTEM, custom = null)
        }
    }
}

/** Toán ảnh nền thuần (test JVM): cỡ lưu, inSampleSize, mờ hộp 3 lượt ≈ Gauss. */
object WallpaperMath {
    const val MAX_EDGE = 1080
    const val MAX_BYTES = 400_000
    /** Bản gốc giữ để chỉnh khung về sau — cạnh dài ≤ chừng này. */
    const val SOURCE_MAX_EDGE = 2048

    /**
     * Cỡ px ảnh nướng cho IME từ bản gốc iw×ih + khung [crop] (null = cả ảnh, như cũ).
     * Mật độ điểm ảnh = đúng bản cũ (cả ảnh thu ≤[MAX_EDGE]) × zoom, kẹp cạnh dài ≤[MAX_EDGE]
     * và không phóng to ⇒ ở khung mặc định (zoom 1) IME giải ĐÚNG bằng số điểm ảnh như trước;
     * zoom vào thì nét hơn nhưng không bao giờ vượt trần cũ (file ≤1080 px).
     */
    fun bakedSize(iw: Int, ih: Int, crop: WallpaperCrop?): Pair<Int, Int> {
        if (crop == null || iw <= 0 || ih <= 0) return targetSize(iw, ih)
        val r = crop.pixelRect(iw, ih)
        val cw = r[2] - r[0]; val ch = r[3] - r[1]
        val base = minOf(1.0, MAX_EDGE.toDouble() / maxOf(iw, ih))
        val s = minOf(1.0, base * crop.zoom(iw, ih), MAX_EDGE.toDouble() / maxOf(cw, ch))
        return maxOf(1, Math.round(cw * s).toInt()) to maxOf(1, Math.round(ch * s).toInt())
    }

    /**
     * Ước lượng cỡ px vùng bàn phím dọc khi IME chưa từng đo (xem [Keys.IME_PORTRAIT_SIZE]):
     * vùng phím + strip gợi ý mở + đệm thanh điều hướng.
     */
    fun estimatePortraitPx(screenShortPx: Int, density: Float, keyAreaDp: Float, stripDp: Float, navPx: Int): Pair<Int, Int> =
        screenShortPx to Math.round((keyAreaDp + stripDp) * density + navPx)

    /** "w×h" → cặp px dương, sai ⇒ null. */
    fun parseSize(s: String?): Pair<Int, Int>? {
        val p = s?.split("x")?.mapNotNull { it.trim().toIntOrNull() } ?: return null
        return if (p.size == 2 && p[0] > 0 && p[1] > 0 && p[0] < 20000 && p[1] < 20000) p[0] to p[1] else null
    }

    /** Cỡ lưu: cạnh dài ≤ [maxEdge], giữ tỉ lệ, không phóng to. */
    fun targetSize(w: Int, h: Int, maxEdge: Int = MAX_EDGE): Pair<Int, Int> {
        val long = maxOf(w, h)
        if (long <= maxEdge) return w to h
        val s = maxEdge.toDouble() / long
        return maxOf(1, Math.round(w * s).toInt()) to maxOf(1, Math.round(h * s).toInt())
    }

    /** inSampleSize (lũy thừa 2) lớn nhất mà ảnh giải ra vẫn ≥ req ở cả hai chiều. */
    fun sampleSize(srcW: Int, srcH: Int, reqW: Int, reqH: Int): Int {
        var s = 1
        while (srcW / (s * 2) >= reqW && srcH / (s * 2) >= reqH) s *= 2
        return s
    }

    /** Cỡ cần giải để aspect-fill view vw×vh px (kẹp ≤ bản lưu). */
    fun fillSize(imgW: Int, imgH: Int, vw: Int, vh: Int): Pair<Int, Int> {
        if (vw <= 0 || vh <= 0 || imgW <= 0 || imgH <= 0) return imgW to imgH
        val s = maxOf(vw.toDouble() / imgW, vh.toDouble() / imgH).coerceAtMost(1.0)
        return maxOf(1, Math.ceil(imgW * s).toInt()) to maxOf(1, Math.ceil(imgH * s).toInt())
    }

    /**
     * Vùng ảnh THẤY ĐƯỢC khi aspect-fill (center-crop) view vw×vh: [left, top, right, bottom]
     * theo px ảnh gốc — IME chỉ giải vùng này (BitmapRegionDecoder), không giải cả ảnh.
     */
    fun visibleCrop(imgW: Int, imgH: Int, vw: Int, vh: Int): IntArray {
        if (vw <= 0 || vh <= 0 || imgW <= 0 || imgH <= 0) return intArrayOf(0, 0, imgW, imgH)
        val s = maxOf(vw.toDouble() / imgW, vh.toDouble() / imgH)
        val cw = minOf(imgW, Math.ceil(vw / s - 1e-9).toInt().coerceAtLeast(1))
        val ch = minOf(imgH, Math.ceil(vh / s - 1e-9).toInt().coerceAtLeast(1))
        val l = (imgW - cw) / 2; val t = (imgH - ch) / 2
        return intArrayOf(l, t, l + cw, t + ch)
    }

    /**
     * Kế hoạch giải của IME cho file w×h trên view vw×vh: [left, top, right, bottom, inSampleSize]
     * — chỉ vùng thấy được (cắt giữa), sample vừa phủ view. File đã nướng theo khung ⇒ vùng =
     * gần cả file ở hướng dọc, dải giữa ([WallpaperCrop.landscape]) ở hướng ngang.
     */
    fun decodePlan(w: Int, h: Int, vw: Int, vh: Int): IntArray {
        val c = visibleCrop(w, h, vw, vh)
        val (needW, needH) = fillSize(w, h, vw, vh)
        return intArrayOf(c[0], c[1], c[2], c[3], sampleSize(w, h, needW, needH))
    }

    /** Mờ hộp 3 lượt (ngang + dọc) trên ARGB — thay RenderScript đã bỏ. In-place. */
    fun blur(px: IntArray, w: Int, h: Int, radius: Int) {
        if (radius <= 0 || w <= 0 || h <= 0) return
        val tmp = IntArray(px.size)
        val r = maxOf(1, radius / 2)   // 3 lượt hộp bán kính r ≈ Gauss σ≈radius
        repeat(3) {
            boxPass(px, tmp, w, h, r, horizontal = true)
            boxPass(tmp, px, w, h, r, horizontal = false)
        }
    }

    private fun boxPass(src: IntArray, dst: IntArray, w: Int, h: Int, r: Int, horizontal: Boolean) {
        val lines = if (horizontal) h else w
        val len = if (horizontal) w else h
        val div = 2 * r + 1
        for (line in 0 until lines) {
            fun idx(i: Int): Int { val k = i.coerceIn(0, len - 1); return if (horizontal) line * w + k else k * w + line }
            var sa = 0; var sr = 0; var sg = 0; var sb = 0
            for (i in -r..r) { val c = src[idx(i)]; sa += c ushr 24; sr += (c shr 16) and 0xFF; sg += (c shr 8) and 0xFF; sb += c and 0xFF }
            for (i in 0 until len) {
                dst[idx(i)] = ((sa / div) shl 24) or ((sr / div) shl 16) or ((sg / div) shl 8) or (sb / div)
                val out = src[idx(i - r)]; val inn = src[idx(i + r + 1)]
                sa += (inn ushr 24) - (out ushr 24)
                sr += ((inn shr 16) and 0xFF) - ((out shr 16) and 0xFF)
                sg += ((inn shr 8) and 0xFF) - ((out shr 8) and 0xFF)
                sb += (inn and 0xFF) - (out and 0xFF)
            }
        }
    }
}
