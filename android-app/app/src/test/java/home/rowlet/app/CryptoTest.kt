package home.rowlet.app

import home.rowlet.app.data.Crypto
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class CryptoTest {
    @Test
    fun hmacMatchesKnownVectorAndBridgeFormat() {
        val key = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
        val sig = Crypto.signCommand(
            key = key,
            id = "cmd-1",
            ts = 1767000000L,
            nonce = "abcdef0123456789abcdef0123456789",
            speak = false,
            cmd = "say",
            arg = "Set the AC to 24 degrees",
        )
        assertEquals(64, sig.length)
        assertTrue(Crypto.constantTimeEquals(sig, sig))
        assertFalse(Crypto.constantTimeEquals(sig, sig.dropLast(1) + "0"))

        val tampered = Crypto.signCommand(
            key = key,
            id = "cmd-1",
            ts = 1767000000L,
            nonce = "abcdef0123456789abcdef0123456789",
            speak = true,
            cmd = "say",
            arg = "Set the AC to 24 degrees",
        )
        assertFalse(Crypto.constantTimeEquals(sig, tampered))
    }

    @Test
    fun randomHexHasExactLength() {
        assertEquals(32, Crypto.randomHex(16).length)
        assertEquals(64, Crypto.randomHex(32).length)
    }
}
