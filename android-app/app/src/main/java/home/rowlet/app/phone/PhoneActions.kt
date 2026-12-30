package home.rowlet.app.phone

import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.hardware.camera2.CameraManager
import android.media.AudioAttributes
import android.media.AudioManager
import android.media.Ringtone
import android.media.RingtoneManager
import android.os.BatteryManager
import android.os.Build
import android.os.VibrationEffect
import android.os.Vibrator
import android.os.VibratorManager
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.roundToInt
import kotlin.math.sin
import kotlin.math.sqrt

/**
 * Privacy-preserving location status: raw GPS coordinates NEVER leave the phone.
 * Only zone ("home", "on the way", "away") and rounded distance in km are produced.
 */
data class ZoneReport(
    val zone: String,      // "home" | "on the way" | "away"
    val distanceKm: Double,
)

object LocationPrivacy {
    fun haversineKm(lat1: Double, lon1: Double, lat2: Double, lon2: Double): Double {
        val r = 6371.0
        val dLat = Math.toRadians(lat2 - lat1)
        val dLon = Math.toRadians(lon2 - lon1)
        val a = sin(dLat / 2) * sin(dLat / 2) +
            cos(Math.toRadians(lat1)) * cos(Math.toRadians(lat2)) *
            sin(dLon / 2) * sin(dLon / 2)
        return r * 2.0 * atan2(sqrt(a), sqrt(1.0 - a))
    }

    fun classifyZone(distanceKm: Double): ZoneReport {
        val rounded = (distanceKm * 10.0).roundToInt() / 10.0
        val zone = when {
            distanceKm <= 0.25 -> "home"
            distanceKm <= 2.5 -> "on the way"
            else -> "away"
        }
        return ZoneReport(zone = zone, distanceKm = rounded)
    }

    fun shouldTurnAcOn(prevDistanceKm: Double?, currentDistanceKm: Double, triggerKm: Double = 2.0): Boolean {
        if (prevDistanceKm == null) return false
        return prevDistanceKm > triggerKm && currentDistanceKm <= triggerKm
    }
}

object PhoneBodyActions {
    private var activeRingtone: Ringtone? = null

    fun batteryPercent(context: Context): Int {
        val i = context.registerReceiver(null, IntentFilter(Intent.ACTION_BATTERY_CHANGED)) ?: return -1
        val level = i.getIntExtra(BatteryManager.EXTRA_LEVEL, -1)
        val scale = i.getIntExtra(BatteryManager.EXTRA_SCALE, -1)
        return if (level >= 0 && scale > 0) (level * 100) / scale else -1
    }

    fun vibrateShort(context: Context) {
        try {
            val vib = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                (context.getSystemService(Context.VIBRATOR_MANAGER_SERVICE) as VibratorManager).defaultVibrator
            } else {
                @Suppress("DEPRECATION")
                context.getSystemService(Context.VIBRATOR_SERVICE) as Vibrator
            }
            vib.vibrate(VibrationEffect.createOneShot(45, VibrationEffect.DEFAULT_AMPLITUDE))
        } catch (_: Exception) {
        }
    }

    fun setTorch(context: Context, on: Boolean): Boolean {
        return try {
            val cm = context.getSystemService(Context.CAMERA_SERVICE) as CameraManager
            val id = cm.cameraIdList.firstOrNull() ?: return false
            cm.setTorchMode(id, on)
            true
        } catch (_: Exception) {
            false
        }
    }

    /**
     * Find My Phone: rings using USAGE_ALARM so it sounds even when the phone is on silent.
     * Never triggered during automated tests without explicit owner permission.
     */
    fun ringFindMyPhone(context: Context): Boolean {
        return try {
            stopRing()
            val uri = RingtoneManager.getDefaultUri(RingtoneManager.TYPE_ALARM)
                ?: RingtoneManager.getDefaultUri(RingtoneManager.TYPE_RINGTONE)
            val rt = RingtoneManager.getRingtone(context, uri) ?: return false
            rt.audioAttributes = AudioAttributes.Builder()
                .setUsage(AudioAttributes.USAGE_ALARM)
                .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                .build()
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
                rt.isLooping = true
            }
            val am = context.getSystemService(Context.AUDIO_SERVICE) as AudioManager
            val maxAlarm = am.getStreamMaxVolume(AudioManager.STREAM_ALARM)
            am.setStreamVolume(AudioManager.STREAM_ALARM, maxAlarm, 0)
            rt.play()
            activeRingtone = rt
            true
        } catch (_: Exception) {
            false
        }
    }

    fun stopRing() {
        try {
            activeRingtone?.stop()
            activeRingtone = null
        } catch (_: Exception) {
        }
    }
}
