import com.viettelex.keyboard.*
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertTrue

/** Issue #183: "Gõ tắt phụ âm" — pref → KeyboardSettings → EngineBridge, cả Telex lẫn VNI; mặc định TẮT. */
class ConsonantShorthandSettingTest {
    @Test fun offByDefault() {
        assertFalse(KeyboardSettings().consonantShorthand)
        assertEquals("fog", EngineBridge(KeyboardSettings()).composeTrial("fog"))
    }

    @Test fun prefReachesTheEngine() {
        val s = KeyboardSettings.load { if (it == "consonantShorthand") true else null }
        assertTrue(s.consonantShorthand)
        assertEquals("phong", EngineBridge(s).composeTrial("fog"))
        assertEquals("phà", EngineBridge(s.copy(vniMode = true)).composeTrial("fa2"))
    }

    @Test fun applySettingsTakesEffectOnLiveBridge() {
        val b = EngineBridge(KeyboardSettings())
        b.applySettings(KeyboardSettings(consonantShorthand = true))
        assertEquals("năng", b.composeTrial("nawg"))
    }

    @Test fun engineKeyAndBackup() {
        assertEquals("consonantShorthand", Keys.CONSONANT_SHORTHAND)
        assertTrue(Keys.CONSONANT_SHORTHAND in Keys.ENGINE_KEYS)
        assertTrue(BackupSettings.all.any { it.key == Keys.CONSONANT_SHORTHAND })
    }
}
