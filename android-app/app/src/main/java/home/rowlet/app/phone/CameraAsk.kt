package home.rowlet.app.phone

import android.graphics.Bitmap
import android.util.Base64
import android.util.Log
import okhttp3.MediaType.Companion.toMediaType
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.RequestBody.Companion.toRequestBody
import org.json.JSONObject
import java.io.ByteArrayOutputStream
import java.util.concurrent.TimeUnit

/**
 * One-shot "What is this?" camera query.
 * - Takes only an in-memory thumbnail Bitmap (never written to disk).
 * - Scales down to max 768px, JPEG-encodes in memory, recycles Bitmap immediately,
 *   and zeroes the byte array in finally so the picture is NEVER kept.
 */
object CameraAsk {
    const val TAG = "RowletCamera"

    private val client = OkHttpClient.Builder()
        .connectTimeout(3000, TimeUnit.MILLISECONDS)
        .readTimeout(15000, TimeUnit.MILLISECONDS)
        .writeTimeout(10000, TimeUnit.MILLISECONDS)
        .build()

    data class Result(val ok: Boolean, val text: String)

    fun askAboutBitmap(
        bitmap: Bitmap,
        lanHost: String?,
        question: String = "What is this? Answer in one short sentence.",
    ): Result {
        var scaled: Bitmap? = null
        val jpegBytes: ByteArray = try {
            val maxSide = 768f
            val ratio = minOf(maxSide / bitmap.width.coerceAtLeast(1), maxSide / bitmap.height.coerceAtLeast(1), 1f)
            val w = (bitmap.width * ratio).toInt().coerceAtLeast(1)
            val h = (bitmap.height * ratio).toInt().coerceAtLeast(1)
            scaled = if (ratio < 1f) Bitmap.createScaledBitmap(bitmap, w, h, true) else bitmap
            val out = ByteArrayOutputStream()
            scaled.compress(Bitmap.CompressFormat.JPEG, 72, out)
            out.toByteArray()
        } finally {
            if (scaled != null && scaled !== bitmap) scaled.recycle()
            if (!bitmap.isRecycled) bitmap.recycle()
        }

        val sizeKb = (jpegBytes.size + 512) / 1024
        Log.i(TAG, "captured_in_memory_kb=$sizeKb persisted=false")

        try {
            val cleanHost = lanHost?.trim().orEmpty()
            if (cleanHost.isNotBlank()) {
                val url = "http://$cleanHost/vision"
                val payload = JSONObject().apply {
                    put("prompt", question)
                    put("image_jpeg_b64", Base64.encodeToString(jpegBytes, Base64.NO_WRAP))
                }.toString()
                val req = Request.Builder()
                    .url(url)
                    .post(payload.toRequestBody("application/json; charset=utf-8".toMediaType()))
                    .build()
                try {
                    client.newCall(req).execute().use { res ->
                        if (res.isSuccessful) {
                            val body = res.body?.string()?.trim().orEmpty()
                            if (body.isNotBlank()) {
                                Log.i(TAG, "vision_reply_len=${body.length} source=lan")
                                return Result(true, body)
                            }
                        } else {
                            Log.w(TAG, "vision_http=${res.code}")
                        }
                    }
                } catch (t: Throwable) {
                    Log.w(TAG, "vision_lan_unavailable", t)
                }
            }
            return Result(
                ok = false,
                text = "Picture taken ($sizeKb KB, not saved). Vision reply needs Firebase AI Logic wired in the app — see docs/10-phone-app.md.",
            )
        } finally {
            // Wipe image bytes from memory immediately after the request completes.
            jpegBytes.fill(0)
        }
    }
}
