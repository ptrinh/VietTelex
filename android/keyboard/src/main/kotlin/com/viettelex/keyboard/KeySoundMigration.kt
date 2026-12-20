package com.viettelex.keyboard

/**
 * Migration MỘT LẦN cho #210 (Android 1.6.46): "Âm thanh phím" TẮT trước đây = click hệ thống
 * (AudioManager.playSoundEffect), trùng với kiểu "Hệ thống"; từ 1.6.46 TẮT = im hẳn.
 *
 * Để không ai đột nhiên mất tiếng: lần chạy đầu sau khi cập nhật, nếu [Keys.KEY_SOUND] đang TẮT
 * (ghi rõ hay theo mặc định) VÀ click hệ thống thực sự kêu được ([systemClickOn] — Android:
 * Settings.System.SOUND_EFFECTS_ENABLED == 1, đúng điều kiện AudioManager.playSoundEffect(int) kiểm
 * tra trước khi phát) ⇒ BẬT + kiểu "Hệ thống" (nghe y như cũ). Click hệ thống tắt ⇒ giữ TẮT (trước
 * không nghe gì, giờ cũng không). Đã BẬT ⇒ không đổi. Cài mới ([freshInstall], chưa từng cập nhật)
 * ⇒ không đổi: người mới nhận mặc định mới (TẮT = im), và không ghi [Keys.KEY_SOUND] — key đó là dấu
 * hiệu "người dùng cũ" của onboarding ([OnboardingFlow.upgradeWrites]). Luôn ghi cờ [Keys.KEY_SOUND_OFF_MIGRATED] ⇒
 * lần sau chỉ một lần đọc bool.
 *
 * Thuần (không Android) để test; nơi gọi: VTPrefs.migrateKeySoundOff (IME onCreate + app).
 */
object KeySoundMigration {
    /** Các key cần ghi (gồm cờ), hoặc null nếu đã chạy rồi. */
    fun plan(get: (String) -> Any?, systemClickOn: Boolean, freshInstall: Boolean): Map<String, Any>? {
        if (get(Keys.KEY_SOUND_OFF_MIGRATED) == true) return null
        val on = get(Keys.KEY_SOUND) as? Boolean ?: false
        if (on || !systemClickOn || freshInstall) return mapOf(Keys.KEY_SOUND_OFF_MIGRATED to true)
        return mapOf(
            Keys.KEY_SOUND_OFF_MIGRATED to true,
            Keys.KEY_SOUND to true,
            Keys.KEY_SOUND_STYLE to KeySoundStyle.SYSTEM.id,
        )
    }
}
