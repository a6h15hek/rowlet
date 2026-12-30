package home.rowlet.app.ui.face

import android.graphics.Bitmap
import android.os.SystemClock
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.toArgb
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.IntSize
import kotlin.random.Random

object RowletFaceNative {
    init {
        System.loadLibrary("rowlet_face_jni")
    }

    external fun nativeCreate(): Long
    external fun nativeDestroy(handle: Long)
    external fun nativeWidth(): Int
    external fun nativeHeight(): Int
    external fun nativeTake(handle: Long, data: ByteArray, nowMs: Long): Boolean
    external fun nativeMood(handle: Long, name: String, nowMs: Long)
    external fun nativeFeel(handle: Long, name: String, nowMs: Long, durationMs: Int)
    external fun nativeVoice(handle: Long, level: Float)
    external fun nativeDraw(handle: Long, nowMs: Long, bitmap: Bitmap, rgbColor: Int, opacity: Float)

    fun renderStillBitmap(
        snapshot: ByteArray?,
        mood: String,
        colorArgb: Int,
        opacity: Float = 1f,
    ): Bitmap {
        val w = nativeWidth()
        val h = nativeHeight()
        val bmp = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
        val handle = nativeCreate()
        try {
            val now = SystemClock.uptimeMillis()
            if (snapshot != null && nativeTake(handle, snapshot, now)) {
                // advance one tick to draw clean snapshot
            } else {
                nativeMood(handle, mood.ifBlank { "idle" }, now)
            }
            nativeDraw(handle, now + 16L, bmp, colorArgb, opacity)
        } finally {
            nativeDestroy(handle)
        }
        return bmp
    }
}

/**
 * Rowlet's exact C++ face program (`../rowlet-face/`), rendered over full width at 2:1 aspect ratio.
 * Supports live 860-byte snapshots from Rowlet (GET /face or state.face base64) and standalone moods.
 */
@Composable
fun RowletFaceView(
    faceSnapshot: ByteArray?,
    snapshotSeq: Int,
    mood: String,
    phase: Int = 0,
    eyeColor: Color,
    opacity: Float = 1f,
    modifier: Modifier = Modifier,
    onTap: (() -> Unit)? = null,
) {
    val handle = remember { RowletFaceNative.nativeCreate() }
    val width = remember { RowletFaceNative.nativeWidth() }
    val height = remember { RowletFaceNative.nativeHeight() }
    val bitmap = remember { Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888) }
    val imageBitmap = remember(bitmap) { bitmap.asImageBitmap() }
    var frameCounter by remember { mutableIntStateOf(0) }
    val currentMood by rememberUpdatedState(
        when (phase) {
            1 -> "listen"
            2 -> "think"
            3 -> "speak"
            4 -> "send"
            else -> mood.ifBlank { "idle" }
        }
    )
    val latestOnTap by rememberUpdatedState(onTap)
    val colorArgb = eyeColor.toArgb()

    DisposableEffect(handle) {
        onDispose { RowletFaceNative.nativeDestroy(handle) }
    }

    // Apply live snapshot when Rowlet sends a new one
    LaunchedEffect(snapshotSeq) {
        val snap = faceSnapshot
        if (snap != null) {
            RowletFaceNative.nativeTake(handle, snap, SystemClock.uptimeMillis())
        }
    }

    // When no snapshot is active, drive mood directly
    LaunchedEffect(currentMood, faceSnapshot == null) {
        if (faceSnapshot == null) {
            RowletFaceNative.nativeMood(handle, currentMood, SystemClock.uptimeMillis())
        }
    }

    // Render smoothly up to 60 fps while visible; stops automatically when offscreen / background
    LaunchedEffect(colorArgb, opacity) {
        var lastDrawNanos = 0L
        while (true) {
            withFrameNanos { nanos ->
                // Cap at ~60 fps (16 ms) as recommended by ../rowlet-face/README.md
                if (nanos - lastDrawNanos >= 15_000_000L) {
                    lastDrawNanos = nanos
                    RowletFaceNative.nativeDraw(
                        handle = handle,
                        nowMs = SystemClock.uptimeMillis(),
                        bitmap = bitmap,
                        rgbColor = colorArgb,
                        opacity = opacity,
                    )
                    frameCounter++
                }
            }
        }
    }

    Canvas(
        modifier = modifier
            .aspectRatio(2f)
            .semantics { contentDescription = "Rowlet face, mood: $currentMood" }
            .pointerInput(Unit) {
                detectTapGestures {
                    val reaction = if (Random.nextBoolean()) "curious" else "happy"
                    RowletFaceNative.nativeFeel(handle, reaction, SystemClock.uptimeMillis(), 2200)
                    latestOnTap?.invoke()
                }
            },
    ) {
        // Read frameCounter so Canvas invalidates on each native render
        val _tick = frameCounter
        if (_tick >= 0) {
            drawImage(
                image = imageBitmap,
                srcOffset = IntOffset.Zero,
                srcSize = IntSize(width, height),
                dstOffset = IntOffset.Zero,
                dstSize = IntSize(size.width.toInt(), size.height.toInt()),
            )
        }
    }
}
