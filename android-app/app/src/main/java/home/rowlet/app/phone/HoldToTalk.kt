package home.rowlet.app.phone

import android.content.Context
import android.content.Intent
import android.os.Bundle
import android.os.SystemClock
import android.speech.RecognitionListener
import android.speech.RecognizerIntent
import android.speech.SpeechRecognizer
import android.speech.tts.TextToSpeech
import android.speech.tts.UtteranceProgressListener
import android.util.Log
import java.util.Locale

/**
 * Push-to-talk controller for Page 1 ("Rowlet"):
 * streams live RMS voice level and partial speech text while the owner holds the mic button,
 * and logs millisecond timings for each stage under tag "RowletTalk".
 */
class HoldToTalkController(
    private val context: Context,
    private val onPartial: (String) -> Unit,
    private val onLevel: (Float) -> Unit,
    private val onFinal: (String) -> Unit,
    private val onError: (String) -> Unit,
) {
    private var recognizer: SpeechRecognizer? = null
    private var lastPartial: String = ""
    private var active: Boolean = false
    private var cancelled: Boolean = false
    private var holdStartMs: Long = 0L
    private var firstPartialLogged: Boolean = false

    fun start(): Boolean {
        if (!SpeechRecognizer.isRecognitionAvailable(context)) {
            Log.w(TAG, "recognition_unavailable")
            onError("Speech recognition unavailable on this phone")
            return false
        }
        stopInternal(cancel = true)
        cancelled = false
        active = true
        lastPartial = ""
        holdStartMs = SystemClock.elapsedRealtime()
        firstPartialLogged = false
        Log.i(TAG, "hold_start")
        val sr = SpeechRecognizer.createSpeechRecognizer(context)
        recognizer = sr
        sr.setRecognitionListener(object : RecognitionListener {
            override fun onReadyForSpeech(params: Bundle?) {
                Log.i(TAG, "ready_ms=${SystemClock.elapsedRealtime() - holdStartMs}")
            }
            override fun onBeginningOfSpeech() {
                Log.i(TAG, "speech_start_ms=${SystemClock.elapsedRealtime() - holdStartMs}")
            }
            override fun onRmsChanged(rmsdB: Float) {
                val norm = ((rmsdB + 2f) / 12f).coerceIn(0f, 1f)
                onLevel(norm)
            }
            override fun onBufferReceived(buffer: ByteArray?) = Unit
            override fun onEndOfSpeech() {
                Log.i(TAG, "speech_end_ms=${SystemClock.elapsedRealtime() - holdStartMs}")
                onLevel(0f)
            }
            override fun onError(error: Int) {
                val dt = SystemClock.elapsedRealtime() - holdStartMs
                Log.w(TAG, "error_code=$error after_ms=$dt partial_len=${lastPartial.length}")
                onLevel(0f)
                if (!cancelled && active) {
                    val spoken = lastPartial.trim()
                    active = false
                    if (spoken.isNotBlank()) {
                        Log.i(TAG, "final_from_partial_ms=$dt text=$spoken")
                        onFinal(spoken)
                    } else {
                        val msg = when (error) {
                            SpeechRecognizer.ERROR_NO_MATCH,
                            SpeechRecognizer.ERROR_SPEECH_TIMEOUT -> ""
                            SpeechRecognizer.ERROR_AUDIO -> "Microphone audio error"
                            SpeechRecognizer.ERROR_NETWORK,
                            SpeechRecognizer.ERROR_NETWORK_TIMEOUT -> "Speech service needs network"
                            SpeechRecognizer.ERROR_INSUFFICIENT_PERMISSIONS -> "Microphone permission is needed"
                            SpeechRecognizer.ERROR_RECOGNIZER_BUSY -> "Speech recognizer is busy"
                            SpeechRecognizer.ERROR_CLIENT -> "Speech cancelled"
                            SpeechRecognizer.ERROR_SERVER -> "Speech service error"
                            else -> "Could not hear clearly"
                        }
                        onError(msg)
                    }
                }
            }
            override fun onResults(results: Bundle?) {
                val dt = SystemClock.elapsedRealtime() - holdStartMs
                onLevel(0f)
                val text = results
                    ?.getStringArrayList(SpeechRecognizer.RESULTS_RECOGNITION)
                    ?.firstOrNull()
                    ?.trim()
                    .orEmpty()
                    .ifBlank { lastPartial.trim() }
                Log.i(TAG, "final_ms=$dt len=${text.length}")
                if (!cancelled && active) {
                    active = false
                    if (text.isNotBlank()) onFinal(text) else onError("")
                }
            }
            override fun onPartialResults(partialResults: Bundle?) {
                val text = partialResults
                    ?.getStringArrayList(SpeechRecognizer.RESULTS_RECOGNITION)
                    ?.firstOrNull()
                    ?.trim()
                    .orEmpty()
                if (text.isNotBlank()) {
                    if (!firstPartialLogged) {
                        firstPartialLogged = true
                        Log.i(TAG, "first_partial_ms=${SystemClock.elapsedRealtime() - holdStartMs}")
                    }
                    lastPartial = text
                    onPartial(text)
                }
            }
            override fun onEvent(eventType: Int, params: Bundle?) = Unit
        })
        val intent = Intent(RecognizerIntent.ACTION_RECOGNIZE_SPEECH).apply {
            putExtra(RecognizerIntent.EXTRA_LANGUAGE_MODEL, RecognizerIntent.LANGUAGE_MODEL_FREE_FORM)
            putExtra(RecognizerIntent.EXTRA_PARTIAL_RESULTS, true)
            putExtra(RecognizerIntent.EXTRA_LANGUAGE, "en-IN")
            putExtra(RecognizerIntent.EXTRA_MAX_RESULTS, 1)
        }
        return try {
            sr.startListening(intent)
            true
        } catch (e: Exception) {
            Log.e(TAG, "start_failed=${e.message}")
            active = false
            onError("Could not start microphone")
            false
        }
    }

    fun finish() {
        if (!active) return
        cancelled = false
        Log.i(TAG, "hold_release_ms=${SystemClock.elapsedRealtime() - holdStartMs}")
        try {
            recognizer?.stopListening()
        } catch (_: Exception) {
            val spoken = lastPartial.trim()
            active = false
            if (spoken.isNotBlank()) onFinal(spoken)
        }
    }

    fun cancel() {
        Log.i(TAG, "hold_cancel_ms=${SystemClock.elapsedRealtime() - holdStartMs}")
        stopInternal(cancel = true)
    }

    fun release() {
        stopInternal(cancel = true)
    }

    private fun stopInternal(cancel: Boolean) {
        cancelled = cancel
        active = false
        onLevel(0f)
        try {
            if (cancel) recognizer?.cancel() else recognizer?.stopListening()
            recognizer?.destroy()
        } catch (_: Exception) {
        }
        recognizer = null
    }

    companion object {
        const val TAG = "RowletTalk"
    }
}

class PhoneSpeechOut(context: Context) {
    private var tts: TextToSpeech? = null
    private var ready = false
    private var pendingText: String? = null
    private var speakQueuedAtMs: Long = 0L

    init {
        tts = TextToSpeech(context.applicationContext) { status ->
            if (status == TextToSpeech.SUCCESS) {
                val engine = tts ?: return@TextToSpeech
                val r = engine.setLanguage(Locale("en", "IN"))
                if (r == TextToSpeech.LANG_MISSING_DATA || r == TextToSpeech.LANG_NOT_SUPPORTED) {
                    engine.setLanguage(Locale.getDefault())
                }
                engine.setOnUtteranceProgressListener(object : UtteranceProgressListener() {
                    override fun onStart(utteranceId: String?) {
                        val dt = SystemClock.elapsedRealtime() - speakQueuedAtMs
                        Log.i(HoldToTalkController.TAG, "tts_start_ms=$dt id=$utteranceId")
                    }
                    override fun onDone(utteranceId: String?) {
                        val dt = SystemClock.elapsedRealtime() - speakQueuedAtMs
                        Log.i(HoldToTalkController.TAG, "tts_done_ms=$dt id=$utteranceId")
                    }
                    @Deprecated("Deprecated in Java")
                    override fun onError(utteranceId: String?) {
                        Log.w(HoldToTalkController.TAG, "tts_error id=$utteranceId")
                    }
                })
                ready = true
                Log.i(HoldToTalkController.TAG, "tts_ready")
                val queued = pendingText
                if (!queued.isNullOrBlank()) {
                    pendingText = null
                    speakInternal(queued)
                }
            } else {
                Log.w(HoldToTalkController.TAG, "tts_init_failed status=$status")
            }
        }
    }

    fun speak(text: String) {
        if (text.isBlank()) return
        speakQueuedAtMs = SystemClock.elapsedRealtime()
        if (!ready) {
            pendingText = text
            Log.i(HoldToTalkController.TAG, "tts_pending_init len=${text.length}")
            return
        }
        speakInternal(text)
    }

    private fun speakInternal(text: String) {
        val code = tts?.speak(text, TextToSpeech.QUEUE_FLUSH, null, "rowlet_reply")
        Log.i(HoldToTalkController.TAG, "tts_queued len=${text.length} code=$code")
    }

    fun release() {
        pendingText = null
        try {
            tts?.stop()
            tts?.shutdown()
        } catch (_: Exception) {
        }
        tts = null
    }
}
