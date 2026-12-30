package home.rowlet.app.widget

import android.appwidget.AppWidgetManager
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.net.ConnectivityManager
import android.net.NetworkCapabilities
import android.util.Log
import home.rowlet.app.data.Crypto
import home.rowlet.app.data.LinkMode
import home.rowlet.app.data.RowletJson
import home.rowlet.app.data.RowletSnapshot
import home.rowlet.app.data.SecureStore
import okhttp3.MediaType.Companion.toMediaType
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.RequestBody.Companion.toRequestBody
import org.json.JSONObject
import java.io.File
import java.net.URLEncoder
import java.util.Locale
import java.util.concurrent.TimeUnit

data class WidgetFetchResult(
    val snap: RowletSnapshot?,
    val fetchedAtMs: Long,
    val isStale: Boolean,
    val needsPairing: Boolean,
    val statusNote: String,
)

data class WidgetCmdResult(
    val ok: Boolean,
    val message: String,
)

/**
 * Short, battery-free one-shot network helper for home-screen widgets and Quick Settings tiles.
 * - Never opens a steady connection.
 * - Checks Wi-Fi transport before LAN so cellular/offline never stalls on `.local` DNS.
 * - Caches the last good snapshot so widgets never show blank boxes or lose state offline.
 * - Safe against Keystore / EncryptedSharedPreferences hiccups in widget BroadcastReceivers.
 */
object WidgetNetwork {
    private const val CACHE_PREFS = "rowlet_widget_cache"
    private const val KEY_JSON = "last_state_json"
    private const val KEY_AT_MS = "last_state_at_ms"
    private const val KEY_MODE = "last_state_mode"
    private const val FACE_FILE = "widget_face.bin"

    private val client = OkHttpClient.Builder()
        .connectTimeout(3000, TimeUnit.MILLISECONDS)
        .readTimeout(4500, TimeUnit.MILLISECONDS)
        .writeTimeout(3000, TimeUnit.MILLISECONDS)
        .retryOnConnectionFailure(false)
        .build()

    private fun safeStore(context: Context): SecureStore? = try {
        SecureStore(context.applicationContext)
    } catch (t: Throwable) {
        Log.w("RowletWidgets", "SecureStore unavailable in widget context", t)
        null
    }

    private fun isWifiOrEthernet(context: Context): Boolean = try {
        val cm = context.getSystemService(Context.CONNECTIVITY_SERVICE) as? ConnectivityManager
        val net = cm?.activeNetwork
        val caps = net?.let { cm.getNetworkCapabilities(it) }
        caps != null && (
            caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) ||
                caps.hasTransport(NetworkCapabilities.TRANSPORT_ETHERNET)
            )
    } catch (_: Throwable) {
        false
    }

    private fun isLocalAddress(host: String): Boolean {
        val h = host.substringBefore(':').lowercase(Locale.US)
        if (h == "localhost" || h.endsWith(".local")) return true
        if (h.startsWith("127.") || h.startsWith("10.") || h.startsWith("192.168.")) return true
        if (h.startsWith("172.")) {
            val second = h.split('.').getOrNull(1)?.toIntOrNull() ?: return false
            return second in 16..31
        }
        return false
    }

    fun saveCachedState(context: Context, jsonText: String, mode: LinkMode, faceBytes: ByteArray? = null) {
        try {
            val p = context.applicationContext.getSharedPreferences(CACHE_PREFS, Context.MODE_PRIVATE)
            p.edit()
                .putString(KEY_JSON, jsonText)
                .putLong(KEY_AT_MS, System.currentTimeMillis())
                .putString(KEY_MODE, mode.name)
                .apply()
            if (faceBytes != null && faceBytes.size == 860) {
                File(context.applicationContext.filesDir, FACE_FILE).writeBytes(faceBytes)
            }
        } catch (_: Throwable) {
        }
    }

    fun loadCachedState(context: Context): Pair<RowletSnapshot, Long>? {
        return try {
            val p = context.applicationContext.getSharedPreferences(CACHE_PREFS, Context.MODE_PRIVATE)
            val txt = p.getString(KEY_JSON, null) ?: return null
            val at = p.getLong(KEY_AT_MS, 0L)
            val mode = when (p.getString(KEY_MODE, LinkMode.HOME.name)) {
                LinkMode.INTERNET.name -> LinkMode.INTERNET
                else -> LinkMode.HOME
            }
            val faceFile = File(context.applicationContext.filesDir, FACE_FILE)
            val faceBytes = if (faceFile.exists() && faceFile.length() == 860L) faceFile.readBytes() else null
            val snap = RowletJson.parseSnapshot(JSONObject(txt), mode)
            val withFace = if (snap.faceSnapshot == null && faceBytes != null) snap.copy(faceSnapshot = faceBytes) else snap
            withFace to at
        } catch (_: Throwable) {
            null
        }
    }

    fun refreshAllWidgets(context: Context) {
        try {
            val appCtx = context.applicationContext
            val mgr = AppWidgetManager.getInstance(appCtx)
            val classes = listOf(
                RowletFaceWidget::class.java,
                RemoteWidget::class.java,
                AcWidget::class.java,
                TheatreWidget::class.java,
                MusicWidget::class.java,
                GeminiLimitWidget::class.java,
                TimersWidget::class.java,
                TalkWidget::class.java,
            )
            for (cls in classes) {
                val ids = mgr.getAppWidgetIds(ComponentName(appCtx, cls))
                if (ids.isNotEmpty()) {
                    val i = Intent(appCtx, cls).apply {
                        action = AppWidgetManager.ACTION_APPWIDGET_UPDATE
                        putExtra(AppWidgetManager.EXTRA_APPWIDGET_IDS, ids)
                    }
                    appCtx.sendBroadcast(i)
                }
            }
        } catch (_: Throwable) {
        }
    }

    fun fetchResult(context: Context): WidgetFetchResult {
        val store = safeStore(context)
        val cached = loadCachedState(context)

        if (store != null) {
            val lanHost = store.lanHost.trim()
            val port = lanHost.substringAfter(':', "8080")
            val host = lanHost.substringBefore(':')
            val allowLan = isWifiOrEthernet(context) || host == "127.0.0.1" || host == "localhost" || host == "10.0.2.2"

            // 1. Try LAN when on Wi-Fi or emulator/loopback
            if (allowLan) {
                val candidates = buildList {
                    if (store.cachedLanIp.isNotBlank() && isLocalAddress(store.cachedLanIp)) {
                        add("http://${store.cachedLanIp}:$port")
                    }
                    if (host.isNotBlank() && isLocalAddress(host)) {
                        add("http://$host:$port")
                    }
                }.distinct()

                for (base in candidates) {
                    try {
                        val req = Request.Builder().url("$base/state").get().build()
                        client.newCall(req).execute().use { res ->
                            if (res.isSuccessful) {
                                val txt = res.body?.string() ?: return@use
                                val j = JSONObject(txt)
                                if (j.has("rowlet")) {
                                    val faceBytes = fetchLanFace(base)
                                    val parsedBase = RowletJson.parseSnapshot(j, LinkMode.HOME)
                                    // If LAN /state doesn't include gemini_limit yet, fill from Firebase sibling node
                                    if (parsedBase.geminiLimit == null && store.isPaired) {
                                        refreshToken(store)?.let { tok ->
                                            fetchCloudGeminiLimit(store, tok)?.let { gl ->
                                                j.put("gemini_limit", gl)
                                            }
                                        }
                                    }
                                    saveCachedState(context, j.toString(), LinkMode.HOME, faceBytes)
                                    val parsed = RowletJson.parseSnapshot(j, LinkMode.HOME)
                                    val withFace = if (parsed.faceSnapshot == null && faceBytes != null) {
                                        parsed.copy(faceSnapshot = faceBytes)
                                    } else parsed
                                    return WidgetFetchResult(withFace, System.currentTimeMillis(), false, false, "At home")
                                }
                            }
                        }
                    } catch (_: Throwable) {
                    }
                }
            }

            // 2. Fallback to Firebase RTDB one-shot GET
            if (store.isPaired) {
                val token = refreshToken(store)
                if (token != null) {
                    val url = "${store.firebaseDbUrl}/devices/${store.deviceId}/state.json?auth=${URLEncoder.encode(token, "UTF-8")}"
                    try {
                        val req = Request.Builder().url(url).get().build()
                        client.newCall(req).execute().use { res ->
                            if (res.isSuccessful) {
                                val txt = res.body?.string() ?: ""
                                if (txt.isNotBlank() && txt != "null") {
                                    val stateObj = JSONObject(txt)
                                    if (!stateObj.has("gemini_limit") || stateObj.isNull("gemini_limit")) {
                                        fetchCloudGeminiLimit(store, token)?.let { stateObj.put("gemini_limit", it) }
                                    }
                                    val merged = stateObj.toString()
                                    saveCachedState(context, merged, LinkMode.INTERNET, null)
                                    val snap = RowletJson.parseSnapshot(stateObj, LinkMode.INTERNET)
                                    return WidgetFetchResult(snap, System.currentTimeMillis(), false, false, "Internet")
                                }
                            }
                        }
                    } catch (_: Throwable) {
                    }
                }
            } else if (cached == null) {
                return WidgetFetchResult(null, 0L, true, true, "Open app once to connect")
            }
        } else if (cached == null) {
            return WidgetFetchResult(null, 0L, true, true, "Open app once to connect")
        }

        // 3. Offline / unreachable: return last cached state honestly instead of blank boxes!
        return if (cached != null) {
            WidgetFetchResult(cached.first, cached.second, true, false, "Rowlet is not reachable")
        } else {
            WidgetFetchResult(null, 0L, true, false, "Rowlet is not reachable")
        }
    }

    /** Convenience wrapper for Quick Settings tiles and callers needing only the snapshot. */
    fun fetchSnapshot(context: Context): RowletSnapshot? = fetchResult(context).snap

    private fun fetchLanFace(baseUrl: String): ByteArray? = try {
        val req = Request.Builder().url("$baseUrl/face").get().build()
        client.newCall(req).execute().use { res ->
            if (!res.isSuccessful) null else res.body?.bytes()?.takeIf { it.size == 860 }
        }
    } catch (_: Throwable) {
        null
    }

    private fun fetchCloudGeminiLimit(store: SecureStore, token: String): JSONObject? = try {
        val req = Request.Builder()
            .url("${store.firebaseDbUrl}/devices/${store.deviceId}/gemini_limit.json?auth=${URLEncoder.encode(token, "UTF-8")}")
            .get()
            .build()
        client.newCall(req).execute().use { res ->
            if (!res.isSuccessful) return null
            val txt = res.body?.string() ?: return null
            if (txt.isBlank() || txt == "null") null else JSONObject(txt)
        }
    } catch (_: Throwable) {
        null
    }

    fun sendOneShotDetailed(context: Context, cmd: String, arg: String): WidgetCmdResult {
        val store = safeStore(context)
            ?: return WidgetCmdResult(false, "Open app once to connect")
        val lanHost = store.lanHost.trim()
        val port = lanHost.substringAfter(':', "8080")
        val host = lanHost.substringBefore(':')
        val allowLan = isWifiOrEthernet(context) || host == "127.0.0.1" || host == "localhost" || host == "10.0.2.2"
        val line = if (arg.isEmpty()) cmd else "$cmd $arg"

        // 1. Try LAN first (cached IP then configured host, only on Wi-Fi or loopback)
        if (allowLan) {
            val candidates = buildList {
                if (store.cachedLanIp.isNotBlank() && isLocalAddress(store.cachedLanIp)) {
                    add("http://${store.cachedLanIp}:$port")
                }
                if (host.isNotBlank() && isLocalAddress(host)) {
                    add("http://$host:$port")
                }
            }.distinct()
            for (base in candidates) {
                try {
                    val req = Request.Builder()
                        .url("$base/do")
                        .post(line.toRequestBody("text/plain; charset=utf-8".toMediaType()))
                        .build()
                    client.newCall(req).execute().use { res ->
                        if (res.isSuccessful) return WidgetCmdResult(true, "Done")
                    }
                } catch (_: Throwable) {
                }
            }
        }

        // 2. Fallback to signed cloud command + wait for real ack
        if (!store.isPaired) {
            return WidgetCmdResult(false, "Open app once to connect")
        }
        val token = refreshToken(store)
            ?: return WidgetCmdResult(false, "Sign-in expired")
        val cmdId = "w${System.currentTimeMillis()}_${Crypto.randomHex(3)}"
        val ts = System.currentTimeMillis() / 1000L
        val nonce = Crypto.randomHex(16)
        val sig = Crypto.signCommand(store.hmacKey, cmdId, ts, nonce, false, cmd, arg)
        val body = JSONObject().apply {
            put("id", cmdId)
            put("cmd", cmd)
            put("arg", arg)
            put("speak", false)
            put("ts", ts)
            put("nonce", nonce)
            put("sig", sig)
        }
        val written = try {
            val req = Request.Builder()
                .url("${store.firebaseDbUrl}/devices/${store.deviceId}/cmds/$cmdId.json?auth=${URLEncoder.encode(token, "UTF-8")}")
                .put(body.toString().toRequestBody("application/json".toMediaType()))
                .build()
            client.newCall(req).execute().use { it.isSuccessful }
        } catch (_: Throwable) {
            false
        }
        if (!written) return WidgetCmdResult(false, "Did not work")

        val deadline = System.currentTimeMillis() + 6500L
        while (System.currentTimeMillis() < deadline) {
            try {
                Thread.sleep(150)
                val ackReq = Request.Builder()
                    .url("${store.firebaseDbUrl}/devices/${store.deviceId}/acks/$cmdId.json?auth=${URLEncoder.encode(token, "UTF-8")}")
                    .get()
                    .build()
                val ack = client.newCall(ackReq).execute().use { res ->
                    if (!res.isSuccessful) null else {
                        val txt = res.body?.string() ?: "null"
                        if (txt == "null" || txt.isBlank()) null else JSONObject(txt)
                    }
                }
                if (ack != null) {
                    val ok = ack.optBoolean("ok", false)
                    val msg = ack.optString("reply", "").ifBlank { ack.optString("error", if (ok) "Done" else "Did not work") }
                    return WidgetCmdResult(ok, if (ok) "Done" else msg.take(28))
                }
            } catch (_: Throwable) {
            }
        }
        return WidgetCmdResult(false, "No answer yet")
    }

    /** Backwards-compatible boolean wrapper for Quick Settings tiles. */
    fun sendOneShot(context: Context, cmd: String, arg: String): Boolean =
        sendOneShotDetailed(context, cmd, arg).ok

    private fun refreshToken(store: SecureStore): String? {
        val rt = store.refreshToken
        val key = store.firebaseApiKey
        if (rt.isBlank() || key.isBlank()) return null
        return try {
            val form = "grant_type=refresh_token&refresh_token=${URLEncoder.encode(rt, "UTF-8")}"
            val req = Request.Builder()
                .url("https://securetoken.googleapis.com/v1/token?key=${URLEncoder.encode(key, "UTF-8")}")
                .post(form.toRequestBody("application/x-www-form-urlencoded".toMediaType()))
                .build()
            client.newCall(req).execute().use { res ->
                if (!res.isSuccessful) return null
                val j = JSONObject(res.body?.string() ?: "{}")
                val tok = j.optString("id_token", "")
                val newRt = j.optString("refresh_token", rt)
                if (tok.isNotBlank()) store.refreshToken = newRt
                tok.ifBlank { null }
            }
        } catch (_: Throwable) {
            null
        }
    }
}
