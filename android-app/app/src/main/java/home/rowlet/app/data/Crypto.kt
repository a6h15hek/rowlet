package home.rowlet.app.data

import java.security.SecureRandom
import javax.crypto.Mac
import javax.crypto.spec.SecretKeySpec

/**
 * HMAC-SHA256 signing matching ../rowlet-program/components/rowlet/sign.h
 * and ../bridge/sign.mjs.
 */
object Crypto {
    private val rng = SecureRandom()

    fun hmacSha256Hex(key: String, message: String): String {
        val mac = Mac.getInstance("HmacSHA256")
        mac.init(SecretKeySpec(key.toByteArray(Charsets.UTF_8), "HmacSHA256"))
        val bytes = mac.doFinal(message.toByteArray(Charsets.UTF_8))
        return bytes.toHex()
    }

    fun constantTimeEquals(a: String, b: String): Boolean {
        if (a.length != b.length) return false
        var diff = 0
        for (i in a.indices) {
            diff = diff or (a[i].code xor b[i].code)
        }
        return diff == 0
    }

    fun randomHex(numBytes: Int): String {
        val b = ByteArray(numBytes)
        rng.nextBytes(b)
        return b.toHex()
    }

    fun canonicalCommand(
        id: String,
        ts: Long,
        nonce: String,
        speak: Boolean,
        cmd: String,
        arg: String,
    ): String {
        val s = if (speak) "1" else "0"
        return "cmd|$id|$ts|$nonce|$s|$cmd|$arg"
    }

    fun signCommand(
        key: String,
        id: String,
        ts: Long,
        nonce: String,
        speak: Boolean,
        cmd: String,
        arg: String,
    ): String {
        return hmacSha256Hex(key, canonicalCommand(id, ts, nonce, speak, cmd, arg))
    }

    private fun ByteArray.toHex(): String {
        val chars = "0123456789abcdef"
        val out = CharArray(size * 2)
        for (i in indices) {
            val v = this[i].toInt() and 0xFF
            out[i * 2] = chars[v ushr 4]
            out[i * 2 + 1] = chars[v and 0x0F]
        }
        return String(out)
    }
}
