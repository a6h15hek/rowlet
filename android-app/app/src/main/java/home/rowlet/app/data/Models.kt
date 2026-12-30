package home.rowlet.app.data

enum class LinkMode {
    HOME,
    INTERNET,
    UNREACHABLE,
}

enum class TileStatus {
    ON,
    OFF,
    WAITING,
    FAILED,
    UNREACHABLE,
}

data class AcState(
    val known: Boolean = false,
    val on: Boolean = false,
    val temp: Int = 24,          // 16..30
    val mode: String = "cool",   // cool, dry, fan, auto, heat
    val fan: String = "auto",    // auto, 1..5
    val sure: String = "",       // "sure", "probably", "unsure", "unknown", ""
)

data class TheatreState(
    val known: Boolean = false,
    val on: Boolean = false,
    val volume: Int = 0,
    val steps: Int = 30,
    val muted: Boolean = false,
    val source: String = "",
    val viaMac: Boolean = false,
    val sure: String = "",       // "sure", "probably", "unsure", "unknown", ""
)

data class MusicState(
    val known: Boolean = false,
    val playing: Boolean = false,
    val title: String = "",
    val volume: Int = 0,
)

data class TimerItem(
    val id: Int,
    val label: String,
    val remainingSec: Int,
    val name: String = "",
    val kind: String = "",
    val device: String = "",
    val goal: String = "",
    val endSec: Long = 0L,
    val words: String = "",
    val why: String = "",
    val ringing: Boolean = false,
) {
    val isAlarm: Boolean
        get() = device.isBlank() && goal.isBlank()
    val displayName: String
        get() = name.ifBlank { label }.ifBlank { if (isAlarm) "Alarm" else "Timer" }
    val actionSummary: String
        get() = when {
            ringing -> "Ringing now"
            words.isNotBlank() -> words
            device.isNotBlank() && goal.isNotBlank() -> "$device $goal"
            device.isNotBlank() -> device
            isAlarm -> "Alarm (rings until stopped)"
            else -> "Timer"
        }
}

data class NoteItem(
    val id: String,
    val atSec: Long,
    val kind: String,
    val text: String,
    val ms: Int? = null,
)

data class RowletConfigState(
    val version: Int = 0,
    val normal: Boolean = true,
    val trial: Boolean = false,
    val badTalks: Int = 0,
    val rolledBack: Int = 0,
    val ear1: Double? = null,
    val ear2: Double? = null,
    val weak: Double? = null,
    val weakPerHour: Int? = null,
    val weakGapS: Int? = null,
    val lastError: String = "",
)

data class RowletUpdateState(
    val running: Int = 0,
    val available: Boolean = false,
    val version: Int = 0,
    val note: String = "",
    val sizeBytes: Long = 0L,
    val state: String = "idle", // idle, available, downloading, verifying, installing, ready, error
    val progress: Int = 0,
    val piecesDone: Int = 0,
    val piecesTotal: Int = 0,
    val rollbackPending: Boolean = false,
    val blocked: Int = 0,
    val lastError: String = "",
)

data class TalkItem(
    val atSec: Long,
    val heard: String,
    val did: String,
    val said: String,
)

data class AnswerModelStatus(
    val id: String,
    val tag: String,
    val free: Boolean = true,
    val untilSec: Long = 0L,
    val today: Int = 0,
)

data class AnswersState(
    val known: Boolean = false,
    val choice: String = "auto",
    val now: String = "",
    val models: List<AnswerModelStatus> = emptyList(),
)

data class MacState(
    val known: Boolean = false,
    val online: Boolean = false,
    val busy: Boolean = false,
    val worker: String = "",   // "gemini" | "claude" | ""
    val step: String = "",
)

data class GeminiBucket(
    val percent: Int,
    val resetTime: String,
    val description: String = "",
)

data class GeminiLimit(
    val updatedAtSec: Long = 0L,
    val fiveHour: GeminiBucket? = null,
    val weekly: GeminiBucket? = null,
)

data class PhoneCapabilities(
    val mic: Boolean = true,
    val speaker: Boolean = true,
    val location: Boolean = false,
    val battery: Boolean = true,
    val torch: Boolean = true,
    val vibrate: Boolean = true,
    val ring: Boolean = true,
    val sensors: Boolean = false,
    val camera: Boolean = false,
    val notifications: Boolean = true,
    val backgroundLexa: Boolean = false,
    val biometricForMacAndRestart: Boolean = false,
)

data class CheckupItem(
    val id: String,
    val label: String,
    val status: CheckStatus,
    val verdict: String,
    val repairLabel: String? = null,
)

enum class CheckStatus { OK, WARN, FAIL, UNKNOWN, CHECKING }

data class RowletSnapshot(
    val linkMode: LinkMode = LinkMode.UNREACHABLE,
    val unreachableSince: String = "",
    val online: Boolean = false,
    val rssi: Int = 0,
    val phase: Int = 0,
    val mood: String = "offline",
    val model: String = "",
    val lineOpen: Boolean = false,
    val volume: Int = -1,
    val muted: Boolean? = null,
    val silent: Boolean? = null,
    val lastHeard: String = "",
    val lastSaid: String = "",
    val lastActionMs: Int? = null,
    val lastFirstSoundMs: Int? = null,
    val ramFreeBytes: Int? = null,
    val ramLowBytes: Int? = null,
    val uptimeSec: Int? = null,
    val lostAudio: Int? = null,
    val lateAudio: Int? = null,
    val noiseDb: Double? = null,
    val levelDb: Double? = null,
    val frames: Int? = null,
    val frameMs: Int? = null,
    val buttonsCount: Int? = null,
    val startReason: String? = null,
    val ac: AcState = AcState(known = false),
    val theatre: TheatreState = TheatreState(known = false),
    val music: MusicState = MusicState(known = false),
    val mac: MacState = MacState(known = false),
    val answers: AnswersState = AnswersState(known = false),
    val timersKnown: Boolean = false,
    val timers: List<TimerItem> = emptyList(),
    val talksKnown: Boolean = false,
    val talks: List<TalkItem> = emptyList(),
    val notesKnown: Boolean = false,
    val notes: List<NoteItem> = emptyList(),
    val notesQueued: Int = 0,
    val config: RowletConfigState? = null,
    val update: RowletUpdateState? = null,
    val geminiLimit: GeminiLimit? = null,
    val faceSnapshot: ByteArray? = null,
    val faceSeq: Int = 0,
    val ringPhoneAt: Long = 0L,
    val isExample: Boolean = false,
    val sourceTag: String = "",
)

data class TileFeedback(
    val status: TileStatus? = null,
    val error: String? = null,
    val retryAction: (() -> Unit)? = null,
)

data class AppUiState(
    val snapshot: RowletSnapshot = RowletSnapshot(),
    val speakAloud: Boolean = false,
    val askReply: String = "",
    val askBusy: Boolean = false,
    val askError: String? = null,
    val acFeedback: TileFeedback = TileFeedback(),
    val theatreFeedback: TileFeedback = TileFeedback(),
    val musicFeedback: TileFeedback = TileFeedback(),
    val rowletFeedback: TileFeedback = TileFeedback(),
    val timerFeedback: TileFeedback = TileFeedback(),
    val paired: Boolean = false,
    val pairingStatus: String? = null,
    val pairingBusy: Boolean = false,
    val lanHost: String = "rowlet.local:8080",
    val isDark: Boolean = true,
)

fun sampleSnapshot(): RowletSnapshot {
    val now = System.currentTimeMillis() / 1000L
    return RowletSnapshot(
        linkMode = LinkMode.HOME,
        online = true,
        rssi = -42,
        phase = 0,
        mood = "idle",
        model = "3.8-LIVE",
        lineOpen = true,
        volume = 70,
        muted = false,
        silent = false,
        lastHeard = "Set the AC to 24 degrees",
        lastSaid = "Done, the AC is set to 24 degrees on cool.",
        ac = AcState(known = true, on = true, temp = 24, mode = "cool", fan = "auto"),
        theatre = TheatreState(known = true, on = true, volume = 18, steps = 30, muted = false, source = "TV", viaMac = true),
        music = MusicState(known = true, playing = true, title = "Midnight City — M83", volume = 55),
        mac = MacState(known = true, online = true, busy = false, worker = "gemini", step = "Idle, ready for tasks"),
        answers = AnswersState(
            known = true,
            choice = "auto",
            now = "gemini-4-live",
            models = listOf(
                AnswerModelStatus("gemini-4-live", "4-LIVE", free = true, untilSec = 0L, today = 37),
                AnswerModelStatus("gemini-3.8-live", "3.8-LIVE", free = false, untilSec = now + 1320L, today = 19),
                AnswerModelStatus("gemini-3.1-flash-live-preview", "3.1-LIVE", free = true, untilSec = 0L, today = 4),
            ),
        ),
        timersKnown = true,
        timers = listOf(TimerItem(1, "Tea", 245)),
        talksKnown = true,
        talks = listOf(
            TalkItem(now - 420, "How warm is it outside?", "weather", "It is 27 degrees and clear."),
            TalkItem(now - 180, "Play something calm", "mac: music", "Playing Midnight City on your Mac."),
            TalkItem(now - 60, "Set the AC to 24 degrees", "ac: cool 24", "Done, the AC is set to 24 degrees on cool."),
        ),
        lastActionMs = 420,
        lastFirstSoundMs = 950,
        ramFreeBytes = 110487,
        ramLowBytes = 39988,
        uptimeSec = 3840,
        lostAudio = 0,
        lateAudio = 0,
        noiseDb = 46.2,
        levelDb = 48.5,
        frames = 96000,
        frameMs = 14,
        buttonsCount = 17,
        startReason = "program",
        geminiLimit = GeminiLimit(
            updatedAtSec = now - 90,
            fiveHour = GeminiBucket(91, "2026-12-29T23:23:36Z", "4h 49m"),
            weekly = GeminiBucket(95, "2027-01-05T12:46:58Z", "6d 18h"),
        ),
        isExample = true,
        sourceTag = "example",
    )
}
