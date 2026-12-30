package home.rowlet.app

import android.Manifest
import android.app.Activity
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Bundle
import android.speech.RecognizerIntent
import androidx.activity.compose.BackHandler
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.core.content.ContextCompat
import androidx.fragment.app.FragmentActivity
import home.rowlet.app.data.BiometricGate
import home.rowlet.app.phone.CameraAsk
import home.rowlet.app.phone.HoldToTalkController
import home.rowlet.app.phone.LiveVoiceAndWake
import home.rowlet.app.phone.LocationBody
import home.rowlet.app.phone.LocationWish
import home.rowlet.app.phone.ParsedLocationCommand
import home.rowlet.app.phone.PhoneBodyActions
import home.rowlet.app.phone.PhoneSpeechOut
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import home.rowlet.app.ui.screens.RowletHomeScreen
import androidx.compose.animation.Crossfade
import androidx.compose.animation.core.tween
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.platform.LocalView
import androidx.core.view.WindowCompat
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import androidx.lifecycle.lifecycleScope
import home.rowlet.app.data.AcState
import home.rowlet.app.data.CheckStatus
import home.rowlet.app.data.CheckupItem
import home.rowlet.app.data.CommandResult
import home.rowlet.app.data.LinkMode
import home.rowlet.app.data.PhoneCapabilities
import home.rowlet.app.data.RowletRepository
import home.rowlet.app.data.RowletSnapshot
import home.rowlet.app.data.SecureStore
import home.rowlet.app.data.TileFeedback
import home.rowlet.app.data.TileStatus
import home.rowlet.app.data.sampleSnapshot
import home.rowlet.app.ui.screens.CheckupScreen
import home.rowlet.app.ui.screens.DashboardScreen
import home.rowlet.app.ui.screens.DesignDirection
import home.rowlet.app.ui.screens.InsideScreen
import home.rowlet.app.ui.screens.SettingsScreen
import home.rowlet.app.ui.screens.TalksScreen
import home.rowlet.app.ui.screens.WidgetsScreen
import home.rowlet.app.ui.theme.RowletTheme
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch

private enum class Page { ROWLET, REMOTE, TALKS, INSIDE, CHECKUP, SETTINGS, WIDGETS }

class MainActivity : FragmentActivity() {
    private lateinit var store: SecureStore
    private lateinit var repo: RowletRepository
    private lateinit var holdTalk: HoldToTalkController
    private lateinit var phoneSpeech: PhoneSpeechOut

    private var currentPage by mutableStateOf(Page.ROWLET)
    private var designDirection by mutableStateOf(DesignDirection.OBSIDIAN_CONSOLE)
    private var capabilitiesState by mutableStateOf(PhoneCapabilities())

    private var holdListening by mutableStateOf(false)
    private var holdCancelling by mutableStateOf(false)
    private var holdPartial by mutableStateOf("")
    private var holdLevel by mutableStateOf(0f)
    private var speakReplyOnPhone by mutableStateOf(false)
    private var phoneRinging by mutableStateOf(false)
    private var lastHandledRingAt by mutableStateOf(0L)
    private var locationStatusNote by mutableStateOf("")
    private var locationVersion by mutableStateOf(0)

    private val micPermissionLauncher = registerForActivityResult(
        ActivityResultContracts.RequestPermission()
    ) { granted ->
        if (!granted) {
            localFeedback.update { it.copy(askError = "Microphone permission is needed to hold and talk") }
        }
    }

    private var pendingLocationAction: (() -> Unit)? = null
    private val locationPermissionLauncher = registerForActivityResult(
        ActivityResultContracts.RequestMultiplePermissions()
    ) { grants ->
        val fine = grants[Manifest.permission.ACCESS_FINE_LOCATION] == true
        val coarse = grants[Manifest.permission.ACCESS_COARSE_LOCATION] == true
        if (fine || coarse) {
            pendingLocationAction?.invoke()
        } else {
            locationStatusNote = "Location permission denied — other features keep working."
            localFeedback.update { it.copy(askError = "Location permission is needed for home wishes") }
        }
        pendingLocationAction = null
    }

    private val cameraLauncher = registerForActivityResult(
        ActivityResultContracts.TakePicturePreview()
    ) { bitmap ->
        if (bitmap == null) return@registerForActivityResult
        localFeedback.update { it.copy(askBusy = true, askError = null, askReply = "Looking…") }
        lifecycleScope.launch {
            val host = repo.uiState.value.lanHost.takeIf { repo.uiState.value.snapshot.linkMode == LinkMode.HOME }
            val res = withContext(Dispatchers.IO) {
                CameraAsk.askAboutBitmap(bitmap, host)
            }
            localFeedback.update {
                if (res.ok) it.copy(askBusy = false, askReply = res.text, askError = null)
                else it.copy(askBusy = false, askReply = res.text, askError = null)
            }
            if (speakReplyOnPhone && res.text.isNotBlank()) {
                phoneSpeech.speak(res.text)
            }
        }
    }

    private val cameraPermissionLauncher = registerForActivityResult(
        ActivityResultContracts.RequestPermission()
    ) { granted ->
        if (granted) cameraLauncher.launch(null)
        else localFeedback.update { it.copy(askError = "Camera permission is needed for \"What is this?\"") }
    }

    // Local transient feedback for the 5 tile states
    private val localFeedback = MutableStateFlow(LocalTileState())

    private val speechLauncher = registerForActivityResult(
        ActivityResultContracts.StartActivityForResult()
    ) { result ->
        if (result.resultCode == Activity.RESULT_OK) {
            val spoken = result.data
                ?.getStringArrayListExtra(RecognizerIntent.EXTRA_RESULTS)
                ?.firstOrNull()
                ?.trim()
            if (!spoken.isNullOrBlank()) {
                askRowlet(spoken)
            }
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()

        store = SecureStore(applicationContext)
        repo = RowletRepository(applicationContext, store)
        capabilitiesState = loadCapabilities(store)
        phoneSpeech = PhoneSpeechOut(applicationContext)
        holdTalk = HoldToTalkController(
            context = applicationContext,
            onPartial = { txt -> runOnUiThread { holdPartial = txt } },
            onLevel = { lvl -> runOnUiThread { holdLevel = lvl } },
            onFinal = { spoken ->
                runOnUiThread {
                    holdListening = false
                    holdCancelling = false
                    holdPartial = ""
                    holdLevel = 0f
                    if (spoken.isNotBlank()) askRowlet(spoken)
                }
            },
            onError = { msg ->
                runOnUiThread {
                    holdListening = false
                    holdCancelling = false
                    holdPartial = ""
                    holdLevel = 0f
                    localFeedback.update { it.copy(askError = msg.ifBlank { null }) }
                }
            },
        )

        // Optional automation/test intent extras (used only for screenshot & test verification)
        applyLaunchIntent(intent)

        lifecycle.addObserver(LifecycleEventObserver { _, event ->
            when (event) {
                Lifecycle.Event.ON_START -> repo.startForeground()
                Lifecycle.Event.ON_STOP -> repo.stopForeground()
                else -> Unit
            }
        })

        setContent {
            val baseUi by repo.uiState.collectAsState()
            val fb by localFeedback.collectAsState()
            val mergedUi = baseUi.copy(
                askReply = fb.askReply,
                askBusy = fb.askBusy,
                askError = fb.askError,
                acFeedback = fb.ac,
                theatreFeedback = fb.theatre,
                musicFeedback = fb.music,
                rowletFeedback = fb.rowlet,
                timerFeedback = fb.timer,
                pairingBusy = fb.pairingBusy,
                pairingStatus = fb.pairingStatus,
            )

            val view = LocalView.current
            SideEffect {
                val controller = WindowCompat.getInsetsController(window, view)
                controller.isAppearanceLightStatusBars = !mergedUi.isDark
                controller.isAppearanceLightNavigationBars = !mergedUi.isDark
            }

            // "Where is my phone?" — ring when Rowlet requests it while reachable (no push required).
            val ringTs = mergedUi.snapshot.ringPhoneAt
            val nowSec = System.currentTimeMillis() / 1000L
            androidx.compose.runtime.LaunchedEffect(ringTs, capabilitiesState.ring) {
                if (ringTs > 0L && ringTs > lastHandledRingAt && (nowSec - ringTs) < 120L && capabilitiesState.ring) {
                    lastHandledRingAt = ringTs
                    phoneRinging = PhoneBodyActions.ringFindMyPhone(this@MainActivity)
                }
            }

            RowletTheme(darkTheme = mergedUi.isDark) {
                BackHandler(enabled = phoneRinging || holdListening || currentPage != Page.ROWLET) {
                    if (phoneRinging) {
                        PhoneBodyActions.stopRing()
                        phoneRinging = false
                    } else if (holdListening) {
                        holdTalk.cancel()
                        holdListening = false
                        holdCancelling = false
                        holdPartial = ""
                        holdLevel = 0f
                    } else if (currentPage == Page.WIDGETS) {
                        currentPage = Page.SETTINGS
                    } else if (currentPage != Page.ROWLET) {
                        currentPage = Page.ROWLET
                    }
                }
                Crossfade(
                    targetState = currentPage,
                    animationSpec = tween(200),
                    label = "page",
                ) { page ->
                    when (page) {
                        Page.ROWLET -> RowletHomeScreen(
                            ui = mergedUi,
                            holdListening = holdListening,
                            holdPartial = holdPartial,
                            holdLevel = holdLevel,
                            speakOnPhone = speakReplyOnPhone,
                            phoneRinging = phoneRinging,
                            onStopRinging = {
                                PhoneBodyActions.stopRing()
                                phoneRinging = false
                            },
                            onCameraAsk = { launchCameraAsk() },
                            onToggleSpeakOnPhone = { speakReplyOnPhone = !speakReplyOnPhone },
                            onSelectModel = { modelId ->
                                runRowletAction { repo.sendCommand("model", modelId) }
                            },
                            onSwitchMacWorker = { who ->
                                withBiometricIfNeeded(
                                    sensitive = true,
                                    title = "Switch Mac helper",
                                    subtitle = "Use $who on the Mac",
                                ) {
                                    runRowletAction { repo.sendCommand("mac", "use $who") }
                                }
                            },
                            onHoldStart = {
                                val granted = ContextCompat.checkSelfPermission(this@MainActivity, Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED
                                if (!granted) {
                                    micPermissionLauncher.launch(Manifest.permission.RECORD_AUDIO)
                                } else {
                                    holdCancelling = false
                                    holdPartial = ""
                                    holdLevel = 0f
                                    holdListening = holdTalk.start()
                                }
                            },
                            onHoldEnd = {
                                if (holdListening) holdTalk.finish()
                            },
                            onHoldCancel = {
                                holdTalk.cancel()
                                holdListening = false
                                holdCancelling = false
                                holdPartial = ""
                                holdLevel = 0f
                            },
                            onAskSubmit = { text -> askRowlet(text) },
                            onOpenRemote = { currentPage = Page.REMOTE },
                            onOpenTalks = { currentPage = Page.TALKS },
                            onOpenInside = { currentPage = Page.INSIDE },
                            onOpenCheckup = { currentPage = Page.CHECKUP },
                            onOpenSettings = { currentPage = Page.SETTINGS },
                        )

                        Page.REMOTE -> DashboardScreen(
                            ui = mergedUi,
                            direction = designDirection,
                            onOpenRowlet = { currentPage = Page.ROWLET },
                            onOpenTalks = { currentPage = Page.TALKS },
                            onOpenInside = { currentPage = Page.INSIDE },
                            onOpenCheckup = { currentPage = Page.CHECKUP },
                            onOpenSettings = { currentPage = Page.SETTINGS },
                            onAcToggle = {
                                val next = !mergedUi.snapshot.ac.on
                                runAcAction(if (next) "AC on" else "AC off") {
                                    repo.sendCommand("ac", """{"on":$next}""")
                                }
                            },
                            onAcTemp = { temp ->
                                runAcAction("Set AC to $temp") {
                                    repo.sendCommand("ac", """{"on":true,"temp":$temp}""")
                                }
                            },
                            onAcMode = { mode ->
                                runAcAction("Set AC mode $mode") {
                                    repo.sendCommand("ac", """{"on":true,"mode":"$mode"}""")
                                }
                            },
                            onAcFan = { fan ->
                                runAcAction("Set AC fan $fan") {
                                    repo.sendCommand("ac", """{"on":true,"fan":"$fan"}""")
                                }
                            },
                            onTheatreToggle = {
                                runTheatreAction { repo.sendCommand("send", "THEATRE|power|1") }
                            },
                            onTheatreVolumeDelta = { delta ->
                                val btn = if (delta > 0) "volume up" else "volume down"
                                runTheatreAction { repo.sendCommand("send", "THEATRE|$btn|1") }
                            },
                            onTheatreMute = {
                                runTheatreAction { repo.sendCommand("send", "THEATRE|mute|1") }
                            },
                            onTheatreSource = { src ->
                                val btn = when (src.uppercase()) {
                                    "MUSIC" -> "music"
                                    "MOVIE" -> "movie"
                                    "NEWS" -> "news"
                                    else -> "input"
                                }
                                runTheatreAction { repo.sendCommand("send", "THEATRE|$btn|1") }
                            },
                            onMusicToggle = {
                                runMusicAction {
                                    val playing = mergedUi.snapshot.music.playing
                                    repo.sendCommand("mac", if (playing) "pause" else "play the music")
                                }
                            },
                            onMusicPrev = {
                                runMusicAction { repo.sendCommand("mac", "previous song") }
                            },
                            onMusicNext = {
                                runMusicAction { repo.sendCommand("mac", "next song") }
                            },
                            onMusicVolume = { vol ->
                                runMusicAction { repo.sendCommand("mac", "volume $vol") }
                            },
                            onAskSubmit = { text -> askRowlet(text) },
                            onVoiceAsk = { launchVoiceInput() },
                            onRowletVolume = { vol ->
                                runRowletAction { repo.sendCommand("volume", vol.toString()) }
                            },
                            onToggleMic = {
                                runRowletAction { repo.sendCommand("mute") }
                            },
                            onToggleSpeakAloud = {
                                val next = !mergedUi.speakAloud
                                repo.setSpeakAloud(next)
                                runRowletAction { repo.sendCommand("silent", if (next) "0" else "1") }
                            },
                            onAddTimer = { secs, label ->
                                runTimerAction { repo.sendCommand("timer", "add|$secs|$label") }
                            },
                            onAddTimerFull = { secs, name, device, goal ->
                                val cleanName = name.replace("|", " ").trim()
                                runTimerAction { repo.sendCommand("timer", "add|$secs|$cleanName|$device|$goal") }
                            },
                            onEditTimer = { id, jsonPatch ->
                                runTimerAction { repo.sendCommand("timer", "edit|$id|$jsonPatch") }
                            },
                            onCancelTimer = { id ->
                                runTimerAction { repo.sendCommand("timer", "cancel|$id") }
                            },
                            onCancelAllTimers = {
                                runTimerAction { repo.sendCommand("timer", "cancel|all") }
                            },
                            onConfirmDeviceState = { device, isOn ->
                                val sentence = when (device) {
                                    "AC" -> if (isOn) "The AC is on right now" else "The AC is off right now"
                                    else -> if (isOn) "The home theatre is on right now" else "The home theatre is off right now"
                                }
                                if (device == "AC") {
                                    runAcAction(sentence) { repo.sendCommand("tell", sentence) }
                                } else {
                                    runTheatreAction { repo.sendCommand("tell", sentence) }
                                }
                            },
                        )

                        Page.TALKS -> TalksScreen(
                            talksKnown = mergedUi.snapshot.talksKnown,
                            talks = mergedUi.snapshot.talks,
                            lastHeard = mergedUi.snapshot.lastHeard,
                            lastSaid = mergedUi.snapshot.lastSaid,
                            onBack = { currentPage = Page.ROWLET },
                        )

                        Page.INSIDE -> InsideScreen(
                            snap = mergedUi.snapshot,
                            onVolume = { v -> runRowletAction { repo.sendCommand("volume", v.toString()) } },
                            onToggleMic = { runRowletAction { repo.sendCommand("mute") } },
                            onTalkMode = { on -> runRowletAction { repo.sendCommand("talk", if (on) "1" else "0") } },
                            onSwitchMacWorker = { who ->
                                withBiometricIfNeeded(
                                    sensitive = true,
                                    title = "Switch Mac helper",
                                    subtitle = "Use $who on the Mac",
                                ) {
                                    runRowletAction { repo.sendCommand("mac", "use ${who.replaceFirstChar { it.uppercase() }}") }
                                }
                            },
                            onBack = { currentPage = Page.ROWLET },
                        )

                        Page.CHECKUP -> {
                            val snap = mergedUi.snapshot
                            val updateBlocked = snap.timers.any { it.ringing || it.remainingSec <= 120 }
                            CheckupScreen(
                                items = buildCheckupItems(snap, mergedUi.paired, fb.checkupRunning),
                                running = fb.checkupRunning,
                                reportSentNote = fb.reportNote,
                                appVersion = BuildConfig.VERSION_NAME,
                                updateState = snap.update,
                                updateBlockedByTimer = updateBlocked,
                                configState = snap.config,
                                reachable = snap.linkMode != LinkMode.UNREACHABLE,
                                onInstallUpdate = { version ->
                                    BiometricGate.confirm(
                                        activity = this@MainActivity,
                                        title = "Install Rowlet v$version",
                                        subtitle = "Confirm with your fingerprint to install this update.",
                                        onApproved = {
                                            lifecycleScope.launch {
                                                val r = repo.sendCommand("update", version.toString())
                                                localFeedback.update {
                                                    it.copy(reportNote = r.reply.ifBlank { if (r.ok) "Update v$version started." else r.error })
                                                }
                                            }
                                        },
                                        onDenied = { why ->
                                            localFeedback.update { it.copy(reportNote = "Update cancelled: $why") }
                                        },
                                    )
                                },
                                onCheckUpdate = {
                                    lifecycleScope.launch {
                                        val r = repo.sendCommand("update", "check")
                                        localFeedback.update {
                                            it.copy(reportNote = r.reply.ifBlank { if (r.ok) "Checked for updates." else r.error })
                                        }
                                    }
                                },
                                onSetSensitivity = { level ->
                                    lifecycleScope.launch {
                                        val r = when (level) {
                                            "careful" -> repo.sendConfig(
                                                mapOf("ear1_limit" to 0.85, "ear2_limit" to 0.97),
                                                "Careful sensitivity",
                                            )
                                            "sensitive" -> repo.sendConfig(
                                                mapOf("ear1_limit" to 0.60, "ear2_limit" to 0.88),
                                                "Very sensitive",
                                            )
                                            else -> repo.sendCommand("config", "normal")
                                        }
                                        localFeedback.update {
                                            it.copy(reportNote = r.reply.ifBlank { if (r.ok) "Sensitivity updated." else r.error })
                                        }
                                    }
                                },
                                onRunCheckup = {
                                localFeedback.update { it.copy(checkupRunning = true, reportNote = null) }
                                repo.restartNow()
                                lifecycleScope.launch {
                                    kotlinx.coroutines.delay(1400)
                                    val s = repo.uiState.value.snapshot
                                    val note = when (s.linkMode) {
                                        LinkMode.HOME -> "Checked live on home Wi-Fi."
                                        LinkMode.INTERNET -> "Checked live over the internet."
                                        LinkMode.UNREACHABLE -> "Rowlet is still unreachable."
                                    }
                                    localFeedback.update { it.copy(checkupRunning = false, reportNote = note) }
                                }
                            },
                            onRepair = { id ->
                                when (id) {
                                    "net", "firebase" -> repo.restartNow()
                                    "rowlet" -> {
                                        if (mergedUi.snapshot.linkMode == LinkMode.UNREACHABLE) {
                                            repo.restartNow()
                                        } else {
                                            withBiometricIfNeeded(
                                                sensitive = true,
                                                title = "Restart Rowlet",
                                                subtitle = "Restart the Rowlet device in your room",
                                            ) {
                                                lifecycleScope.launch {
                                                    val r = repo.sendCommand("restart")
                                                    localFeedback.update { it.copy(reportNote = if (r.ok) "Restart requested." else r.error) }
                                                }
                                            }
                                        }
                                    }
                                    "mac" -> withBiometricIfNeeded(
                                        sensitive = true,
                                        title = "Restart Mac session",
                                        subtitle = "Restart Rowlet helper session on the Mac",
                                    ) {
                                        lifecycleScope.launch {
                                            val r = repo.sendCommand("tell", "Restart the session on the Mac")
                                            localFeedback.update { it.copy(reportNote = r.reply.ifBlank { if (r.ok) "Sent to Mac." else r.error }) }
                                        }
                                    }
                                    "line" -> lifecycleScope.launch {
                                        val r = repo.sendCommand("line")
                                        localFeedback.update { it.copy(reportNote = r.reply.ifBlank { if (r.ok) "New line opened." else r.error }) }
                                    }
                                    "restart" -> withBiometricIfNeeded(
                                        sensitive = true,
                                        title = "Restart Rowlet",
                                        subtitle = "Restart the Rowlet device in your room",
                                    ) {
                                        lifecycleScope.launch { repo.sendCommand("restart") }
                                    }
                                }
                            },
                            onSendReportToMac = {
                                lifecycleScope.launch {
                                    val r = repo.sendCommand("tell", "Check everything on the Mac and Rowlet")
                                    localFeedback.update { it.copy(reportNote = r.reply.ifBlank { if (r.ok) "Sent to Mac AI." else r.error }) }
                                }
                            },
                            onBack = { currentPage = Page.ROWLET },
                            )
                        }

                        Page.SETTINGS -> SettingsScreen(
                            ui = mergedUi,
                            direction = designDirection,
                            capabilities = capabilitiesState,
                            onCapabilityChange = { key, enabled ->
                                store.setCapability(key, enabled)
                                capabilitiesState = loadCapabilities(store)
                            },
                            locationHomeSaved = run { locationVersion; LocationBody.getHome(this@MainActivity) != null },
                            locationDistanceText = run {
                                locationVersion
                                LocationBody.distanceToHome(this@MainActivity)?.let { "${it.distanceKm} km (${it.zone})" }.orEmpty()
                            },
                            locationWishText = run {
                                locationVersion
                                LocationBody.activeWish(this@MainActivity)?.label.orEmpty()
                            },
                            locationStatusNote = locationStatusNote.ifBlank { LocationBody.lastReportText(this@MainActivity) },
                            onSetHomeHere = {
                                withLocationPermission {
                                    locationStatusNote = LocationBody.setHomeFromCurrentLocation(this@MainActivity)
                                    locationVersion++
                                }
                            },
                            onClearLocationWish = {
                                LocationBody.clearWish(this@MainActivity)
                                locationStatusNote = "Location wish cancelled (geofence removed)."
                                locationVersion++
                            },
                            liveVoiceStatusText = LiveVoiceAndWake.liveVoiceStatus(),
                            wakeWordStatusText = LiveVoiceAndWake.wakeWordStatus(this@MainActivity, capabilitiesState.backgroundLexa),
                            onDirectionChange = { designDirection = it },
                            onToggleTheme = { repo.setDarkTheme(it) },
                            onSaveLanHost = { repo.setLanHost(it) },
                            onOpenWidgets = { currentPage = Page.WIDGETS },
                            onPair = { bridgeHost, apiKey ->
                                localFeedback.update { it.copy(pairingBusy = true, pairingStatus = "Pairing…") }
                                lifecycleScope.launch {
                                    val r = repo.pairWithBridge(bridgeHost, apiKey)
                                    localFeedback.update {
                                        it.copy(
                                            pairingBusy = false,
                                            pairingStatus = if (r.ok) "Paired successfully" else r.error,
                                        )
                                    }
                                }
                            },
                            onBack = { currentPage = Page.ROWLET },
                        )

                        Page.WIDGETS -> WidgetsScreen(
                            snap = mergedUi.snapshot,
                            onBack = { currentPage = Page.SETTINGS },
                        )
                    }
                }
            }
        }
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        applyLaunchIntent(intent)
    }

    private fun applyLaunchIntent(intent: Intent?) {
        intent ?: return
        intent.getStringExtra("action")?.let { a ->
            when (a) {
                "talk" -> launchVoiceInput()
                "inside" -> currentPage = Page.INSIDE
                "ac_off" -> runAcAction("Turn off AC") { repo.sendCommand("ac", """{"on":false}""") }
                "all_off" -> runRowletAction { repo.sendCommand("tell", "Switch off everything") }
            }
        }
        intent.getStringExtra("direction")?.let { d ->
            designDirection = if (d.equals("b", true)) DesignDirection.TACTILE_GLASS else DesignDirection.OBSIDIAN_CONSOLE
        }
        intent.getStringExtra("page")?.let { p ->
            currentPage = when (p.lowercase()) {
                "remote" -> Page.REMOTE
                "talks" -> Page.TALKS
                "inside" -> Page.INSIDE
                "checkup" -> Page.CHECKUP
                "settings" -> Page.SETTINGS
                "widgets" -> Page.WIDGETS
                else -> Page.ROWLET
            }
        }
        if (intent.hasExtra("dark")) {
            repo.setDarkTheme(intent.getBooleanExtra("dark", true))
        }
        if (intent.hasExtra("lan_host")) {
            intent.getStringExtra("lan_host")?.let { repo.setLanHost(it) }
        }
        if (intent.hasExtra("pair_db") && intent.hasExtra("pair_key") && intent.hasExtra("pair_api_key")) {
            store.savePairing(
                deviceId = intent.getStringExtra("pair_device") ?: "main",
                hmacKey = intent.getStringExtra("pair_key") ?: "",
                databaseURL = intent.getStringExtra("pair_db") ?: "",
                apiKey = intent.getStringExtra("pair_api_key") ?: "",
            )
            intent.getStringExtra("pair_refresh")?.let { store.refreshToken = it }
            intent.getStringExtra("pair_uid")?.let { store.phoneUid = it }
        }
        if (intent.hasExtra("force_cloud")) {
            repo.setForceCloud(intent.getBooleanExtra("force_cloud", false))
        }
        val faceIdx = if (intent.hasExtra("face_idx")) intent.getIntExtra("face_idx", -1) else -1
        val exampleFace = if (faceIdx in 0..9) {
            try {
                assets.open("example_face.bin").use { ins ->
                    val all = ins.readBytes()
                    val off = faceIdx * 860
                    if (off + 860 <= all.size) all.copyOfRange(off, off + 860) else null
                }
            } catch (_: Exception) {
                null
            }
        } else null
        when (intent.getStringExtra("demo")) {
            "example" -> repo.enableDemoMode(sampleSnapshot().copy(faceSnapshot = exampleFace, faceSeq = if (exampleFace != null) faceIdx + 1 else 0))
            "waiting" -> {
                repo.enableDemoMode(sampleSnapshot())
                localFeedback.update { it.copy(ac = TileFeedback(status = TileStatus.WAITING)) }
            }
            "failed" -> {
                repo.enableDemoMode(sampleSnapshot())
                localFeedback.update {
                    it.copy(ac = TileFeedback(status = TileStatus.FAILED, error = "No reply", retryAction = {}))
                }
            }
            "offline" -> repo.enableDemoMode(
                sampleSnapshot().copy(
                    linkMode = LinkMode.UNREACHABLE,
                    unreachableSince = "23:41",
                    mood = "offline",
                    online = false,
                )
            )
            "heat" -> repo.enableDemoMode(
                sampleSnapshot().copy(
                    ac = AcState(known = true, on = true, temp = 28, mode = "heat", fan = "3"),
                    mood = "sweating",
                )
            )
            "listen" -> repo.enableDemoMode(sampleSnapshot().copy(mood = "listen", phase = 1, lastSaid = "Listening…"))
            "think" -> repo.enableDemoMode(sampleSnapshot().copy(mood = "think", phase = 2, lastSaid = "Checking weather…"))
            "asleep" -> repo.enableDemoMode(sampleSnapshot().copy(mood = "asleep", lastSaid = "Sleeping"))
            "dance" -> repo.enableDemoMode(sampleSnapshot().copy(mood = "dance", lastSaid = "Dancing to Midnight City"))
            "off" -> repo.exitDemoMode()
        }
    }

    private fun isFakeSource(snap: RowletSnapshot): Boolean = snap.sourceTag == "fake" || snap.isExample

    private fun runTileAction(
        updateFn: (LocalTileState, TileFeedback) -> LocalTileState,
        block: suspend () -> CommandResult,
    ) {
        val retry: () -> Unit = { runTileAction(updateFn, block) }
        localFeedback.update { updateFn(it, TileFeedback(status = TileStatus.WAITING)) }
        lifecycleScope.launch {
            val r = block()
            localFeedback.update {
                if (r.ok) {
                    updateFn(it, TileFeedback())
                } else {
                    updateFn(it, TileFeedback(status = TileStatus.FAILED, error = r.error.ifBlank { "Failed" }, retryAction = retry))
                }
            }
        }
    }

    private fun runAcAction(@Suppress("UNUSED_PARAMETER") label: String, block: suspend () -> CommandResult) =
        runTileAction({ s, f -> s.copy(ac = f) }, block)

    private fun runTheatreAction(block: suspend () -> CommandResult) =
        runTileAction({ s, f -> s.copy(theatre = f) }, block)

    private fun runMusicAction(block: suspend () -> CommandResult) =
        runTileAction({ s, f -> s.copy(music = f) }, block)

    private fun runRowletAction(block: suspend () -> CommandResult) =
        runTileAction({ s, f -> s.copy(rowlet = f) }, block)

    private fun runTimerAction(block: suspend () -> CommandResult) =
        runTileAction({ s, f -> s.copy(timer = f) }, block)

    private fun withBiometricIfNeeded(
        sensitive: Boolean,
        title: String,
        subtitle: String,
        action: () -> Unit,
    ) {
        if (!sensitive || !capabilitiesState.biometricForMacAndRestart) {
            action()
            return
        }
        BiometricGate.confirm(
            activity = this,
            title = title,
            subtitle = subtitle,
            onApproved = action,
            onDenied = { why ->
                localFeedback.update { it.copy(askError = "Cancelled: $why") }
            },
        )
    }

    private fun isMacOrRestartWish(text: String): Boolean {
        val l = text.lowercase()
        return listOf("restart", "reboot", "mac", "chrome", "browser", "terminal", "file", "app", "session", "use gemini", "use claude")
            .any { l.contains(it) }
    }

    private fun askRowlet(text: String) {
        val trimmed = text.trim()
        // Local Phase 4 camera shortcut ("What is this?")
        if (trimmed.lowercase().let { it == "what is this" || it == "what is this?" || it.startsWith("what is this") }) {
            launchCameraAsk()
            return
        }
        // Local Phase 4 privacy-preserving location wishes
        LocationBody.parseCommand(trimmed)?.let { locCmd ->
            withLocationPermission {
                val reply = when (locCmd) {
                    is ParsedLocationCommand.HowFar -> {
                        val d = LocationBody.distanceToHome(this@MainActivity)
                        if (d != null) "You are ${d.distanceKm} km from home (${d.zone})."
                        else if (LocationBody.getHome(this@MainActivity) == null) "Home is not set yet. Tap Set home here in Settings."
                        else "No location fix yet — try again in a moment."
                    }
                    is ParsedLocationCommand.SwitchAcWhenNear -> {
                        val r = (locCmd.km * 1000.0).toFloat()
                        LocationBody.armWish(
                            this@MainActivity,
                            LocationWish("ac_km", r, "AC on at ${locCmd.km} km from home", locCmd.km),
                        )
                    }
                    is ParsedLocationCommand.RemindAtHome -> {
                        LocationBody.armWish(
                            this@MainActivity,
                            LocationWish("remind_home", 250f, locCmd.message, 0.25),
                        )
                    }
                }
                locationStatusNote = reply
                locationVersion++
                localFeedback.update { it.copy(askBusy = false, askReply = reply, askError = null) }
                if (speakReplyOnPhone && reply.isNotBlank()) phoneSpeech.speak(reply)
            }
            return
        }
        withBiometricIfNeeded(
            sensitive = isMacOrRestartWish(text),
            title = "Confirm action for Rowlet",
            subtitle = text.take(80),
        ) {
            localFeedback.update { it.copy(askBusy = true, askError = null, askReply = "") }
            val askStartMs = android.os.SystemClock.elapsedRealtime()
            android.util.Log.i(HoldToTalkController.TAG, "cmd_sent len=${text.length}")
            lifecycleScope.launch {
                val useAloud = repo.uiState.value.speakAloud && repo.uiState.value.snapshot.linkMode == LinkMode.HOME
                val r = repo.sendCommand(if (useAloud) "say" else "tell", text)
                val replyMs = android.os.SystemClock.elapsedRealtime() - askStartMs
                android.util.Log.i(
                    HoldToTalkController.TAG,
                    "reply_ms=$replyMs ok=${r.ok} via=${r.via} len=${r.reply.length} speak_phone=$speakReplyOnPhone",
                )
                localFeedback.update {
                    if (r.ok) {
                        val replyText = r.reply.ifBlank { "Sent" }
                        it.copy(askBusy = false, askReply = replyText, askError = null)
                    } else {
                        it.copy(askBusy = false, askError = r.error.ifBlank { "Failed — try again" })
                    }
                }
                if (r.ok && speakReplyOnPhone && r.reply.isNotBlank()) {
                    phoneSpeech.speak(r.reply)
                }
            }
        }
    }

    override fun onDestroy() {
        PhoneBodyActions.stopRing()
        holdTalk.release()
        phoneSpeech.release()
        super.onDestroy()
    }

    private fun withLocationPermission(action: () -> Unit) {
        val fine = ContextCompat.checkSelfPermission(this, Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED
        val coarse = ContextCompat.checkSelfPermission(this, Manifest.permission.ACCESS_COARSE_LOCATION) == PackageManager.PERMISSION_GRANTED
        if (fine || coarse) {
            action()
        } else {
            pendingLocationAction = action
            locationPermissionLauncher.launch(
                arrayOf(Manifest.permission.ACCESS_FINE_LOCATION, Manifest.permission.ACCESS_COARSE_LOCATION)
            )
        }
    }

    private fun launchCameraAsk() {
        val granted = ContextCompat.checkSelfPermission(this, Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED
        if (granted) {
            cameraLauncher.launch(null)
        } else {
            cameraPermissionLauncher.launch(Manifest.permission.CAMERA)
        }
    }

    private fun launchVoiceInput() {
        try {
            val i = Intent(RecognizerIntent.ACTION_RECOGNIZE_SPEECH).apply {
                putExtra(RecognizerIntent.EXTRA_LANGUAGE_MODEL, RecognizerIntent.LANGUAGE_MODEL_FREE_FORM)
                putExtra(RecognizerIntent.EXTRA_PROMPT, "Ask Rowlet")
            }
            speechLauncher.launch(i)
        } catch (_: Exception) {
            localFeedback.update { it.copy(askError = "Voice input not available") }
        }
    }
}

private fun loadCapabilities(store: SecureStore): PhoneCapabilities = PhoneCapabilities(
    mic = store.getCapability("mic", true),
    speaker = store.getCapability("speaker", true),
    location = store.getCapability("location", false),
    battery = store.getCapability("battery", true),
    torch = store.getCapability("torch", true),
    vibrate = store.getCapability("vibrate", true),
    ring = store.getCapability("ring", true),
    sensors = store.getCapability("sensors", false),
    camera = store.getCapability("camera", false),
    notifications = store.getCapability("notifications", true),
    backgroundLexa = store.getCapability("background_lexa", false),
    biometricForMacAndRestart = store.getCapability("biometric_lock", false),
)

private fun buildCheckupItems(snap: RowletSnapshot, paired: Boolean, running: Boolean): List<CheckupItem> {
    val reachable = snap.linkMode != LinkMode.UNREACHABLE
    val s = { fallback: CheckStatus -> if (running) CheckStatus.CHECKING else fallback }
    return listOf(
        CheckupItem("net", "Phone connection", s(if (reachable) CheckStatus.OK else CheckStatus.FAIL), if (reachable) "Connected via ${if (snap.linkMode == LinkMode.HOME) "home Wi-Fi" else "internet"}." else "Cannot reach Rowlet right now.", if (!reachable) "Reconnect" else null),
        CheckupItem("firebase", "Meeting point (Firebase)", s(if (paired) CheckStatus.OK else CheckStatus.WARN), if (paired) "This phone is paired for internet control." else "Not paired yet — pair once at home.", null),
        CheckupItem("rowlet", "Rowlet device", s(if (snap.online) CheckStatus.OK else CheckStatus.FAIL), if (snap.online) "Online, uptime ${(snap.uptimeSec ?: 0) / 60} min, ${(snap.ramFreeBytes ?: 0) / 1024} kB free RAM." else "Rowlet is unreachable.", if (snap.online) "Restart Rowlet" else "Reconnect"),
        CheckupItem("face", "Live face snapshot", s(if (snap.faceSnapshot != null) CheckStatus.OK else if (snap.online) CheckStatus.WARN else CheckStatus.UNKNOWN), if (snap.faceSnapshot != null) "Receiving live 860 B snapshots from Rowlet." else if (snap.online) "Waiting for /face snapshot." else "Not known."),
        CheckupItem("mics", "Microphones", s(if (snap.muted == true) CheckStatus.WARN else if (snap.online) CheckStatus.OK else CheckStatus.UNKNOWN), when { snap.muted == true -> "Muted right now."; snap.online -> "Listening (room noise ${snap.noiseDb?.let { "%.0f dB".format(it) } ?: "?"})."; else -> "Not known." }),
        CheckupItem("ir", "Infrared remotes", s(if ((snap.buttonsCount ?: 0) > 0) CheckStatus.OK else CheckStatus.UNKNOWN), if ((snap.buttonsCount ?: 0) > 0) "${snap.buttonsCount} buttons learned." else "Not reported yet."),
        CheckupItem("display", "Display", s(if ((snap.frames ?: 0) > 0) CheckStatus.OK else CheckStatus.UNKNOWN), if ((snap.frames ?: 0) > 0) "Running smoothly (${snap.frameMs ?: "?"} ms/frame)." else "Not reported yet."),
        CheckupItem("line", "Line to Gemini", s(if (snap.lineOpen) CheckStatus.OK else CheckStatus.WARN), if (snap.lineOpen) "Open and ready (${snap.model.ifBlank { "Gemini" }})." else "Will open on the next wish.", "Open new line"),
        CheckupItem("mac", "Mac helper", s(if (snap.music.known) CheckStatus.OK else CheckStatus.UNKNOWN), if (snap.music.known) "Online and reporting music and Gemini usage." else "Not reporting yet.", "Restart session"),
    )
}

private data class LocalTileState(
    val askReply: String = "",
    val askBusy: Boolean = false,
    val askError: String? = null,
    val ac: TileFeedback = TileFeedback(),
    val theatre: TileFeedback = TileFeedback(),
    val music: TileFeedback = TileFeedback(),
    val rowlet: TileFeedback = TileFeedback(),
    val timer: TileFeedback = TileFeedback(),
    val pairingBusy: Boolean = false,
    val pairingStatus: String? = null,
    val reportNote: String? = null,
    val checkupRunning: Boolean = false,
)
