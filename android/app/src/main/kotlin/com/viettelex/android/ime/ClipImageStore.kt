package com.viettelex.android.ime

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.net.Uri
import android.util.Log
import androidx.core.content.FileProvider
import com.viettelex.keyboard.ClipImages
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.InputStream
import java.security.MessageDigest
import java.util.concurrent.ConcurrentHashMap

/**
 * Byte ảnh clipboard trong bộ nhớ riêng của app (#193 mục 4). Quyền đọc URI của clip chỉ tạm thời
 * ⇒ chép sang [dir]; chia sẻ cho ô đang gõ qua FileProvider "${applicationId}.export" (path "clip" /
 * "clip_paste" trong export_paths.xml). Luật (trần, tên, dọn) ở [ClipImages] (thuần, có test).
 *
 * MỌI hàm đọc/ghi/giải mã chạy trên worker của IME — trừ [uriFor] (chỉ dựng URI, lúc chạm).
 * Lịch sử tắt ⇒ không tạo instance (0 chi phí).
 */
class ClipImageStore(private val ctx: Context, val dir: File) {
    /** Tên file vừa chép, chưa chắc đã vào lịch sử (main thêm sau) → lúc chép; [sweep] không xoá trong hạn chờ. */
    private val pending = ConcurrentHashMap<String, Long>()

    fun file(name: String): File? = if (ClipImages.isSafeName(name)) File(dir, name) else null

    /**
     * Chép ảnh [uri] ([mime]) vào [dir]: ≤ [ClipImages.MAX_BYTES] và định dạng giữ được ⇒ byte gốc
     * (giữ cả GIF động); không ⇒ giải mã thu nhỏ cạnh dài ≤ [ClipImages.MAX_SIDE] rồi nén JPEG/PNG.
     * Tên = hash nội dung (cùng ảnh ⇒ cùng mục). Trả tên file; null = không đọc được / quá lớn.
     * [transient] ⇒ xoá file cũ trong thư mục trước (bản chép tạm khi lịch sử tắt — chỉ giữ một).
     */
    fun import(uri: Uri, mime: String, transient: Boolean = false): String? = try {
        if (!dir.isDirectory && !dir.mkdirs()) null
        else {
            if (transient) dir.listFiles()?.forEach { it.delete() }
            (copyRaw(uri, mime) ?: reencode(uri))?.also { pending[it] = System.currentTimeMillis() }
        }
    } catch (e: Exception) {
        Log.w(TAG, "clip image import: ${e.javaClass.simpleName}"); null
    } catch (e: OutOfMemoryError) {
        Log.w(TAG, "clip image import: OOM"); null
    }

    private fun copyRaw(uri: Uri, mime: String): String? {
        val ext = ClipImages.extFor(mime) ?: return null
        val tmp = File(dir, "import.tmp")
        val md = MessageDigest.getInstance("SHA-1")
        var size = 0L
        val input = ctx.contentResolver.openInputStream(uri) ?: return null
        input.use { inp ->
            tmp.outputStream().use { out ->
                val buf = ByteArray(64 * 1024)
                while (true) {
                    val n = inp.read(buf)
                    if (n < 0) break
                    size += n
                    if (size > ClipImages.MAX_BYTES) { out.close(); tmp.delete(); return null }
                    md.update(buf, 0, n); out.write(buf, 0, n)
                }
            }
        }
        if (!ClipImages.keepRaw(mime, size) || !isImage(tmp)) { tmp.delete(); return null }
        return commit(tmp, ClipImages.fileName(hex(md.digest()), ext))
    }

    /** Ảnh quá trần / định dạng lạ (HEIC…): giải mã có inSampleSize (RAM có trần) rồi nén lại. */
    private fun reencode(uri: Uri): String? {
        val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        open(uri)?.use { BitmapFactory.decodeStream(it, null, bounds) } ?: return null
        if (bounds.outWidth <= 0 || bounds.outHeight <= 0) return null
        val opts = BitmapFactory.Options().apply {
            inSampleSize = ClipImages.sampleSize(bounds.outWidth, bounds.outHeight, ClipImages.MAX_SIDE, ClipImages.MAX_SIDE)
        }
        val bmp = open(uri)?.use { BitmapFactory.decodeStream(it, null, opts) } ?: return null
        val bytes = try {
            val alpha = bmp.hasAlpha()
            val out = ByteArrayOutputStream()
            bmp.compress(if (alpha) Bitmap.CompressFormat.PNG else Bitmap.CompressFormat.JPEG, 85, out)
            if (out.size() > ClipImages.MAX_BYTES && !alpha) { out.reset(); bmp.compress(Bitmap.CompressFormat.JPEG, 65, out) }
            out.toByteArray().also { if (it.size > ClipImages.MAX_BYTES) return null } to (if (alpha) "png" else "jpg")
        } finally { bmp.recycle() }
        val name = ClipImages.fileName(hex(MessageDigest.getInstance("SHA-1").digest(bytes.first)), bytes.second)
        val tmp = File(dir, "import.tmp")
        tmp.writeBytes(bytes.first)
        return commit(tmp, name)
    }

    private fun open(uri: Uri): InputStream? = ctx.contentResolver.openInputStream(uri)

    private fun isImage(f: File): Boolean {
        val o = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        BitmapFactory.decodeFile(f.path, o)
        return o.outWidth > 0 && o.outHeight > 0
    }

    private fun commit(tmp: File, name: String): String? {
        val dst = File(dir, name)
        if (dst.exists()) { tmp.delete(); dst.setLastModified(System.currentTimeMillis()); return name }
        return if (tmp.renameTo(dst)) name else { tmp.delete(); null }
    }

    /** Xoá file không còn mục lịch sử nào trỏ tới (xoá mục / "Xoá hết" / hết hạn / vượt trần). */
    fun sweep(referenced: Set<String>) {
        val names = dir.list() ?: return
        val now = System.currentTimeMillis()
        for (n in referenced) pending.remove(n)
        for (n in ClipImages.orphans(names.toList(), referenced, pending, now)) {
            File(dir, n).delete(); pending.remove(n)
        }
    }

    /** Lịch sử tắt: xoá cả thư mục. */
    fun deleteAll() {
        pending.clear()
        dir.listFiles()?.forEach { it.delete() }
        dir.delete()
    }

    /** Ảnh thu nhỏ vừa hộp [maxW]×[maxH] px cho bảng clipboard (worker). */
    fun thumbnail(name: String, maxW: Int, maxH: Int): Bitmap? = try {
        val f = file(name)?.takeIf { it.isFile }
        if (f == null) null else {
            val b = BitmapFactory.Options().apply { inJustDecodeBounds = true }
            BitmapFactory.decodeFile(f.path, b)
            val o = BitmapFactory.Options().apply { inSampleSize = ClipImages.sampleSize(b.outWidth, b.outHeight, maxW, maxH) }
            BitmapFactory.decodeFile(f.path, o)
        }
    } catch (_: Exception) { null } catch (_: OutOfMemoryError) { null }

    /** URI FileProvider của ảnh [name] — null nếu file không còn. */
    fun uriFor(name: String): Uri? = try {
        file(name)?.takeIf { it.isFile }?.let { FileProvider.getUriForFile(ctx, ctx.packageName + ".export", it) }
    } catch (e: Exception) {
        Log.w(TAG, "clip image uri: ${e.javaClass.simpleName}"); null
    }

    private fun hex(b: ByteArray): String = buildString(b.size * 2) { for (x in b) append(String.format("%02x", x)) }

    private companion object { const val TAG = "ClipImageStore" }
}
