package home.rowlet.app.data

import android.content.Context
import home.rowlet.app.widget.WidgetNetwork
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import android.net.nsd.NsdManager
import android.net.nsd.NsdServiceInfo
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import okhttp3.Call
import okhttp3.MediaType.Companion.toMediaType
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.RequestBody.Companion.toRequestBody
import org.json.JSONObject
import java.io.BufferedReader
import java.io.InputStreamReader
import java.net.InetAddress
import java.net.URLEncoder
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicReference

data class CommandResult(
    val ok: Boolean,
    val reply: String = "",
    val error: String = "",
    val latencyMs: Long = 0L,
    val via: LinkMode = LinkMode.UNREACHABLE,
)

class RowletRepository(
    private val context: Context,
    private val store: SecureStore,
) {
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.IO)
    private val lanClient = OkHttpClient.Builder()
        .connectTimeout(1600, TimeUnit.MILLISECONDS)
        .readTimeout(6500, TimeUnit.MILLISECONDS)
        .writeTimeout(3000, TimeUnit.MILLISECONDS)
        .retryOnConnectionFailure(false)
        .build()

    private val tellClient = OkHttpClient.Builder()
        .connectTimeout(2000, TimeUnit.MILLISECONDS)
        .readTimeout(28000, TimeUnit.MILLISECONDS)
        .writeTimeout(3000, TimeUnit.MILLISECONDS)
        .retryOnConnectionFailure(false)
        .build()

    private val cloudClient = OkHttpClient.Builder()
        .connectTimeout(5000, TimeUnit.MILLISECONDS)
        .readTimeout(10000, TimeUnit.MILLISECONDS)
        .writeTimeout(5000, TimeUnit.MILLISECONDS)
        .build()

    private val sseClient = OkHttpClient.Builder()
        .connectTimeout(6000, TimeUnit.MILLISECONDS)
        .readTimeout(65000, TimeUnit.MILLISECONDS)
        .build()

    private val activeSseCall = AtomicReference<Call?>(null)
    private var mainLoopJob: Job? = null
    private var sseJob: Job? = null
    private var cloudPingJob: Job? = null
    private var networkCallback: ConnectivityManager.NetworkCallback? = null

    private var activeLanBaseUrl: String? = null
    private var faceSeqCounter: Int = 0
    private var lastFaceFetchMs: Long = 0L
    private var lastFaceBytes: ByteArray? = null
    private var lastReachableTime: String = ""
    private var unreachableSinceMs: Long = 0L
    private var idToken: String = ""
    private var tokenExpiresMs: Long = 0L
    private var forceCloudOnly: Boolean = false
    private var forceDemoMode: Boolean = false

    private val _uiState = MutableStateFlow(
        AppUiState(
            snapshot = RowletSnapshot(linkMode = LinkMode.UNREACHABLE, mood = "offline"),
            speakAloud = store.speakWhenHome,
            paired = store.isPaired,
            lanHost = store.lanHost,
            isDark = store.darkTheme,
        )
    )
    val uiState: StateFlow<AppUiState> = _uiState.asStateFlow()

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

    fun startForeground() {
        if (forceDemoMode) return
        stopForeground()
        registerNetworkCallback()
        mainLoopJob = scope.launch { runMainLoop() }
    }

    fun stopForeground() {
        mainLoopJob?.cancel()
        mainLoopJob = null
        stopSse()
        unregisterNetworkCallback()
        lanClient.dispatcher.cancelAll()
        cloudClient.dispatcher.cancelAll()
    }

    fun setDarkTheme(dark: Boolean) {
        store.darkTheme = dark
        _uiState.update { it.copy(isDark = dark) }
    }

    fun setSpeakAloud(speak: Boolean) {
        val mode = _uiState.value.snapshot.linkMode
        if (mode == LinkMode.HOME) store.speakWhenHome = speak
        _uiState.update { it.copy(speakAloud = speak) }
    }

    fun setLanHost(host: String) {
        val clean = host.trim()
        if (clean.isEmpty() || !isLocalAddress(clean)) return
        if (store.lanHost != clean) {
            store.cachedLanIp = ""
        }
        store.lanHost = clean
        activeLanBaseUrl = null
        _uiState.update { it.copy(lanHost = clean) }
        restartNow()
    }

    fun setForceCloud(enabled: Boolean) {
        forceCloudOnly = enabled
        restartNow()
    }

    fun enableDemoMode(snapshot: RowletSnapshot) {
        forceDemoMode = true
        stopForeground()
        _uiState.update { it.copy(snapshot = snapshot) }
    }

    fun exitDemoMode() {
        forceDemoMode = false
        startForeground()
    }

    fun restartNow() {
        if (forceDemoMode) return
        if (mainLoopJob != null) {
            startForeground()
        }
    }

    private fun registerNetworkCallback() {
        val cm = context.getSystemService(Context.CONNECTIVITY_SERVICE) as? ConnectivityManager ?: return
        val cb = object : ConnectivityManager.NetworkCallback() {
            override fun onAvailable(network: Network) {
                activeLanBaseUrl = null
                scope.launch {
                    delay(200)
                    if (mainLoopJob?.isActive == true) {
                        probeOnce()
                    }
                }
            }

            override fun onLost(network: Network) {
                activeLanBaseUrl = null
                stopSse()
                markUnreachable()
            }
        }
        try {
            cm.registerDefaultNetworkCallback(cb)
            networkCallback = cb
        } catch (_: Exception) {
        }
    }

    private fun unregisterNetworkCallback() {
        val cb = networkCallback ?: return
        val cm = context.getSystemService(Context.CONNECTIVITY_SERVICE) as? ConnectivityManager ?: return
        try {
            cm.unregisterNetworkCallback(cb)
        } catch (_: Exception) {
        }
        networkCallback = null
    }

    private fun isOnWifi(): Boolean {
        val cm = context.getSystemService(Context.CONNECTIVITY_SERVICE) as? ConnectivityManager ?: return false
        val active = cm.activeNetwork ?: return false
        val caps = cm.getNetworkCapabilities(active) ?: return false
        return caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) ||
            caps.hasTransport(NetworkCapabilities.TRANSPORT_ETHERNET)
    }

    private fun resolveLanCandidates(): List<String> {
        val out = LinkedHashSet<String>()
        val configured = store.lanHost.trim()
        val port = configured.substringAfter(':', "8080")
        val hostOnly = configured.substringBefore(':')

        if (isLocalAddress(hostOnly)) {
            // Try direct IP first if configured as IP, otherwise cached IP first
            if (hostOnly.matches(Regex("^\\d+\\.\\d+\\.\\d+\\.\\d+$"))) {
                out.add("http://$hostOnly:$port")
            } else {
                val cached = store.cachedLanIp
                if (cached.isNotBlank() && isLocalAddress(cached)) {
                    out.add("http://$cached:$port")
                }
                try {
                    val resolved = InetAddress.getByName(hostOnly).hostAddress
                    if (!resolved.isNullOrBlank() && isLocalAddress(resolved)) {
                        store.cachedLanIp = resolved
                        out.add("http://$resolved:$port")
                    }
                } catch (_: Exception) {
                }
                out.add("http://$hostOnly:$port")
            }
        }
        return out.toList()
    }

    private suspend fun runMainLoop() {
        while (currentCoroutineContext().isActive) {
            val ok = probeOnce()
            val delayMs = when {
                _uiState.value.snapshot.linkMode == LinkMode.HOME -> 1200L
                _uiState.value.snapshot.linkMode == LinkMode.INTERNET -> 4000L
                ok -> 1500L
                else -> 1800L // Fast reconnect < 5s target
            }
            delay(delayMs)
        }
    }

    private suspend fun probeOnce(): Boolean {
        // 1. Prefer direct LAN when on Wi-Fi (or explicit loopback fake server)
        val allowLan = !forceCloudOnly && (isOnWifi() || store.lanHost.startsWith("127.0.0.1") || store.lanHost.startsWith("localhost"))
        if (allowLan) {
            val current = activeLanBaseUrl
            val candidates = if (current != null) listOf(current) else resolveLanCandidates()
            for (base in candidates) {
                val snap = fetchLanState(base)
                if (snap != null) {
                    activeLanBaseUrl = base
                    stopSse()
                    val wasAway = _uiState.value.snapshot.linkMode != LinkMode.HOME
                    unreachableSinceMs = 0L
                    lastReachableTime = nowClock()
                    // Poll Rowlet's exact C++ face snapshot (`GET /face`, 860 bytes) once a second
                    val nowMs = System.currentTimeMillis()
                    if (nowMs - lastFaceFetchMs >= 950L) {
                        lastFaceFetchMs = nowMs
                        val fb = fetchLanFaceBytes(base)
                        if (fb != null) {
                            lastFaceBytes = fb
                            faceSeqCounter++
                        }
                    }
                    val withFace = snap.copy(
                        faceSnapshot = lastFaceBytes ?: snap.faceSnapshot,
                        faceSeq = faceSeqCounter,
                    )
                    _uiState.update { st ->
                        st.copy(
                            snapshot = withFace,
                            speakAloud = if (wasAway) store.speakWhenHome else st.speakAloud,
                        )
                    }
                    return true
                }
            }
            activeLanBaseUrl = null
        }

        // 2. Fallback to Firebase RTDB if paired
        if (store.isPaired) {
            val cloudOk = fetchCloudStateAndTalks()
            if (cloudOk) {
                ensureSseRunning()
                return true
            }
        }

        stopSse()
        markUnreachable()
        return false
    }

    private fun fetchLanFaceBytes(baseUrl: String): ByteArray? {
        return try {
            val req = Request.Builder().url("$baseUrl/face").get().build()
            lanClient.newCall(req).execute().use { res ->
                if (!res.isSuccessful) return null
                val bytes = res.body?.bytes() ?: return null
                if (bytes.size == 860) bytes else null
            }
        } catch (_: Exception) {
            null
        }
    }

    private fun fetchLanState(baseUrl: String): RowletSnapshot? {
        return try {
            val req = Request.Builder().url("$baseUrl/state").get().build()
            lanClient.newCall(req).execute().use { res ->
                if (!res.isSuccessful) return null
                val body = res.body?.string() ?: return null
                val json = JSONObject(body)
                if (!json.has("rowlet")) return null
                val hostPart = baseUrl.removePrefix("http://").substringBefore(':')
                if (hostPart.matches(Regex("^\\d+\\.\\d+\\.\\d+\\.\\d+$")) && !hostPart.startsWith("127.")) {
                    store.cachedLanIp = hostPart
                }
                WidgetNetwork.saveCachedState(context, body, LinkMode.HOME, lastFaceBytes)
                val cur = _uiState.value.snapshot
                RowletJson.parseSnapshot(
                    json,
                    LinkMode.HOME,
                    previousTalks = cur.talks,
                    previousTalksKnown = cur.talksKnown,
                    previousNotes = cur.notes,
                    previousNotesKnown = cur.notesKnown,
                )
            }
        } catch (_: Exception) {
            null
        }
    }

    private fun markUnreachable() {
        val nowMs = System.currentTimeMillis()
        if (unreachableSinceMs == 0L) unreachableSinceMs = nowMs
        val sinceText = lastReachableTime.ifBlank {
            SimpleDateFormat("HH:mm", Locale.getDefault()).format(Date(unreachableSinceMs))
        }
        _uiState.update { st ->
            st.copy(
                snapshot = st.snapshot.copy(
                    linkMode = LinkMode.UNREACHABLE,
                    unreachableSince = sinceText,
                    online = false,
                    mood = "offline",
                )
            )
        }
    }

    private fun nowClock(): String = SimpleDateFormat("HH:mm", Locale.getDefault()).format(Date())

    // ------------------------------------------------------------------ Firebase Auth & RTDB REST/SSE
    private fun ensureCloudAuth(): String? {
        val now = System.currentTimeMillis()
        if (idToken.isNotBlank() && now < tokenExpiresMs - 60_000L) return idToken
        val apiKey = store.firebaseApiKey
        if (apiKey.isBlank()) return null

        // Try refresh token first
        val rt = store.refreshToken
        if (rt.isNotBlank()) {
            try {
                val form = "grant_type=refresh_token&refresh_token=${URLEncoder.encode(rt, "UTF-8")}"
                val req = Request.Builder()
                    .url("https://securetoken.googleapis.com/v1/token?key=${URLEncoder.encode(apiKey, "UTF-8")}")
                    .post(form.toRequestBody("application/x-www-form-urlencoded".toMediaType()))
                    .build()
                cloudClient.newCall(req).execute().use { res ->
                    if (res.isSuccessful) {
                        val j = JSONObject(res.body?.string() ?: "{}")
                        idToken = j.optString("id_token", "")
                        val uid = j.optString("user_id", "")
                        val newRt = j.optString("refresh_token", rt)
                        val exp = j.optLong("expires_in", 3600L)
                        if (idToken.isNotBlank()) {
                            store.refreshToken = newRt
                            if (uid.isNotBlank()) store.phoneUid = uid
                            tokenExpiresMs = now + exp * 1000L
                            return idToken
                        }
                    }
                }
            } catch (_: Exception) {
            }
        }

        // Anonymous sign-up
        return try {
            val req = Request.Builder()
                .url("https://identitytoolkit.googleapis.com/v1/accounts:signUp?key=${URLEncoder.encode(apiKey, "UTF-8")}")
                .post("""{"returnSecureToken":true}""".toRequestBody("application/json".toMediaType()))
                .build()
            cloudClient.newCall(req).execute().use { res ->
                if (!res.isSuccessful) return null
                val j = JSONObject(res.body?.string() ?: "{}")
                idToken = j.optString("idToken", "")
                val uid = j.optString("localId", "")
                val newRt = j.optString("refreshToken", "")
                val exp = j.optLong("expiresIn", 3600L)
                if (idToken.isBlank()) return null
                store.refreshToken = newRt
                if (uid.isNotBlank()) store.phoneUid = uid
                tokenExpiresMs = now + exp * 1000L
                idToken
            }
        } catch (_: Exception) {
            null
        }
    }

    private fun fetchCloudStateAndTalks(): Boolean {
        val db = store.firebaseDbUrl
        if (!db.startsWith("https://")) return false
        val token = ensureCloudAuth() ?: return false
        val dev = store.deviceId
        return try {
            val stateReq = Request.Builder()
                .url("$db/devices/$dev/state.json?auth=${URLEncoder.encode(token, "UTF-8")}")
                .get()
                .build()
            val stateJson = cloudClient.newCall(stateReq).execute().use { res ->
                if (!res.isSuccessful) return false
                val txt = res.body?.string() ?: return false
                if (txt == "null" || txt.isBlank()) return false
                JSONObject(txt)
            }

            // Check presence freshness
            val presReq = Request.Builder()
                .url("$db/devices/$dev/presence.json?auth=${URLEncoder.encode(token, "UTF-8")}")
                .get()
                .build()
            val presOnline = cloudClient.newCall(presReq).execute().use { res ->
                if (!res.isSuccessful) true else {
                    val txt = res.body?.string() ?: "null"
                    if (txt == "null") false else {
                        val p = JSONObject(txt)
                        val age = (System.currentTimeMillis() / 1000L) - p.optLong("at", 0L)
                        p.optBoolean("online", false) && age < 60L
                    }
                }
            }

            // Fetch talks (last hour)
            val talksReq = Request.Builder()
                .url("$db/devices/$dev/talks.json?auth=${URLEncoder.encode(token, "UTF-8")}")
                .get()
                .build()
            val talksList = cloudClient.newCall(talksReq).execute().use { res ->
                if (!res.isSuccessful) null else {
                    val txt = res.body?.string() ?: "null"
                    if (txt == "null") emptyList() else RowletJson.parseTalksObject(JSONObject(txt))
                }
            }

            // Fetch notes (last hour) — quiet if refused (e.g. rules not yet deployed or permission denied)
            val notesList = try {
                val notesReq = Request.Builder()
                    .url("$db/devices/$dev/notes.json?auth=${URLEncoder.encode(token, "UTF-8")}")
                    .get()
                    .build()
                cloudClient.newCall(notesReq).execute().use { res ->
                    if (!res.isSuccessful) null else {
                        val txt = res.body?.string() ?: "null"
                        if (txt == "null" || txt.isBlank()) emptyList() else RowletJson.parseNotesObject(JSONObject(txt))
                    }
                }
            } catch (_: Exception) {
                null
            }

            val wasInternet = _uiState.value.snapshot.linkMode == LinkMode.INTERNET
            if (!stateJson.has("gemini_limit") || stateJson.isNull("gemini_limit")) {
                try {
                    val glReq = Request.Builder()
                        .url("$db/devices/$dev/gemini_limit.json?auth=${URLEncoder.encode(token, "UTF-8")}")
                        .get()
                        .build()
                    cloudClient.newCall(glReq).execute().use { res ->
                        if (res.isSuccessful) {
                            val txt = res.body?.string() ?: ""
                            if (txt.isNotBlank() && txt != "null") stateJson.put("gemini_limit", JSONObject(txt))
                        }
                    }
                } catch (_: Exception) {
                }
            }
            WidgetNetwork.saveCachedState(context, stateJson.toString(), LinkMode.INTERNET, null)
            var snap = RowletJson.parseSnapshot(
                stateJson,
                if (presOnline) LinkMode.INTERNET else LinkMode.UNREACHABLE,
                previousTalks = talksList ?: _uiState.value.snapshot.talks,
                previousTalksKnown = talksList != null || _uiState.value.snapshot.talksKnown,
                previousNotes = notesList ?: _uiState.value.snapshot.notes,
                previousNotesKnown = notesList != null || _uiState.value.snapshot.notesKnown,
            )
            if (!presOnline) {
                snap = snap.copy(
                    mood = "offline",
                    online = false,
                    unreachableSince = lastReachableTime.ifBlank { nowClock() },
                )
            } else {
                unreachableSinceMs = 0L
                lastReachableTime = nowClock()
            }

            _uiState.update { st ->
                st.copy(
                    snapshot = snap,
                    // Away from home: speak aloud defaults OFF even on cold start directly into INTERNET
                    speakAloud = if (presOnline && !wasInternet) false else st.speakAloud,
                )
            }
            presOnline
        } catch (_: Exception) {
            false
        }
    }

    private fun ensureSseRunning() {
        if (sseJob?.isActive != true) {
            sseJob = scope.launch { runStateSse() }
        }
        // Keep Rowlet publishing instant state updates while open over internet: ping at start + every 40s
        if (cloudPingJob?.isActive != true) {
            cloudPingJob = scope.launch {
                while (currentCoroutineContext().isActive && store.isPaired && !forceDemoMode) {
                    if (_uiState.value.snapshot.linkMode == LinkMode.INTERNET) {
                        sendCloudCommand("ping", "", false, System.currentTimeMillis())
                    }
                    delay(40_000L)
                }
            }
        }
    }

    private fun stopSse() {
        sseJob?.cancel()
        sseJob = null
        cloudPingJob?.cancel()
        cloudPingJob = null
        activeSseCall.getAndSet(null)?.cancel()
    }

    private suspend fun runStateSse() {
        val db = store.firebaseDbUrl
        val dev = store.deviceId
        while (currentCoroutineContext().isActive && store.isPaired) {
            try {
                val token = ensureCloudAuth()
                if (token == null) {
                    delay(2000)
                } else {
                    val req = Request.Builder()
                        .url("$db/devices/$dev/state.json?auth=${URLEncoder.encode(token, "UTF-8")}")
                        .header("Accept", "text/event-stream")
                        .build()
                    val call = sseClient.newCall(req)
                    activeSseCall.set(call)
                    call.execute().use { res ->
                        if (!res.isSuccessful) throw RuntimeException("SSE HTTP ${res.code}")
                        val body = res.body ?: throw RuntimeException("empty SSE body")
                        BufferedReader(InputStreamReader(body.byteStream())).use { reader ->
                            var ev = ""
                            val data = StringBuilder()
                            var eof = false
                            while (currentCoroutineContext().isActive && !eof) {
                                val line = reader.readLine()
                                if (line == null) {
                                    eof = true
                                } else {
                                    when {
                                        line.startsWith("event:") -> ev = line.removePrefix("event:").trim()
                                        line.startsWith("data:") -> data.append(line.removePrefix("data:").trim())
                                        line.isEmpty() -> {
                                            if ((ev == "put" || ev == "patch") && data.isNotEmpty()) {
                                                handleStateSseEvent(data.toString())
                                            }
                                            ev = ""
                                            data.setLength(0)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            } catch (e: CancellationException) {
                throw e
            } catch (_: Exception) {
                delay(2000)
            } finally {
                activeSseCall.set(null)
            }
        }
    }

    private fun handleStateSseEvent(raw: String) {
        try {
            val payload = JSONObject(raw)
            val path = payload.optString("path", "/")
            if (path == "/" && !payload.isNull("data")) {
                val j = payload.optJSONObject("data") ?: return
                val cur = _uiState.value.snapshot
                val snap = RowletJson.parseSnapshot(
                    j,
                    LinkMode.INTERNET,
                    previousTalks = cur.talks,
                    previousTalksKnown = cur.talksKnown,
                    previousNotes = cur.notes,
                    previousNotesKnown = cur.notesKnown,
                )
                _uiState.update { it.copy(snapshot = snap) }
            }
        } catch (_: Exception) {
        }
    }

    // ------------------------------------------------------------------ Commands (auto LAN or signed cloud)
    suspend fun sendCommand(
        cmd: String,
        arg: String = "",
        speak: Boolean = _uiState.value.speakAloud,
    ): CommandResult = withContext(Dispatchers.IO) {
        val t0 = System.currentTimeMillis()
        if (forceDemoMode) {
            delay(180)
            return@withContext CommandResult(ok = true, reply = "Done (example mode)", latencyMs = 180, via = LinkMode.HOME)
        }

        val mode = _uiState.value.snapshot.linkMode
        val lanBase = activeLanBaseUrl
        if (mode == LinkMode.HOME && lanBase != null && !forceCloudOnly) {
            return@withContext sendLanCommand(lanBase, cmd, arg, t0)
        }
        if (store.isPaired) {
            return@withContext sendCloudCommand(cmd, arg, speak, t0)
        }
        CommandResult(ok = false, error = "Not reachable", via = LinkMode.UNREACHABLE)
    }

    private suspend fun sendLanCommand(baseUrl: String, cmd: String, arg: String, t0: Long): CommandResult {
        val line = if (arg.isEmpty()) cmd else "$cmd $arg"
        val prevSaid = _uiState.value.snapshot.lastSaid
        val prevHeard = _uiState.value.snapshot.lastHeard
        return try {
            val req = Request.Builder()
                .url("$baseUrl/do")
                .post(line.toRequestBody("text/plain; charset=utf-8".toMediaType()))
                .build()
            val client = if (cmd == "tell") tellClient else lanClient
            val immediate = client.newCall(req).execute().use { res ->
                val text = res.body?.string() ?: ""
                if (!res.isSuccessful) {
                    return CommandResult(ok = false, error = text.ifBlank { "HTTP ${res.code}" }, latencyMs = System.currentTimeMillis() - t0, via = LinkMode.HOME)
                }
                text
            }
            // Refresh state + exact native face immediately after any command!
            fetchLanState(baseUrl)?.let { snap ->
                val fb = fetchLanFaceBytes(baseUrl)
                if (fb != null) {
                    lastFaceBytes = fb
                    faceSeqCounter++
                }
                _uiState.update { st ->
                    st.copy(snapshot = snap.copy(faceSnapshot = lastFaceBytes ?: snap.faceSnapshot, faceSeq = faceSeqCounter))
                }
            }
            // Real Rowlet `tell` returns the final sentence directly; `say` returns "ok" immediately
            if (cmd == "say" && immediate.trim().equals("ok", ignoreCase = true)) {
                val deadline = System.currentTimeMillis() + 12_000L
                while (System.currentTimeMillis() < deadline) {
                    delay(350)
                    val snap = fetchLanState(baseUrl)
                    if (snap != null && snap.lastSaid.isNotBlank() && (snap.lastSaid != prevSaid || snap.lastHeard != prevHeard)) {
                        _uiState.update { it.copy(snapshot = snap) }
                        return CommandResult(ok = true, reply = snap.lastSaid, latencyMs = System.currentTimeMillis() - t0, via = LinkMode.HOME)
                    }
                }
            }
            CommandResult(ok = true, reply = immediate, latencyMs = System.currentTimeMillis() - t0, via = LinkMode.HOME)
        } catch (e: Exception) {
            CommandResult(ok = false, error = e.message ?: "Connection failed", latencyMs = System.currentTimeMillis() - t0, via = LinkMode.HOME)
        }
    }

    private suspend fun sendCloudCommand(cmd: String, arg: String, speak: Boolean, t0: Long): CommandResult {
        val db = store.firebaseDbUrl
        val dev = store.deviceId
        val token = ensureCloudAuth() ?: return CommandResult(ok = false, error = "Auth failed", via = LinkMode.INTERNET)
        val cmdId = "c${System.currentTimeMillis()}_${Crypto.randomHex(4)}"
        val ts = System.currentTimeMillis() / 1000L
        val nonce = Crypto.randomHex(16)
        val sig = Crypto.signCommand(store.hmacKey, cmdId, ts, nonce, speak, cmd, arg)

        val body = JSONObject().apply {
            put("id", cmdId)
            put("cmd", cmd)
            put("arg", arg)
            put("speak", speak)
            put("ts", ts)
            put("nonce", nonce)
            put("sig", sig)
        }

        try {
            val putReq = Request.Builder()
                .url("$db/devices/$dev/cmds/$cmdId.json?auth=${URLEncoder.encode(token, "UTF-8")}")
                .put(body.toString().toRequestBody("application/json".toMediaType()))
                .build()
            cloudClient.newCall(putReq).execute().use { res ->
                if (!res.isSuccessful) {
                    return CommandResult(ok = false, error = "Cloud rejected (${res.code})", via = LinkMode.INTERNET)
                }
            }

            // Poll ack quickly until confirmed (typically 150-600 ms over Singapore RTDB)
            val deadline = System.currentTimeMillis() + 12_000L
            while (System.currentTimeMillis() < deadline) {
                delay(120)
                val ackReq = Request.Builder()
                    .url("$db/devices/$dev/acks/$cmdId.json?auth=${URLEncoder.encode(token, "UTF-8")}")
                    .get()
                    .build()
                val ack = cloudClient.newCall(ackReq).execute().use { res ->
                    if (!res.isSuccessful) null else {
                        val txt = res.body?.string() ?: "null"
                        if (txt == "null" || txt.isBlank()) null else JSONObject(txt)
                    }
                }
                if (ack != null) {
                    val dt = System.currentTimeMillis() - t0
                    val ok = ack.optBoolean("ok", false)
                    return CommandResult(
                        ok = ok,
                        reply = ack.optString("reply", ""),
                        error = ack.optString("error", if (ok) "" else "Failed"),
                        latencyMs = dt,
                        via = LinkMode.INTERNET,
                    )
                }
            }
            return CommandResult(ok = false, error = "No answer in time", latencyMs = System.currentTimeMillis() - t0, via = LinkMode.INTERNET)
        } catch (e: Exception) {
            return CommandResult(ok = false, error = e.message ?: "Network error", latencyMs = System.currentTimeMillis() - t0, via = LinkMode.INTERNET)
        }
    }

    // ------------------------------------------------------------------ One-time pairing over LAN
    suspend fun pairWithBridge(
        bridgeHostPort: String,
        apiKey: String,
    ): CommandResult = withContext(Dispatchers.IO) {
        val clean = bridgeHostPort.trim().removePrefix("http://").trimEnd('/')
        if (!isLocalAddress(clean)) {
            return@withContext CommandResult(ok = false, error = "Pairing only allowed on home Wi-Fi")
        }
        try {
            // Auto-discover Firebase API key from LAN pairing door if user left it blank
            var keyToUse = apiKey.trim()
            if (keyToUse.isBlank()) {
                val statusReq = Request.Builder().url("http://$clean/pair/status").get().build()
                lanClient.newCall(statusReq).execute().use { sr ->
                    if (sr.isSuccessful) {
                        val sj = JSONObject(sr.body?.string() ?: "{}")
                        if (sj.optBoolean("open", false)) {
                            keyToUse = sj.optString("apiKey", "")
                        }
                    }
                }
            }
            // Ensure phone has a Firebase Anonymous Auth UID first
            val tempOld = store.firebaseApiKey
            if (keyToUse.isNotBlank()) store.firebaseApiKey = keyToUse
            val token = ensureCloudAuth()
            if (token == null || store.phoneUid.isBlank()) {
                store.firebaseApiKey = tempOld
                return@withContext CommandResult(ok = false, error = "Could not create phone identity")
            }
            val payload = JSONObject().apply { put("phoneUid", store.phoneUid) }
            val req = Request.Builder()
                .url("http://$clean/pair")
                .post(payload.toString().toRequestBody("application/json".toMediaType()))
                .build()
            lanClient.newCall(req).execute().use { res ->
                val txt = res.body?.string() ?: "{}"
                val j = JSONObject(txt)
                if (!res.isSuccessful || !j.optBoolean("ok", false)) {
                    return@withContext CommandResult(ok = false, error = j.optString("why", "Pairing failed (${res.code})"))
                }
                store.savePairing(
                    deviceId = j.optString("deviceId", "main"),
                    hmacKey = j.optString("hmacKey", ""),
                    databaseURL = j.optString("databaseURL", ""),
                    apiKey = j.optString("apiKey", apiKey),
                )
                store.bridgeHost = clean
                WidgetNetwork.refreshAllWidgets(context)
                _uiState.update { it.copy(paired = store.isPaired, pairingStatus = "Paired") }
                CommandResult(ok = true, reply = "Paired with Rowlet")
            }
        } catch (e: Exception) {
            CommandResult(ok = false, error = e.message ?: "Pairing error")
        }
    }

    /**
     * Send signed config to `/devices/{deviceId}/config` (cloud rules live since 20:13).
     * Never throws; if refused, returns ok=false quietly.
     * Note: for "normal", callers send the normal signed command `config normal`.
     */
    suspend fun sendConfig(
        values: Map<String, Double>,
        note: String,
    ): CommandResult = withContext(Dispatchers.IO) {
        val t0 = System.currentTimeMillis()
        if (forceDemoMode) {
            return@withContext CommandResult(ok = true, reply = "Saved (example mode)", via = LinkMode.HOME)
        }
        val nextVersion = (_uiState.value.snapshot.config?.version ?: 0) + 1
        val atSec = System.currentTimeMillis() / 1000L
        val sigKey = if (store.hmacKey.isNotBlank()) store.hmacKey else "fake-lan-key"
        val sig = Crypto.signConfig(sigKey, nextVersion, values)
        val valuesJson = JSONObject()
        values.forEach { (k, v) -> valuesJson.put(k, String.format(Locale.US, "%.2f", v).toDouble()) }
        val payload = JSONObject().apply {
            put("version", nextVersion)
            put("at", atSec)
            put("note", note.take(200))
            put("values", valuesJson)
            put("sig", sig)
        }

        // Prefer cloud `/devices/{deviceId}/config` when paired
        if (store.isPaired) {
            val db = store.firebaseDbUrl
            val dev = store.deviceId
            val token = ensureCloudAuth()
            if (token != null && db.startsWith("https://")) {
                try {
                    val req = Request.Builder()
                        .url("$db/devices/$dev/config.json?auth=${URLEncoder.encode(token, "UTF-8")}")
                        .put(payload.toString().toRequestBody("application/json".toMediaType()))
                        .build()
                    cloudClient.newCall(req).execute().use { res ->
                        if (res.isSuccessful) {
                            return@withContext CommandResult(
                                ok = true,
                                reply = "Sensitivity sent (v$nextVersion)",
                                latencyMs = System.currentTimeMillis() - t0,
                                via = LinkMode.INTERNET,
                            )
                        }
                        return@withContext CommandResult(
                            ok = false,
                            error = "Settings refused (${res.code})",
                            latencyMs = System.currentTimeMillis() - t0,
                            via = LinkMode.INTERNET,
                        )
                    }
                } catch (e: Exception) {
                    return@withContext CommandResult(
                        ok = false,
                        error = e.message ?: "Network error",
                        latencyMs = System.currentTimeMillis() - t0,
                        via = LinkMode.INTERNET,
                    )
                }
            }
        }

        // Fallback for LAN fake server testing
        val lanBase = activeLanBaseUrl
        if (lanBase != null && !forceCloudOnly) {
            try {
                val req = Request.Builder()
                    .url("$lanBase/config")
                    .post(payload.toString().toRequestBody("application/json".toMediaType()))
                    .build()
                lanClient.newCall(req).execute().use { res ->
                    if (res.isSuccessful) {
                        fetchLanState(lanBase)?.let { snap ->
                            _uiState.update { it.copy(snapshot = snap) }
                        }
                        return@withContext CommandResult(
                            ok = true,
                            reply = "Sensitivity sent (v$nextVersion)",
                            latencyMs = System.currentTimeMillis() - t0,
                            via = LinkMode.HOME,
                        )
                    }
                }
            } catch (_: Exception) {
            }
        }

        CommandResult(ok = false, error = "Pair phone to send settings", via = LinkMode.UNREACHABLE)
    }

    /** Optional helper: fetch bridge apiKey/status over LAN before pairing */
    suspend fun fetchLiveScreenBytes(): ByteArray? = withContext(Dispatchers.IO) {
        val base = activeLanBaseUrl ?: return@withContext null
        try {
            val req = Request.Builder().url("$base/screen").get().build()
            lanClient.newCall(req).execute().use { res ->
                if (!res.isSuccessful) null else res.body?.bytes()
            }
        } catch (_: Exception) {
            null
        }
    }
}
