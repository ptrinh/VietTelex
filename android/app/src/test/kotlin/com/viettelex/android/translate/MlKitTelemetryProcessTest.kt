package com.viettelex.android.translate

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.w3c.dom.Element
import java.io.File
import javax.xml.parsers.DocumentBuilderFactory

/**
 * Manifest ĐÃ GỘP (gồm manifest thư viện): phần gửi số liệu chẩn đoán của ML Kit (datatransport —
 * JobService + receiver lên lịch upload) phải chạy ở process ":settings", không ở process bàn phím
 * (process chính). Manifest thư viện không đặt android:process ⇒ thiếu override trong manifest app
 * là chúng lặng lẽ quay về process bàn phím. Kèm: MlKitInitProvider vẫn bị gỡ, IME vẫn ở process chính.
 */
class MlKitTelemetryProcessTest {
    private val androidNs = "http://schemas.android.com/apk/res/android"

    /**
     * Manifest của APK debug (processDebugManifestForPackage; dự phòng: processDebugManifest) — KHÔNG
     * dùng manifest của unit test (test_config.properties / processDebugUnitTestManifest): bản đó gộp
     * lại manifest thư viện mà không áp override tools: của app (đo trên CI 24/12/2026: JobService
     * không có process, MlKitInitProvider còn nguyên) ⇒ không phản ánh app thật.
     */
    private fun mergedManifest(): File {
        val build = listOf(File("build/intermediates"), File("app/build/intermediates")).firstOrNull { it.exists() }
        assertNotNull("không có build/intermediates", build)
        val found = listOf(
            "packaged_manifests/debug/processDebugManifestForPackage/AndroidManifest.xml",
            "merged_manifests/debug/processDebugManifest/AndroidManifest.xml",
        ).map { File(build, it) }.firstOrNull { it.exists() }
        assertNotNull("không tìm thấy manifest đã gộp của APK debug trong $build", found)
        return found!!
    }

    private val manifestFile by lazy { mergedManifest() }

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
        assertEquals("$manifestFile: ${job!!.dump()}", ":settings", job.process())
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
