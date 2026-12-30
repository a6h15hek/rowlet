package home.rowlet.app.phone

import android.annotation.SuppressLint
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.location.Location
import android.location.LocationManager
import android.os.Build
import android.util.Log
import androidx.core.app.NotificationCompat
import home.rowlet.app.R
import home.rowlet.app.widget.WidgetNetwork
import java.util.Locale
import kotlin.math.roundToInt

/**
 * Privacy-preserving location + geofence wishes for Phase 4.
 *
 * - Home coordinates stay ONLY in local private SharedPreferences (allowBackup=false).
 * - Raw GPS coordinates are NEVER sent to Rowlet or Firebase; only zone ("home",
 *   "near home", or "away") and rounded kilometres are ever reported.
 * - Uses Android's OS-managed LocationManager proximity alert so wishes fire even
 *   when the app is closed, and REMOVES the alert immediately when no wish waits
 *   (zero battery cost when idle).
 */
data class HomeCoords(val lat: Double, val lon: Double)

data class LocationWish(
    val type: String,     // "ac_km" | "remind_home"
    val radiusMeters: Float,
    val label: String,
    val triggerKm: Double,
)

sealed class ParsedLocationCommand {
    data object HowFar : ParsedLocationCommand()
    data class SwitchAcWhenNear(val km: Double) : ParsedLocationCommand()
    data class RemindAtHome(val message: String) : ParsedLocationCommand()
}

object LocationBody {
    const val TAG = "RowletLocation"
    const val ACTION_PROXIMITY = "home.rowlet.app.ACTION_LOCATION_PROXIMITY"
    private const val PREFS = "rowlet_location_prefs"
    private const val KEY_HOME_SET = "home_set"
    private const val KEY_HOME_LAT = "home_lat"
    private const val KEY_HOME_LON = "home_lon"
    private const val KEY_WISH_TYPE = "wish_type"
    private const val KEY_WISH_RADIUS = "wish_radius"
    private const val KEY_WISH_LABEL = "wish_label"
    private const val KEY_WISH_KM = "wish_km"
    private const val KEY_LAST_REPORT = "last_report"
    private const val CHANNEL_ID = "rowlet_location"
    private const val NOTIF_ID = 4102

    private fun prefs(context: Context) =
        context.applicationContext.getSharedPreferences(PREFS, Context.MODE_PRIVATE)

    fun saveHome(context: Context, lat: Double, lon: Double) {
        prefs(context).edit()
            .putBoolean(KEY_HOME_SET, true)
            .putLong(KEY_HOME_LAT, java.lang.Double.doubleToRawLongBits(lat))
            .putLong(KEY_HOME_LON, java.lang.Double.doubleToRawLongBits(lon))
            .apply()
        Log.i(TAG, "home_saved")
        // If a wish was waiting, move its proximity alert to the new home point.
        activeWish(context)?.let { armProximity(context, it) }
    }

    fun getHome(context: Context): HomeCoords? {
        val p = prefs(context)
        if (!p.getBoolean(KEY_HOME_SET, false)) return null
        val lat = java.lang.Double.longBitsToDouble(p.getLong(KEY_HOME_LAT, 0L))
        val lon = java.lang.Double.longBitsToDouble(p.getLong(KEY_HOME_LON, 0L))
        return HomeCoords(lat, lon)
    }

    fun activeWish(context: Context): LocationWish? {
        val p = prefs(context)
        val type = p.getString(KEY_WISH_TYPE, "") ?: ""
        if (type.isBlank()) return null
        return LocationWish(
            type = type,
            radiusMeters = p.getFloat(KEY_WISH_RADIUS, 2000f),
            label = p.getString(KEY_WISH_LABEL, "") ?: "",
            triggerKm = java.lang.Double.longBitsToDouble(p.getLong(KEY_WISH_KM, 0L)),
        )
    }

    fun lastReportText(context: Context): String =
        prefs(context).getString(KEY_LAST_REPORT, "") ?: ""

    private fun setLastReport(context: Context, text: String) {
        prefs(context).edit().putString(KEY_LAST_REPORT, text).apply()
    }

    private fun proximityPendingIntent(context: Context): PendingIntent {
        val intent = Intent(context.applicationContext, LocationWishReceiver::class.java).apply {
            action = ACTION_PROXIMITY
        }
        val flags = PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_MUTABLE
        return PendingIntent.getBroadcast(context.applicationContext, 9401, intent, flags)
    }

    fun parseCommand(raw: String): ParsedLocationCommand? {
        val lower = raw.trim().lowercase(Locale.US)
        if (lower.contains("how far") && lower.contains("home")) {
            return ParsedLocationCommand.HowFar
        }
        if ((lower.contains("ac") || lower.contains("air con")) && lower.contains("home") &&
            Regex("""(\d+(?:\.\d+)?)\s*km""").containsMatchIn(lower)
        ) {
            val km = Regex("""(\d+(?:\.\d+)?)\s*km""").find(lower)?.groupValues?.get(1)?.toDoubleOrNull() ?: 2.0
            return ParsedLocationCommand.SwitchAcWhenNear(km.coerceIn(0.2, 20.0))
        }
        if (lower.contains("remind") && (lower.contains("get home") || lower.contains("reach home") || lower.contains("arrive home"))) {
            val msg = raw.trim()
                .replace(Regex("""(?i)^remind me(?:\s+to)?\s*"""), "")
                .replace(Regex("""(?i)\s*when i (?:get|reach|arrive)(?: at)? home\.?$"""), "")
                .trim()
                .ifBlank { "You are home" }
            return ParsedLocationCommand.RemindAtHome(msg)
        }
        return null
    }

    fun formatPrivacyZone(distanceKm: Double): Pair<String, Double> {
        val rounded = (distanceKm * 10.0).roundToInt() / 10.0
        val zone = when {
            distanceKm <= 0.25 -> "home"
            distanceKm <= 2.5 -> "near home"
            else -> "away"
        }
        return zone to rounded
    }

    @SuppressLint("MissingPermission")
    fun bestLastLocation(context: Context): Location? {
        return try {
            val lm = context.getSystemService(Context.LOCATION_SERVICE) as LocationManager
            val providers = listOf(
                LocationManager.GPS_PROVIDER,
                LocationManager.NETWORK_PROVIDER,
                LocationManager.PASSIVE_PROVIDER,
            )
            providers.mapNotNull { p ->
                try {
                    if (lm.isProviderEnabled(p)) lm.getLastKnownLocation(p) else null
                } catch (_: SecurityException) {
                    null
                }
            }.maxByOrNull { it.time }
        } catch (_: Throwable) {
            null
        }
    }

    fun distanceToHome(context: Context): ZoneReport? {
        val home = getHome(context) ?: return null
        val cur = bestLastLocation(context) ?: return null
        val km = LocationPrivacy.haversineKm(cur.latitude, cur.longitude, home.lat, home.lon)
        val (zone, rounded) = formatPrivacyZone(km)
        return ZoneReport(zone = zone, distanceKm = rounded)
    }

    @SuppressLint("MissingPermission")
    fun setHomeFromCurrentLocation(context: Context): String {
        val loc = bestLastLocation(context)
            ?: return "No location fix yet — wait a second and try again."
        saveHome(context, loc.latitude, loc.longitude)
        return "Home saved on this phone only. Coordinates never leave the phone."
    }

    fun armWish(context: Context, wish: LocationWish): String {
        val home = getHome(context)
            ?: return "Set home first in Settings → Location."
        prefs(context).edit()
            .putString(KEY_WISH_TYPE, wish.type)
            .putFloat(KEY_WISH_RADIUS, wish.radiusMeters)
            .putString(KEY_WISH_LABEL, wish.label)
            .putLong(KEY_WISH_KM, java.lang.Double.doubleToRawLongBits(wish.triggerKm))
            .apply()
        val ok = armProximity(context, wish)
        return if (ok) {
            Log.i(TAG, "wish_armed type=${wish.type} radius_m=${wish.radiusMeters.toInt()}")
            if (wish.type == "ac_km") {
                "Waiting to switch on AC when you are ${wish.triggerKm} km from home (works with app closed)."
            } else {
                "Reminder armed for when you get home: ${wish.label}"
            }
        } else {
            clearWish(context)
            "Location permission is needed to arm a geofence wish."
        }
    }

    @SuppressLint("MissingPermission")
    fun armProximity(context: Context, wish: LocationWish): Boolean {
        val home = getHome(context) ?: return false
        return try {
            val lm = context.getSystemService(Context.LOCATION_SERVICE) as LocationManager
            val pi = proximityPendingIntent(context)
            try {
                lm.removeProximityAlert(pi)
            } catch (_: Throwable) {
            }
            lm.addProximityAlert(home.lat, home.lon, wish.radiusMeters, -1L, pi)
            true
        } catch (se: SecurityException) {
            Log.w(TAG, "proximity_permission_denied", se)
            false
        } catch (t: Throwable) {
            Log.w(TAG, "proximity_arm_failed", t)
            false
        }
    }

    fun clearWish(context: Context) {
        try {
            val lm = context.getSystemService(Context.LOCATION_SERVICE) as LocationManager
            lm.removeProximityAlert(proximityPendingIntent(context))
        } catch (_: Throwable) {
        }
        prefs(context).edit()
            .remove(KEY_WISH_TYPE)
            .remove(KEY_WISH_RADIUS)
            .remove(KEY_WISH_LABEL)
            .remove(KEY_WISH_KM)
            .apply()
        Log.i(TAG, "wish_cleared_geofence_removed")
    }

    fun rearmIfPending(context: Context) {
        val w = activeWish(context) ?: return
        armProximity(context, w)
    }

    internal fun handleProximityEntered(context: Context) {
        val wish = activeWish(context) ?: return
        val dist = distanceToHome(context)
        val zone = dist?.zone ?: if (wish.type == "ac_km") "near home" else "home"
        val km = dist?.distanceKm ?: wish.triggerKm
        Log.i(TAG, "wish_triggered type=${wish.type} zone=$zone km=$km")

        // Clear and disarm IMMEDIATELY so zero battery is spent afterwards.
        clearWish(context)

        val summary = when (wish.type) {
            "ac_km" -> {
                val acRes = WidgetNetwork.sendOneShotDetailed(context, "ac", """{"on":true}""")
                WidgetNetwork.sendOneShotDetailed(context, "tell", "Location update: $zone ($km km from home). Switched on AC.")
                if (acRes.ok) "AC switched on ($zone, $km km from home)." else "Reached $zone ($km km), but Rowlet could not be reached."
            }
            else -> {
                WidgetNetwork.sendOneShotDetailed(context, "tell", "Location update: $zone ($km km from home). Reminder: ${wish.label}")
                "Home reminder: ${wish.label}"
            }
        }
        setLastReport(context, summary)
        postNotification(context, "Rowlet", summary)
    }

    private fun postNotification(context: Context, title: String, text: String) {
        try {
            val nm = context.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                nm.createNotificationChannel(
                    NotificationChannel(CHANNEL_ID, "Rowlet Location Wishes", NotificationManager.IMPORTANCE_HIGH)
                )
            }
            val notif = NotificationCompat.Builder(context, CHANNEL_ID)
                .setSmallIcon(R.mipmap.ic_launcher)
                .setContentTitle(title)
                .setContentText(text)
                .setAutoCancel(true)
                .build()
            nm.notify(NOTIF_ID, notif)
        } catch (t: Throwable) {
            Log.w(TAG, "notif_failed", t)
        }
    }
}

class LocationWishReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        if (intent.action != LocationBody.ACTION_PROXIMITY) return
        val entering = intent.getBooleanExtra(LocationManager.KEY_PROXIMITY_ENTERING, false)
        if (!entering) return
        val pending = goAsync()
        Thread {
            try {
                LocationBody.handleProximityEntered(context.applicationContext)
            } finally {
                pending.finish()
            }
        }.start()
    }
}
