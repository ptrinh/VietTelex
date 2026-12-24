package com.viettelex.android.translate

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.w3c.dom.Element
import java.io.File
import java.util.Properties
import javax.xml.parsers.DocumentBuilderFactory

/**
 * Manifest ĐÃ GỘP (gồm manifest thư viện): phần gửi số liệu chẩn đoán của ML Kit (datatransport —
 * JobService + receiver lên lịch upload) phải chạy ở process ":settings", không ở process bàn phím
 * (process chính). Manifest thư viện không đặt android:process ⇒ thiếu override trong manifest app
 * là chúng lặng lẽ quay về process bàn phím. Kèm: MlKitInitProvider vẫn bị gỡ, IME vẫn ở process chính.
 */
class MlKitTelemetryProcessTest {
    private val androidNs = "http://schemas.android.com/apk/res/android"

    /** AGP ghi đường dẫn manifest đã gộp vào test_config.properties (isIncludeAndroidResources = true). */
    private fun mergedManifest(): File {
        val props = javaClass.classLoader!!.getResourceAsStream("com/android/tools/test_config.properties")
        if (props != null) {
            val p = Properties().apply { props.use { load(it) } }
            p.getProperty("android_merged_manifest")?.let { File(it) }?.takeIf { it.exists() }?.let { return it }
        }
        // Dự phòng: tìm trong build/intermediates của module app (bản debug).
        val build = listOf(File("build/intermediates"), File("app/build/intermediates")).firstOrNull { it.exists() }
        val found = build?.walkTopDown()?.firstOrNull {
            it.name == "AndroidManifest.xml" && it.path.contains("merged_manifest") && it.path.contains("debug", ignoreCase = true)
        }
        assertNotNull("không tìm thấy manifest đã gộp (test_config.properties / build/intermediates)", found)
        return found!!
    }

    private val manifestFile by lazy { mergedManifest() }

    /** Chẩn đoán: mọi AndroidManifest.xml trong build/intermediates (đường dẫn). */
    private fun candidates(): String {
        val build = listOf(File("build/intermediates"), File("app/build/intermediates")).firstOrNull { it.exists() }
        return build?.walkTopDown()?.filter { it.name == "AndroidManifest.xml" }?.joinToString("\n") { it.path } ?: "(không có build/intermediates)"
    }

    private fun components(): Map<String, Element> {
        val doc = DocumentBuilderFactory.newInstance().apply { isNamespaceAware = true }
            .newDocumentBuilder().parse(manifestFile)
        val app = doc.getElementsByTagName("application").item(0) as Element
        val out = HashMap<String, Element>()
        val kids = app.childNodes
        for (i in 0 until kids.length) {
            val e = kids.item(i) as? Element ?: continue
            if (e.tagName in setOf("activity", "service", "receiver", "provider")) out[e.getAttributeNS(androidNs, "name")] = e
        }
        return out
    }

    private fun Element.process(): String = getAttributeNS(androidNs, "process")

    private fun Element.dump(): String = (0 until attributes.length).joinToString(" ") {
        val a = attributes.item(it); "${a.nodeName}=${a.nodeValue}"
    }

    @Test fun telemetryUploadRunsInSettingsProcess() {
        val c = components()
        val job = c[JOB_SERVICE]
        assertNotNull("$JOB_SERVICE phải có trong manifest đã gộp (ML Kit còn kéo datatransport)", job)
        assertEquals("$manifestFile: ${job!!.dump()}\nCANDIDATES:\n${candidates()}", ":settings", job.process())
        // merge giữ thuộc tính của thư viện (không thay cả phần tử)
        assertEquals("android.permission.BIND_JOB_SERVICE", job.getAttributeNS(androidNs, "permission"))
        assertEquals("false", job.getAttributeNS(androidNs, "exported"))
        c[ALARM_RECEIVER]?.let { assertEquals(":settings", it.process()) }
        // Mọi thành phần lên lịch/gửi của datatransport (kể cả bản thư viện mới thêm) — không ở process chính.
        val strays = c.filter { (n, e) -> n.startsWith(SCHEDULING_PKG) && e.process() != ":settings" }.keys
        assertTrue("thành phần datatransport chạy trong process bàn phím: $strays", strays.isEmpty())
    }

    @Test fun mlKitNotAutoInitialisedAndImeInMainProcess() {
        val c = components()
        assertNull("MlKitInitProvider phải bị gỡ (tools:node=remove) — $manifestFile: ${c[MLKIT_INIT_PROVIDER]?.dump()}",
            c[MLKIT_INIT_PROVIDER])
        val ime = c[".ime.VietTelexIME"] ?: c.entries.first { it.key.endsWith(".ime.VietTelexIME") }.value
        assertEquals("", ime.process())
    }

    private companion object {
        const val SCHEDULING_PKG = "com.google.android.datatransport.runtime.scheduling."
        const val JOB_SERVICE = SCHEDULING_PKG + "jobscheduling.JobInfoSchedulerService"
        const val ALARM_RECEIVER = SCHEDULING_PKG + "jobscheduling.AlarmManagerSchedulerBroadcastReceiver"
        const val MLKIT_INIT_PROVIDER = "com.google.mlkit.common.internal.MlKitInitProvider"
    }
}
