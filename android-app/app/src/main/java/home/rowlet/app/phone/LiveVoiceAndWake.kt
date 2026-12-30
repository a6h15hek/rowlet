package home.rowlet.app.phone

import android.content.Context
import org.json.JSONObject

/**
 * Metadata and honest gating status for:
 * 1. Hands-free live voice via Firebase AI Logic (firebase-ai)
 * 2. On-device "Lexa" wake word (lexa.tflite bundled in assets) while app is open.
 *
 * Neither opens a microphone or network connection unless the owner switches it on
 * AND the required Firebase setup is completed (zero surprise cost or background mic use).
 */
data class WakeWordMeta(
    val bundled: Boolean,
    val wakeWord: String,
    val probabilityCutoff: Double,
    val tensorArenaSize: Int,
    val languages: String,
)

object LiveVoiceAndWake {
    fun readWakeWordMeta(context: Context): WakeWordMeta {
        return try {
            val assets = context.assets.list("")?.toSet().orEmpty()
            val hasModel = "lexa.tflite" in assets
            val cfgText = if ("lexa.json" in assets) {
                context.assets.open("lexa.json").bufferedReader().use { it.readText() }
            } else ""
            if (cfgText.isBlank()) {
                return WakeWordMeta(hasModel, "Lexa", 0.75, 40000, "en, hi")
            }
            val j = JSONObject(cfgText)
            val micro = j.optJSONObject("micro")
            val langs = j.optJSONArray("trained_languages")
            val langStr = if (langs != null && langs.length() > 0) {
                (0 until langs.length()).joinToString(", ") { langs.optString(it) }
            } else "en, hi"
            WakeWordMeta(
                bundled = hasModel,
                wakeWord = j.optString("wake_word", "Lexa"),
                probabilityCutoff = micro?.optDouble("probability_cutoff", 0.75) ?: 0.75,
                tensorArenaSize = micro?.optInt("tensor_arena_size", 40000) ?: 40000,
                languages = langStr,
            )
        } catch (_: Throwable) {
            WakeWordMeta(false, "Lexa", 0.75, 40000, "en, hi")
        }
    }

    fun liveVoiceStatus(): String =
        "Hands-free live voice needs Firebase AI Logic (google-services.json) enabled in the build — see docs/10-phone-app.md. Hold-to-talk works right now."

    fun wakeWordStatus(context: Context, enabledByOwner: Boolean): String {
        val meta = readWakeWordMeta(context)
        return when {
            !meta.bundled -> "Wake-word model (lexa.tflite) is missing."
            !enabledByOwner -> "Off. Toggle on in Settings to listen for \"${meta.wakeWord}\" only while the app is open."
            else -> "\"${meta.wakeWord}\" model ready (${meta.languages}, cutoff ${meta.probabilityCutoff}). On-device TFLite micro-speech runner awaits Firebase/TFLite wiring."
        }
    }
}
