package com.viettelex.keyboard

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test

/** Ảnh clipboard (#193 mục 4): luật thuần [ClipImages] + mục ảnh trong [ClipboardHistory] + luồng session. */
class ClipImagesTests {
    @Before fun setUp() { TestAssets.install(); PlusGate.paywallEnabled = false }
    @org.junit.After fun tearDown() { PlusGate.paywallEnabled = PlusConfig.PAYWALL_ENABLED }

    private val png = "0123456789abcdef0123456789abcdef.png"
    private fun img(i: Int) = ClipImages.key(String.format("%032x.jpg", i))

    // MARK: ClipImages

    @Test fun keyRoundTripAndSafeNames() {
        assertEquals(png, ClipImages.nameOf(ClipImages.key(png)))
        assertNull(ClipImages.nameOf("chữ thường"))
        assertNull(ClipImages.nameOf(ClipImages.KEY_PREFIX + "../../shared_prefs/x.png"))   // không ra ngoài thư mục
        assertNull(ClipImages.nameOf(ClipImages.KEY_PREFIX + "abc.exe"))
        assertTrue(ClipImages.isSafeName(ClipImages.fileName("ABCDEF0123456789ABCDEF0123456789FFFF", "png")))
        assertEquals(32 + 4, ClipImages.fileName("a".repeat(40), "png").length)
    }

    @Test fun mimeAndExt() {
        assertEquals("png", ClipImages.extFor("image/png"))
        assertEquals("jpg", ClipImages.extFor("IMAGE/JPEG"))
        assertEquals("gif", ClipImages.extFor("image/gif"))
        assertNull(ClipImages.extFor("image/heic"))                 // phải nén lại
        assertEquals("image/png", ClipImages.mimeFor(png))
        assertEquals("image/jpeg", ClipImages.mimeFor("x.jpg"))
        assertTrue(ClipImages.keepRaw("image/png", 1000))
        assertFalse(ClipImages.keepRaw("image/png", ClipImages.MAX_BYTES + 1))
        assertFalse(ClipImages.keepRaw("image/heic", 1000))
        assertFalse(ClipImages.keepRaw("image/png", 0))
    }

    @Test fun sampleSizeFitsBox() {
        assertEquals(1, ClipImages.sampleSize(800, 600, 2048, 2048))
        // ảnh chụp màn hình 1440×3200 → cạnh dài ≤ 2048
        val s = ClipImages.sampleSize(1440, 3200, 2048, 2048)
        assertEquals(2, s)
        // ảnh thu nhỏ 96×56 dp (~ 288×168 px)
        val t = ClipImages.sampleSize(1440, 3200, 288, 168)
        assertTrue(3200 / t <= 168 && 3200 / (t / 2) > 168)
        assertEquals(1, ClipImages.sampleSize(0, 100, 10, 10))
    }

    @Test fun routeChoosesCommitThenPasteMenu() {
        val img = arrayOf("image/*")
        assertEquals(ClipImages.Route.COMMIT, ClipImages.route(img, "image/png", hasConnection = true))
        assertEquals(ClipImages.Route.COMMIT, ClipImages.route(arrayOf("image/gif", "image/png"), "image/png", true))
        assertEquals(ClipImages.Route.COMMIT, ClipImages.route(arrayOf("*/*"), "image/jpeg", true))
        assertEquals(ClipImages.Route.PASTE_MENU, ClipImages.route(arrayOf("image/gif"), "image/png", true))
        assertEquals(ClipImages.Route.PASTE_MENU, ClipImages.route(null, "image/png", true))
        assertEquals(ClipImages.Route.PASTE_MENU, ClipImages.route(emptyArray(), "image/png", true))
        assertEquals(ClipImages.Route.NONE, ClipImages.route(img, "image/png", hasConnection = false))
        assertFalse(ClipImages.mimeMatches("text/plain", "image/png"))
        assertFalse(ClipImages.mimeMatches("image", "image/png"))
    }

    @Test fun orphansKeepReferencedAndFreshPending() {
        val now = 1_000_000L
        val files = listOf("a.png", "b.png", "c.png", "import.tmp")
        val pending = mapOf("b.png" to now - 1_000, "c.png" to now - ClipImages.PENDING_GRACE_MS)
        assertEquals(listOf("c.png", "import.tmp"), ClipImages.orphans(files, setOf("a.png"), pending, now))
    }

    // MARK: ClipboardHistory

    @Test fun imageItemsCappedOldestUnpinnedDropped() {
        val h = ClipboardHistory()
        h.add("chữ", 1)
        for (i in 1..ClipImages.MAX_IMAGES) assertTrue(h.add(img(i), 1L + i, sensitive = false))
        assertTrue(h.togglePin(img(1)))
        assertTrue(h.add(img(99), 100))
        assertEquals(ClipImages.MAX_IMAGES, h.imageCount())
        val names = h.imageNames()
        assertTrue(ClipImages.nameOf(img(1)) in names)       // ghim giữ
        assertFalse(ClipImages.nameOf(img(2)) in names)      // ảnh cũ nhất không ghim bị bỏ
        assertTrue(ClipImages.nameOf(img(99)) in names)
        assertTrue(h.contains("chữ"))                         // trần ảnh không đụng mục chữ
    }

    @Test fun imageItemNeverSensitiveAndRoundTrips() {
        val h = ClipboardHistory()
        assertTrue(h.add(img(7), 10, sensitive = true))
        val it = h.items(11).single()
        assertFalse(it.sensitive)
        assertEquals(ClipImages.nameOf(img(7)), it.image)
        assertNull(ClipboardHistory.Item("chữ", 1, false, false).image)
        val back = ClipboardHistory.deserialize(h.serialize())
        assertEquals(setOf(ClipImages.nameOf(img(7))), back.imageNames())
        // khoá ảnh hỏng trong file ⇒ bỏ (không bao giờ thành đường dẫn lạ)
        val bad = "10\t0\t0\t" + ClipImages.KEY_PREFIX + "../x.png\n"
        assertEquals(0, ClipboardHistory.deserialize(bad).size)
        assertFalse(h.add(ClipImages.KEY_PREFIX + "../x.png", 12))
    }

    @Test fun imageItemsExpireWithTtlAndClear() {
        val h = ClipboardHistory(ttlMs = 1000)
        h.add(img(1), 0); h.add(img(2), 500); h.togglePin(img(2))
        assertTrue(h.prune(2000))
        assertEquals(setOf(ClipImages.nameOf(img(2))), h.imageNames())   // ghim không hết hạn
        h.add(img(3), 2000)
        h.clear()
        assertEquals(setOf(ClipImages.nameOf(img(2))), h.imageNames())   // "Xoá hết" giữ ghim
        h.removeAll()
        assertTrue(h.imageNames().isEmpty())
    }

    // MARK: session

    private class FakeClip : ClipboardSource {
        override var changeCount = 0
        var text: String? = null
        var image: String? = null
        var sensitive = false
        override fun hasText() = text != null
        override fun readText() = text ?: image?.let { "content://media/external/images/media/1234" }
        override fun isSensitive() = sensitive
        override fun imageMime() = image
        override fun hasImage() = image != null
        fun copyText(s: String) { text = s; image = null; changeCount++ }
        fun copyImage(mime: String = "image/png") { text = null; image = mime; changeCount++ }
    }

    private var now = 1_000_000L
    private val clip = FakeClip()
    private fun session(settings: KeyboardSettings = KeyboardSettings(), traits: FieldTraits = FieldTraits()) =
        KeyboardSession(UserLangModel(), clip) { now }.also { it.startInput(settings, traits) }

    @Test fun imageClipOffersImagePasteCardWithoutChips() {
        val s = session(); val p = MockProxy()
        clip.copyImage()
        val set = s.suggestionsNow(p)!!
        assertTrue(set.paste)
        assertTrue(set.pasteIsImage)
        assertTrue(set.clipChips.isEmpty())                    // URI "…/1234" không thành chip số
        assertTrue(s.clipIsImage())
        // chạm ⇒ đã dùng, không chèn chữ (IME chèn ảnh)
        s.acceptSuggestion(SuggestionSet.PASTE_IMAGE_TOKEN, p)
        assertEquals("", p.text)
        now += 3000; s.invalidatePasteCache()
        assertFalse(s.suggestionsNow(p)!!.paste)
        // copy chữ ⇒ thẻ Dán thường
        clip.copyText("xin chào"); now += 3000; s.invalidatePasteCache()
        val t = s.suggestionsNow(p)!!
        assertTrue(t.paste); assertFalse(t.pasteIsImage)
        assertTrue(t.signature() != set.signature())
    }

    @Test fun numericPadNeverOffersImageNorPastesUri() {
        val s = session(traits = FieldTraits(numericPad = true)); val p = MockProxy()
        clip.copyImage()
        assertEquals("", s.pasteFiltered(p) { it.filter(Char::isDigit) })   // không chèn "1234" từ URI
        assertEquals("", p.text)
        val s2 = session(traits = FieldTraits(numericPad = true))
        clip.copyImage()
        assertFalse(s2.suggestionsNow(MockProxy())?.pasteIsImage == true)
    }

    @Test fun pasteTokenOnImageClipInsertsNothing() {
        val s = session(); val p = MockProxy()
        clip.copyImage()
        s.acceptSuggestion(SuggestionSet.PASTE_TOKEN, p)
        assertEquals("", p.text)
    }

    @Test fun imageRecordRulesFollowHistorySwitchIncognitoSecureSensitive() {
        val s = session()
        clip.copyImage("image/jpeg")
        assertNull(s.imageToRecord(fieldSecure = false))       // lịch sử tắt ⇒ 0 chi phí, không lưu
        s.clipHistory = ClipboardHistory()
        assertEquals("image/jpeg", s.imageToRecord(fieldSecure = false))
        assertNull(s.imageToRecord(fieldSecure = true))
        clip.sensitive = true
        assertNull(s.imageToRecord(fieldSecure = false))
        clip.sensitive = false
        assertFalse(s.recordClip(fieldSecure = false))          // clip ảnh không ghi chuỗi URI như chữ
        assertEquals(0, s.clipHistory!!.size)
        val name = String.format("%032x.jpg", 5)
        assertTrue(s.addImageClip(name))
        assertFalse(s.addImageClip(name, onlyIfNew = true))
        assertEquals(setOf(name), s.clipHistory!!.imageNames())
        val inc = session(settings = KeyboardSettings(incognito = true))
        inc.clipHistory = ClipboardHistory()
        assertNull(inc.imageToRecord(fieldSecure = false))
        assertFalse(inc.addImageClip(name))
        clip.copyText("chữ")
        assertNull(s.imageToRecord(fieldSecure = false))
    }

    @Test fun selfSetClipIsNotOffered() {
        val s = session(); val p = MockProxy()
        clip.copyImage()
        s.markClipUsed()                                        // bàn phím tự đặt clip (dán ảnh lịch sử)
        assertFalse(s.suggestionsNow(p)!!.paste)
    }
}
