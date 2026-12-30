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

    /**
     * Canonical config signature matching ../rowlet-next/NEEDS-FOR-PHONE.md:
     *   config|<version>\n
     *   <sorted_key>=<value>\n
     * Floats formatted with exactly 2 decimals, ints as base-10.
     */
    fun canonicalConfig(version: Int, values: Map<String, Any>): String {
        val sb = StringBuilder()
        sb.append("config|").append(version).append('\n')
        values.keys.sorted().forEach { k ->
            val v = values[k] ?: return@forEach
            when {
                k == "rules" && v is String -> {
                    val bytes = v.toByteArray(Charsets.UTF_8)
                    sb.append("rules:").append(bytes.size).append('=').append(v).append('\n')
                }
                v is Double || v is Float -> {
                    val d = (v as Number).toDouble()
                    sb.append(k).append('=').append(String.format(java.util.Locale.US, "%.2f", d)).append('\n')
                }
                else -> sb.append(k).append('=').append(v).append('\n')
            }
        }
        return sb.toString()
    }

    fun signConfig(key: String, version: Int, values: Map<String, Any>): String {
        return hmacSha256Hex(key, canonicalConfig(version, values))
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
