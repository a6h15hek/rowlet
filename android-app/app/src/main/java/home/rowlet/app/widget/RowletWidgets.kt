package home.rowlet.app.widget

import android.app.PendingIntent
import android.appwidget.AppWidgetManager
import android.appwidget.AppWidgetProvider
import android.content.BroadcastReceiver
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.RectF
import android.os.Build
import android.os.SystemClock
import android.util.Log
import android.util.SizeF
import android.view.View
import android.widget.RemoteViews
import androidx.core.content.ContextCompat
import home.rowlet.app.MainActivity
import home.rowlet.app.R
import home.rowlet.app.data.AcState
import home.rowlet.app.data.AnswerModelStatus
import home.rowlet.app.data.AnswersState
import home.rowlet.app.data.MacState
import home.rowlet.app.data.MusicState
import home.rowlet.app.data.RowletSnapshot
import home.rowlet.app.data.TheatreState
import home.rowlet.app.data.TimerItem
import home.rowlet.app.ui.face.RowletFaceNative
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import java.util.TimeZone

private const val ACTION_CMD = "home.rowlet.app.WIDGET_CMD"
private const val ACTION_REFRESH = "home.rowlet.app.WIDGET_REFRESH"

private val AC_MODES = listOf("cool", "dry", "fan", "auto")
private val AC_FANS = listOf("auto", "1", "2", "3", "4", "5")
private val THEATRE_SOURCES = listOf("TV", "MUSIC", "MOVIE", "INPUT")

private fun col(ctx: Context, resId: Int): Int = ContextCompat.getColor(ctx, resId)

private fun formatClockFromIso(isoUtc: String): String {
    if (isoUtc.length >= 16) {
        return try {
            val fmt = SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ss'Z'", Locale.US).apply {
                timeZone = TimeZone.getTimeZone("UTC")
            }
            val d = fmt.parse(isoUtc) ?: return ""
            val diffHrs = (d.time - System.currentTimeMillis()) / 3_600_000L
            if (diffHrs in 0..24) {
                SimpleDateFormat("HH:mm", Locale.getDefault()).format(d)
            } else {
                SimpleDateFormat("d MMM", Locale.getDefault()).format(d)
            }
        } catch (_: Throwable) {
            ""
        }
    }
    return ""
}

private fun formatEpochClock(epochSec: Long): String {
    if (epochSec <= 0L) return ""
    return SimpleDateFormat("HH:mm", Locale.getDefault()).format(Date(epochSec * 1000L))
}

private fun formatAge(atMs: Long): String {
    if (atMs <= 0L) return ""
    val diffMin = ((System.currentTimeMillis() - atMs).coerceAtLeast(0L)) / 60_000L
    return when {
        diffMin < 1 -> "now"
        diffMin < 60 -> "${diffMin}m ago"
        else -> SimpleDateFormat("HH:mm", Locale.getDefault()).format(Date(atMs))
    }
}

private fun shortOfflineText(res: WidgetFetchResult): String? = when {
    res.needsPairing -> "Open app once to connect"
    res.isStale -> {
        val age = formatAge(res.fetchedAtMs)
        if (age.isNotBlank()) "Not reachable · $age" else "Not reachable"
    }
    else -> null
}

private fun bindOfflineLine(v: RemoteViews, id: Int, res: WidgetFetchResult, overrideMsg: String? = null) {
    val msg = overrideMsg ?: shortOfflineText(res)
    if (msg != null) {
        v.setViewVisibility(id, View.VISIBLE)
        v.setTextViewText(id, msg)
    } else {
        v.setViewVisibility(id, View.GONE)
    }
}

private fun sureSuffix(sure: String): String {
    val s = sure.trim().lowercase(Locale.US)
    return if (s.isNotEmpty() && s != "sure") " ?" else ""
}

private fun formatAcTemp(ac: AcState?): String {
    if (ac?.known != true) return "—"
    return "${ac.temp}°${sureSuffix(ac.sure)}"
}

private fun formatTheatreVol(th: TheatreState?): String {
    if (th?.known != true) return "—"
    if (th.muted) return "Muted"
    return when {
        th.viaMac && th.volume > 0 -> "${th.volume}%${sureSuffix(th.sure)}"
        th.on -> "On${sureSuffix(th.sure)}"
        else -> "Off"
    }
}

private fun cleanSongTitle(title: String): String =
    title.split("|").firstOrNull()?.trim().orEmpty().ifBlank { "Nothing playing" }

private fun renderFaceBitmap(
    ctx: Context,
    snapshot: ByteArray?,
    mood: String,
    phase: Int = 0,
    isOffline: Boolean = false,
    forceWhite: Boolean = false,
    widthPx: Int = 640,
    heightPx: Int = 320,
): Bitmap {
    val eyeColor = when {
        forceWhite -> Color.WHITE
        isOffline -> col(ctx, R.color.w_eye_offline)
        else -> col(ctx, R.color.w_eye_color)
    }
    val alpha = if (isOffline && !forceWhite) 0.58f else 1f
    val effectiveMood = when {
        isOffline -> "offline"
        phase == 1 -> "listen"
        phase == 2 -> "think"
        phase == 3 -> "speak"
        phase == 4 -> "send"
        else -> mood.ifBlank { "idle" }
    }
    return try {
        val full = RowletFaceNative.renderStillBitmap(
            snapshot = if (isOffline) null else snapshot,
            mood = effectiveMood,
            colorArgb = eyeColor,
            opacity = alpha,
        )
        val scaled = Bitmap.createScaledBitmap(full, widthPx, heightPx, true)
        if (scaled !== full) full.recycle()
        scaled
    } catch (t: Throwable) {
        Log.w("RowletWidgets", "Native face render failed; using fallback", t)
        val bmp = Bitmap.createBitmap(widthPx, heightPx, Bitmap.Config.ARGB_8888)
        val c = Canvas(bmp)
        val p = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            color = eyeColor
            this.alpha = (alpha * 255).toInt()
        }
        val ew = widthPx * 0.24f
        val eh = if (isOffline) heightPx * 0.26f else heightPx * 0.58f
        val top = (heightPx - eh) / 2f
        val rad = ew * 0.42f
        c.drawRoundRect(RectF(widthPx * 0.17f, top, widthPx * 0.17f + ew, top + eh), rad, rad, p)
        c.drawRoundRect(RectF(widthPx * 0.83f - ew, top, widthPx * 0.83f, top + eh), rad, rad, p)
        bmp
    }
}

private fun openAppIntent(ctx: Context, reqCode: Int, page: String? = null, extraAction: String? = null): PendingIntent {
    val i = Intent(ctx, MainActivity::class.java).apply {
        flags = Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_CLEAR_TOP
        if (page != null) putExtra("page", page)
        if (extraAction != null) putExtra("action", extraAction)
    }
    return PendingIntent.getActivity(ctx, reqCode, i, PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE)
}

private fun cmdPendingIntent(ctx: Context, cls: Class<*>, reqCode: Int, cmd: String, arg: String): PendingIntent {
    val i = Intent(ctx, cls).apply {
        action = ACTION_CMD
        putExtra("cmd", cmd)
        putExtra("arg", arg)
    }
    return PendingIntent.getBroadcast(ctx, reqCode, i, PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE)
}

private fun refreshPendingIntent(ctx: Context, cls: Class<*>, reqCode: Int): PendingIntent {
    val i = Intent(ctx, cls).apply { action = ACTION_REFRESH }
    return PendingIntent.getBroadcast(ctx, reqCode, i, PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE)
}

private fun responsive(fallback: RemoteViews, vararg entries: Pair<SizeF, RemoteViews>): RemoteViews {
    return if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
        RemoteViews(mapOf(*entries))
    } else {
        fallback
    }
}

private fun styleChip(ctx: Context, v: RemoteViews, id: Int, active: Boolean, activeBg: Int = R.drawable.widget_chip_active) {
    v.setInt(id, "setBackgroundResource", if (active) activeBg else R.drawable.widget_chip_idle)
    v.setTextColor(id, col(ctx, if (active) R.color.w_text_on_accent else R.color.w_text_primary))
}

private fun styleIconBtn(ctx: Context, v: RemoteViews, id: Int, active: Boolean, activeBg: Int) {
    v.setInt(id, "setBackgroundResource", if (active) activeBg else R.drawable.widget_btn_bg)
    v.setInt(id, "setColorFilter", col(ctx, if (active) R.color.w_text_on_accent else R.color.w_text_primary))
}

private fun styleTextBtn(ctx: Context, v: RemoteViews, id: Int, active: Boolean, activeBg: Int) {
    v.setInt(id, "setBackgroundResource", if (active) activeBg else R.drawable.widget_btn_bg)
    v.setTextColor(id, col(ctx, if (active) R.color.w_text_on_accent else R.color.w_text_primary))
}

private fun bindChrono(v: RemoteViews, id: Int, remainingSec: Int) {
    val base = SystemClock.elapsedRealtime() + (remainingSec.coerceAtLeast(0) * 1000L)
    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.N) {
        v.setChronometerCountDown(id, true)
    }
    v.setChronometer(id, base, "%s", true)
}

private fun applyOptimistic(snap: RowletSnapshot, cmd: String, arg: String): RowletSnapshot {
    return when (cmd) {
        "ac_toggle" -> {
            val nextOn = !snap.ac.on
            snap.copy(ac = snap.ac.copy(known = true, on = nextOn, sure = "sure"))
        }
        "ac_step" -> {
            val d = arg.toIntOrNull() ?: 0
            val nextTemp = (snap.ac.temp + d).coerceIn(16, 30)
            snap.copy(ac = snap.ac.copy(known = true, on = true, temp = nextTemp, sure = "sure"))
        }
        "ac_mode" -> snap.copy(ac = snap.ac.copy(known = true, on = true, mode = arg, sure = "sure"))
        "ac_mode_cycle" -> {
            val idx = AC_MODES.indexOf(snap.ac.mode.lowercase(Locale.US)).coerceAtLeast(0)
            val next = AC_MODES[(idx + 1) % AC_MODES.size]
            snap.copy(ac = snap.ac.copy(known = true, on = true, mode = next, sure = "sure"))
        }
        "ac_fan" -> snap.copy(ac = snap.ac.copy(known = true, on = true, fan = arg, sure = "sure"))
        "ac_fan_cycle" -> {
            val idx = AC_FANS.indexOf(snap.ac.fan.lowercase(Locale.US)).coerceAtLeast(0)
            val next = AC_FANS[(idx + 1) % AC_FANS.size]
            snap.copy(ac = snap.ac.copy(known = true, on = true, fan = next, sure = "sure"))
        }
        "th_toggle" -> snap.copy(theatre = snap.theatre.copy(known = true, on = !snap.theatre.on, sure = "sure"))
        "th_mute" -> snap.copy(theatre = snap.theatre.copy(known = true, muted = !snap.theatre.muted, sure = "sure"))
        "th_vol" -> {
            val d = arg.toIntOrNull() ?: 0
            val nextVol = (snap.theatre.volume + d).coerceIn(0, snap.theatre.steps.coerceAtLeast(100))
            snap.copy(theatre = snap.theatre.copy(known = true, on = true, muted = false, volume = nextVol, sure = "sure"))
        }
        "th_src" -> snap.copy(theatre = snap.theatre.copy(known = true, on = true, source = arg.uppercase(Locale.US), sure = "sure"))
        "th_src_cycle" -> {
            val cur = snap.theatre.source.uppercase(Locale.US)
            val idx = THEATRE_SOURCES.indexOf(cur).coerceAtLeast(0)
            snap.copy(theatre = snap.theatre.copy(known = true, on = true, source = THEATRE_SOURCES[(idx + 1) % THEATRE_SOURCES.size], sure = "sure"))
        }
        "music_toggle" -> snap.copy(music = snap.music.copy(known = true, playing = !snap.music.playing))
        "music_vol" -> {
            val d = arg.toIntOrNull() ?: 0
            snap.copy(music = snap.music.copy(known = true, volume = (snap.music.volume + d).coerceIn(0, 100)))
        }
        "model" -> snap.copy(answers = snap.answers.copy(known = true, choice = arg))
        "mac_worker" -> snap.copy(mac = snap.mac.copy(known = true, worker = arg.lowercase(Locale.US)))
        "timer_add10" -> {
            val newT = TimerItem(-((System.currentTimeMillis() % 10000).toInt() + 1), "Timer", 600)
            snap.copy(timersKnown = true, timers = (snap.timers + newT).sortedBy { it.remainingSec })
        }
        "timer_ac30" -> {
            val newT = TimerItem(-((System.currentTimeMillis() % 10000).toInt() + 2), "AC off", 1800)
            snap.copy(timersKnown = true, timers = (snap.timers + newT).sortedBy { it.remainingSec })
        }
        "timer_plus5" -> {
            val id = arg.substringBefore('|').toIntOrNull() ?: return snap
            val updated = snap.timers.map { if (it.id == id) it.copy(remainingSec = it.remainingSec + 300) else it }
            snap.copy(timersKnown = true, timers = updated.sortedBy { it.remainingSec })
        }
        "timer_cancel" -> {
            val id = arg.toIntOrNull() ?: return snap
            snap.copy(timersKnown = true, timers = snap.timers.filterNot { it.id == id })
        }
        else -> snap
    }
}

private fun translateToWire(snap: RowletSnapshot, cmd: String, arg: String): Pair<String, String> {
    return when (cmd) {
        "ac_toggle" -> "ac" to """{"on":${!snap.ac.on}}"""
        "ac_step" -> {
            val d = arg.toIntOrNull() ?: 0
            val next = ((if (snap.ac.known) snap.ac.temp else 24) + d).coerceIn(16, 30)
            "ac" to """{"on":true,"temp":$next}"""
        }
        "ac_mode" -> "ac" to """{"on":true,"mode":"$arg"}"""
        "ac_mode_cycle" -> {
            val idx = AC_MODES.indexOf(snap.ac.mode.lowercase(Locale.US)).coerceAtLeast(0)
            val next = AC_MODES[(idx + 1) % AC_MODES.size]
            "ac" to """{"on":true,"mode":"$next"}"""
        }
        "ac_fan" -> "ac" to """{"on":true,"fan":"$arg"}"""
        "ac_fan_cycle" -> {
            val idx = AC_FANS.indexOf(snap.ac.fan.lowercase(Locale.US)).coerceAtLeast(0)
            val next = AC_FANS[(idx + 1) % AC_FANS.size]
            "ac" to """{"on":true,"fan":"$next"}"""
        }
        "th_toggle" -> "send" to "THEATRE|power|1"
        "th_mute" -> "send" to "THEATRE|mute|1"
        "th_vol" -> {
            val d = arg.toIntOrNull() ?: 0
            "send" to if (d >= 0) "THEATRE|volume up|1" else "THEATRE|volume down|1"
        }
        "th_src" -> {
            val btn = when (arg.uppercase(Locale.US)) {
                "MUSIC" -> "music"
                "MOVIE" -> "movie"
                else -> "input"
            }
            "send" to "THEATRE|$btn|1"
        }
        "th_src_cycle" -> "send" to "THEATRE|input|1"
        "music_toggle" -> "mac" to if (snap.music.playing) "pause" else "play the music"
        "music_prev" -> "mac" to "previous song"
        "music_next" -> "mac" to "next song"
        "music_vol" -> {
            val d = arg.toIntOrNull() ?: 0
            val next = ((if (snap.music.known) snap.music.volume else 50) + d).coerceIn(0, 100)
            "mac" to "volume $next"
        }
        "model" -> "model" to arg
        "mac_worker" -> "mac" to "use ${arg.replaceFirstChar { it.uppercase() }}"
        "timer_add10" -> "timer" to "add|600|Timer"
        "timer_ac30" -> "timer" to "add|1800||AC|off"
        "timer_cancel" -> "timer" to "cancel|$arg"
        else -> cmd to arg
    }
}

private fun executeWidgetCommand(
    context: Context,
    cls: Class<*>,
    cmd: String,
    arg: String,
    builder: (Context, WidgetFetchResult, String?) -> RemoteViews,
) {
    val mgr = AppWidgetManager.getInstance(context)
    val ids = mgr.getAppWidgetIds(ComponentName(context, cls))
    if (ids.isEmpty()) return

    val cached = WidgetNetwork.loadCachedState(context)
    val baseSnap = cached?.first ?: RowletSnapshot()
    val optSnap = applyOptimistic(baseSnap, cmd, arg)

    // 1. Instant optimistic UI update!
    val optRes = WidgetFetchResult(optSnap, cached?.second ?: System.currentTimeMillis(), false, false, "")
    val optViews = builder(context, optRes, null)
    ids.forEach { mgr.updateAppWidget(it, optViews) }

    // 2. Network command + authoritative refresh
    val cmdRes = if (cmd == "timer_plus5") {
        val parts = arg.split('|')
        val id = parts.getOrNull(0) ?: ""
        val rem = parts.getOrNull(1)?.toIntOrNull() ?: 60
        val label = parts.getOrNull(2)?.ifBlank { "Timer" } ?: "Timer"
        WidgetNetwork.sendOneShotDetailed(context, "timer", "cancel|$id")
        WidgetNetwork.sendOneShotDetailed(context, "timer", "add|${rem + 300}|$label")
    } else {
        val (wireCmd, wireArg) = translateToWire(baseSnap, cmd, arg)
        WidgetNetwork.sendOneShotDetailed(context, wireCmd, wireArg)
    }

    val fresh = WidgetNetwork.fetchResult(context)
    val finalViews = builder(context, fresh, if (cmdRes.ok) null else cmdRes.message)
    ids.forEach { mgr.updateAppWidget(it, finalViews) }
    if (cmdRes.ok) {
        WidgetNetwork.refreshAllWidgets(context)
    }
}

private fun refreshWidgetProvider(
    context: Context,
    manager: AppWidgetManager,
    ids: IntArray,
    builder: (Context, WidgetFetchResult, String?) -> RemoteViews,
) {
    try {
        val res = WidgetNetwork.fetchResult(context)
        val v = builder(context, res, null)
        ids.forEach { manager.updateAppWidget(it, v) }
    } catch (t: Throwable) {
        Log.w("RowletWidgets", "Widget update failed", t)
        val cached = WidgetNetwork.loadCachedState(context)
        val fallback = builder(
            context,
            WidgetFetchResult(cached?.first, cached?.second ?: 0L, true, false, "Not reachable"),
            null,
        )
        ids.forEach { manager.updateAppWidget(it, fallback) }
    }
}

// ============================================================================================
// 1. ROWLET (= Page 1) — Face >= 40% height, answer, big round mic, models, Mac worker, limits
// ============================================================================================
private fun buildRowletFaceViews(ctx: Context, res: WidgetFetchResult, overrideErr: String? = null): RemoteViews {
    val snap = res.snap
    val isOffline = snap == null || res.isStale
    val bmp = renderFaceBitmap(
        ctx = ctx,
        snapshot = snap?.faceSnapshot,
        mood = snap?.mood ?: "offline",
        phase = snap?.phase ?: 0,
        isOffline = isOffline,
        widthPx = 400,
        heightPx = 200,
    )

    fun bindCommon(v: RemoteViews, layoutTag: Int) {
        v.setImageViewBitmap(R.id.w_face_img, bmp)
        bindOfflineLine(v, R.id.w_offline_line, res, overrideErr)
        if (layoutTag == 0) {
            // 2x2: face only, tap talks
            v.setOnClickPendingIntent(R.id.w_face_root, openAppIntent(ctx, 100, page = "rowlet", extraAction = "talk"))
            v.setOnClickPendingIntent(R.id.w_face_img, openAppIntent(ctx, 101, page = "rowlet", extraAction = "talk"))
            return
        }
        val status = when {
            snap == null -> res.statusNote
            snap.lastSaid.isNotBlank() -> snap.lastSaid
            else -> "Ready"
        }
        v.setTextViewText(R.id.w_face_status, status)
        v.setOnClickPendingIntent(R.id.w_face_box, openAppIntent(ctx, 102, page = "rowlet"))
        v.setOnClickPendingIntent(R.id.w_face_img, openAppIntent(ctx, 103, page = "rowlet"))
        v.setOnClickPendingIntent(R.id.w_face_status, refreshPendingIntent(ctx, RowletFaceWidget::class.java, 104))
        v.setOnClickPendingIntent(R.id.w_face_mic, openAppIntent(ctx, 105, page = "rowlet", extraAction = "talk"))

        // Answers with: Auto, 4, 3.8, 3.1
        val choice = snap?.answers?.choice?.lowercase(Locale.US) ?: "auto"
        val modelBtns = listOf(
            R.id.w_model_auto to "auto",
            R.id.w_model_4 to "gemini-4-live",
            R.id.w_model_38 to "gemini-3.8-live",
            R.id.w_model_31 to "gemini-3.1-flash-live-preview",
        )
        modelBtns.forEachIndexed { idx, (btnId, modelId) ->
            val active = when (modelId) {
                "auto" -> choice == "auto" || choice.isBlank()
                "gemini-4-live" -> choice.contains("4")
                "gemini-3.8-live" -> choice.contains("3.8")
                else -> choice.contains("3.1")
            }
            styleChip(ctx, v, btnId, active, R.drawable.widget_chip_active)
            v.setOnClickPendingIntent(btnId, cmdPendingIntent(ctx, RowletFaceWidget::class.java, 110 + idx, "model", modelId))
        }

        if (layoutTag >= 2) {
            // 4x4+: Mac worker + two limit bars
            val worker = snap?.mac?.worker?.lowercase(Locale.US).orEmpty()
            styleChip(ctx, v, R.id.w_mac_gemini, worker == "gemini", R.drawable.widget_chip_active)
            styleChip(ctx, v, R.id.w_mac_claude, worker == "claude", R.drawable.widget_chip_active)
            v.setOnClickPendingIntent(R.id.w_mac_gemini, cmdPendingIntent(ctx, RowletFaceWidget::class.java, 120, "mac_worker", "gemini"))
            v.setOnClickPendingIntent(R.id.w_mac_claude, cmdPendingIntent(ctx, RowletFaceWidget::class.java, 121, "mac_worker", "claude"))

            val gl = snap?.geminiLimit
            val p5 = gl?.fiveHour?.percent?.coerceIn(0, 100) ?: 0
            val pWk = gl?.weekly?.percent?.coerceIn(0, 100) ?: 0
            v.setTextViewText(R.id.w_face_5h_pct, gl?.fiveHour?.let { "${it.percent}%" } ?: "—%")
            v.setProgressBar(R.id.w_face_5h_bar, 100, p5, false)
            v.setTextViewText(R.id.w_face_wk_pct, gl?.weekly?.let { "${it.percent}%" } ?: "—%")
            v.setProgressBar(R.id.w_face_wk_bar, 100, pWk, false)
            v.setOnClickPendingIntent(R.id.w_face_limits_row, openAppIntent(ctx, 122, page = "rowlet"))
        }
    }

    val v2x2 = RemoteViews(ctx.packageName, R.layout.widget_face_2x2).also { bindCommon(it, 0) }
    val v4x3 = RemoteViews(ctx.packageName, R.layout.widget_face_4x3).also { bindCommon(it, 1) }
    val v4x4 = RemoteViews(ctx.packageName, R.layout.widget_face_4x4).also { bindCommon(it, 2) }
    return responsive(
        v4x4,
        SizeF(110f, 110f) to v2x2,
        SizeF(250f, 220f) to v4x3,
        SizeF(250f, 330f) to v4x4,
    )
}

// ============================================================================================
// 2. REMOTE (= Page 2) — AC & Theatre side by side, Music below, Timers at bottom
// ============================================================================================
private fun buildRemoteViews(ctx: Context, res: WidgetFetchResult, overrideErr: String? = null): RemoteViews {
    val snap = res.snap
    val ac = snap?.ac
    val th = snap?.theatre
    val m = snap?.music
    val timers = snap?.timers.orEmpty().filter { it.remainingSec > 0 }

    fun bind(v: RemoteViews, isFull: Boolean) {
        bindOfflineLine(v, R.id.w_offline_line, res, overrideErr)

        // AC card
        val acOn = ac?.known == true && ac.on
        v.setInt(R.id.w_rem_ac_card, "setBackgroundResource", if (acOn) R.drawable.widget_card_ac_on else R.drawable.widget_card_neutral)
        v.setTextViewText(R.id.w_rem_ac_temp, formatAcTemp(ac))
        v.setTextColor(R.id.w_rem_ac_temp, col(ctx, if (acOn) R.color.w_ac_text else R.color.w_text_primary))
        styleIconBtn(ctx, v, R.id.w_rem_ac_power, acOn, R.drawable.widget_btn_ac_on)
        styleIconBtn(ctx, v, R.id.w_rem_ac_minus, false, R.drawable.widget_btn_bg)
        styleIconBtn(ctx, v, R.id.w_rem_ac_plus, false, R.drawable.widget_btn_bg)
        v.setOnClickPendingIntent(R.id.w_rem_ac_power, cmdPendingIntent(ctx, RemoteWidget::class.java, 201, "ac_toggle", ""))
        v.setOnClickPendingIntent(R.id.w_rem_ac_minus, cmdPendingIntent(ctx, RemoteWidget::class.java, 202, "ac_step", "-1"))
        v.setOnClickPendingIntent(R.id.w_rem_ac_plus, cmdPendingIntent(ctx, RemoteWidget::class.java, 203, "ac_step", "+1"))
        v.setOnClickPendingIntent(R.id.w_rem_ac_temp, openAppIntent(ctx, 204, page = "remote"))
        if (isFull) {
            v.setTextViewText(R.id.w_rem_ac_mode, ac?.mode?.replaceFirstChar { it.uppercase() } ?: "Cool")
            styleTextBtn(ctx, v, R.id.w_rem_ac_mode, acOn, R.drawable.widget_btn_ac_on)
            v.setOnClickPendingIntent(R.id.w_rem_ac_mode, cmdPendingIntent(ctx, RemoteWidget::class.java, 205, "ac_mode_cycle", ""))
            v.setTextViewText(R.id.w_rem_ac_fan, ac?.fan?.replaceFirstChar { it.uppercase() } ?: "Auto")
            styleTextBtn(ctx, v, R.id.w_rem_ac_fan, false, R.drawable.widget_btn_bg)
            v.setOnClickPendingIntent(R.id.w_rem_ac_fan, cmdPendingIntent(ctx, RemoteWidget::class.java, 206, "ac_fan_cycle", ""))
        } else {
            val modeLbl = if (ac?.known == true) "${ac.mode.replaceFirstChar { it.uppercase() }} · ${ac.fan.replaceFirstChar { it.uppercase() }}" else "Mode"
            v.setTextViewText(R.id.w_rem_ac_mode, modeLbl)
            styleTextBtn(ctx, v, R.id.w_rem_ac_mode, acOn, R.drawable.widget_btn_ac_on)
            v.setOnClickPendingIntent(R.id.w_rem_ac_mode, cmdPendingIntent(ctx, RemoteWidget::class.java, 205, "ac_mode_cycle", ""))
        }

        // Theatre card
        val thOn = th?.known == true && th.on
        val thMuted = th?.muted == true
        v.setInt(R.id.w_rem_th_card, "setBackgroundResource", if (thOn) R.drawable.widget_card_theatre_on else R.drawable.widget_card_neutral)
        v.setTextViewText(R.id.w_rem_th_vol, formatTheatreVol(th))
        v.setTextColor(R.id.w_rem_th_vol, col(ctx, if (thOn) R.color.w_theatre_text else R.color.w_text_primary))
        styleIconBtn(ctx, v, R.id.w_rem_th_power, thOn, R.drawable.widget_btn_theatre_on)
        styleIconBtn(ctx, v, R.id.w_rem_th_minus, false, R.drawable.widget_btn_bg)
        styleIconBtn(ctx, v, R.id.w_rem_th_plus, false, R.drawable.widget_btn_bg)
        v.setImageViewResource(R.id.w_rem_th_mute, if (thMuted) R.drawable.ic_w_vol_off else R.drawable.ic_w_vol_on)
        styleIconBtn(ctx, v, R.id.w_rem_th_mute, thMuted, R.drawable.widget_btn_theatre_on)
        v.setTextViewText(R.id.w_rem_th_src, th?.source?.ifBlank { "TV" } ?: "TV")
        styleTextBtn(ctx, v, R.id.w_rem_th_src, thOn, R.drawable.widget_btn_theatre_on)
        v.setOnClickPendingIntent(R.id.w_rem_th_power, cmdPendingIntent(ctx, RemoteWidget::class.java, 210, "th_toggle", ""))
        v.setOnClickPendingIntent(R.id.w_rem_th_minus, cmdPendingIntent(ctx, RemoteWidget::class.java, 211, "th_vol", "-1"))
        v.setOnClickPendingIntent(R.id.w_rem_th_plus, cmdPendingIntent(ctx, RemoteWidget::class.java, 212, "th_vol", "+1"))
        v.setOnClickPendingIntent(R.id.w_rem_th_mute, cmdPendingIntent(ctx, RemoteWidget::class.java, 213, "th_mute", ""))
        v.setOnClickPendingIntent(R.id.w_rem_th_src, cmdPendingIntent(ctx, RemoteWidget::class.java, 214, "th_src_cycle", ""))
        v.setOnClickPendingIntent(R.id.w_rem_th_vol, openAppIntent(ctx, 215, page = "remote"))

        // Music card
        val playing = m?.known == true && m.playing
        v.setInt(R.id.w_rem_music_card, "setBackgroundResource", if (playing) R.drawable.widget_card_music_on else R.drawable.widget_card_neutral)
        v.setTextViewText(R.id.w_rem_music_title, if (m?.known == true) cleanSongTitle(m.title) else "Music")
        v.setImageViewResource(R.id.w_rem_music_toggle, if (playing) R.drawable.ic_w_pause else R.drawable.ic_w_play)
        styleIconBtn(ctx, v, R.id.w_rem_music_prev, false, R.drawable.widget_btn_bg)
        styleIconBtn(ctx, v, R.id.w_rem_music_toggle, playing, R.drawable.widget_btn_music_on)
        styleIconBtn(ctx, v, R.id.w_rem_music_next, false, R.drawable.widget_btn_bg)
        v.setOnClickPendingIntent(R.id.w_rem_music_prev, cmdPendingIntent(ctx, RemoteWidget::class.java, 220, "music_prev", ""))
        v.setOnClickPendingIntent(R.id.w_rem_music_toggle, cmdPendingIntent(ctx, RemoteWidget::class.java, 221, "music_toggle", ""))
        v.setOnClickPendingIntent(R.id.w_rem_music_next, cmdPendingIntent(ctx, RemoteWidget::class.java, 222, "music_next", ""))
        if (isFull) {
            styleIconBtn(ctx, v, R.id.w_rem_music_vdown, false, R.drawable.widget_btn_bg)
            styleIconBtn(ctx, v, R.id.w_rem_music_vup, false, R.drawable.widget_btn_bg)
            v.setTextViewText(R.id.w_rem_music_vol, if (m?.known == true) "${m.volume}%" else "—%")
            v.setOnClickPendingIntent(R.id.w_rem_music_vdown, cmdPendingIntent(ctx, RemoteWidget::class.java, 223, "music_vol", "-10"))
            v.setOnClickPendingIntent(R.id.w_rem_music_vup, cmdPendingIntent(ctx, RemoteWidget::class.java, 224, "music_vol", "+10"))

            // Timers strip
            val first = timers.firstOrNull()
            if (first != null) {
                v.setTextViewText(R.id.w_rem_t_label, first.label)
                v.setViewVisibility(R.id.w_rem_t_chrono, View.VISIBLE)
                v.setViewVisibility(R.id.w_rem_t_plus5, View.VISIBLE)
                v.setViewVisibility(R.id.w_rem_t_cancel, View.VISIBLE)
                bindChrono(v, R.id.w_rem_t_chrono, first.remainingSec)
                styleIconBtn(ctx, v, R.id.w_rem_t_cancel, false, R.drawable.widget_btn_bg)
                v.setOnClickPendingIntent(
                    R.id.w_rem_t_plus5,
                    cmdPendingIntent(ctx, RemoteWidget::class.java, 230, "timer_plus5", "${first.id}|${first.remainingSec}|${first.label}"),
                )
                v.setOnClickPendingIntent(
                    R.id.w_rem_t_cancel,
                    cmdPendingIntent(ctx, RemoteWidget::class.java, 231, "timer_cancel", "${first.id}"),
                )
            } else {
                v.setTextViewText(R.id.w_rem_t_label, "No timers")
                v.setViewVisibility(R.id.w_rem_t_chrono, View.GONE)
                v.setViewVisibility(R.id.w_rem_t_plus5, View.GONE)
                v.setViewVisibility(R.id.w_rem_t_cancel, View.GONE)
            }
            v.setOnClickPendingIntent(R.id.w_rem_t_add10, cmdPendingIntent(ctx, RemoteWidget::class.java, 232, "timer_add10", ""))
        }
    }

    val v4x3 = RemoteViews(ctx.packageName, R.layout.widget_remote_4x3).also { bind(it, false) }
    val v4x4 = RemoteViews(ctx.packageName, R.layout.widget_remote_4x4).also { bind(it, true) }
    return responsive(
        v4x4,
        SizeF(220f, 180f) to v4x3,
        SizeF(250f, 340f) to v4x4,
    )
}

// ============================================================================================
// 3. AIR CON (2x2, 4x2, 4x1)
// ============================================================================================
private fun buildAcViews(ctx: Context, res: WidgetFetchResult, overrideErr: String? = null): RemoteViews {
    val ac = res.snap?.ac
    val isOn = ac?.known == true && ac.on
    val tempTxt = formatAcTemp(ac)

    val v4x1 = RemoteViews(ctx.packageName, R.layout.widget_ac_4x1).apply {
        setInt(R.id.w_ac_root, "setBackgroundResource", if (isOn) R.drawable.widget_card_ac_on else R.drawable.widget_bg)
        styleIconBtn(ctx, this, R.id.w_ac_power, isOn, R.drawable.widget_btn_ac_on)
        styleIconBtn(ctx, this, R.id.w_ac_minus, false, R.drawable.widget_btn_bg)
        styleIconBtn(ctx, this, R.id.w_ac_plus, false, R.drawable.widget_btn_bg)
        setTextViewText(R.id.w_ac_temp, tempTxt)
        setTextColor(R.id.w_ac_temp, col(ctx, if (isOn) R.color.w_ac_text else R.color.w_text_primary))
        setTextViewText(R.id.w_ac_mode_cycle, ac?.mode?.replaceFirstChar { it.uppercase() } ?: "Cool")
        styleTextBtn(ctx, this, R.id.w_ac_mode_cycle, isOn, R.drawable.widget_btn_ac_on)
        setOnClickPendingIntent(R.id.w_ac_power, cmdPendingIntent(ctx, AcWidget::class.java, 301, "ac_toggle", ""))
        setOnClickPendingIntent(R.id.w_ac_minus, cmdPendingIntent(ctx, AcWidget::class.java, 302, "ac_step", "-1"))
        setOnClickPendingIntent(R.id.w_ac_plus, cmdPendingIntent(ctx, AcWidget::class.java, 303, "ac_step", "+1"))
        setOnClickPendingIntent(R.id.w_ac_mode_cycle, cmdPendingIntent(ctx, AcWidget::class.java, 304, "ac_mode_cycle", ""))
        setOnClickPendingIntent(R.id.w_ac_temp, openAppIntent(ctx, 305, page = "remote"))
    }

    val v2x2 = RemoteViews(ctx.packageName, R.layout.widget_ac_2x2).apply {
        setInt(R.id.w_ac_root, "setBackgroundResource", if (isOn) R.drawable.widget_card_ac_on else R.drawable.widget_bg)
        styleIconBtn(ctx, this, R.id.w_ac_power, isOn, R.drawable.widget_btn_ac_on)
        styleIconBtn(ctx, this, R.id.w_ac_minus, false, R.drawable.widget_btn_bg)
        styleIconBtn(ctx, this, R.id.w_ac_plus, false, R.drawable.widget_btn_bg)
        setTextViewText(R.id.w_ac_temp, tempTxt)
        setTextColor(R.id.w_ac_temp, col(ctx, if (isOn) R.color.w_ac_text else R.color.w_text_primary))
        setTextViewText(
            R.id.w_ac_state,
            if (ac?.known == true) {
                if (ac.on) "${ac.mode.replaceFirstChar { it.uppercase() }} · ${ac.fan.replaceFirstChar { it.uppercase() }}" else "Off"
            } else "Not known",
        )
        bindOfflineLine(this, R.id.w_offline_line, res, overrideErr)
        setOnClickPendingIntent(R.id.w_ac_power, cmdPendingIntent(ctx, AcWidget::class.java, 311, "ac_toggle", ""))
        setOnClickPendingIntent(R.id.w_ac_minus, cmdPendingIntent(ctx, AcWidget::class.java, 312, "ac_step", "-1"))
        setOnClickPendingIntent(R.id.w_ac_plus, cmdPendingIntent(ctx, AcWidget::class.java, 313, "ac_step", "+1"))
        setOnClickPendingIntent(R.id.w_ac_temp, openAppIntent(ctx, 314, page = "remote"))
    }

    val v4x2 = RemoteViews(ctx.packageName, R.layout.widget_ac_4x2).apply {
        setInt(R.id.w_ac_root, "setBackgroundResource", if (isOn) R.drawable.widget_card_ac_on else R.drawable.widget_bg)
        styleIconBtn(ctx, this, R.id.w_ac_power, isOn, R.drawable.widget_btn_ac_on)
        styleIconBtn(ctx, this, R.id.w_ac_minus, false, R.drawable.widget_btn_bg)
        styleIconBtn(ctx, this, R.id.w_ac_plus, false, R.drawable.widget_btn_bg)
        setTextViewText(R.id.w_ac_temp, tempTxt)
        setTextColor(R.id.w_ac_temp, col(ctx, if (isOn) R.color.w_ac_text else R.color.w_text_primary))
        styleTextBtn(ctx, this, R.id.w_ac_off30, false, R.drawable.widget_btn_ac_on)
        bindOfflineLine(this, R.id.w_offline_line, res, overrideErr)

        setOnClickPendingIntent(R.id.w_ac_power, cmdPendingIntent(ctx, AcWidget::class.java, 321, "ac_toggle", ""))
        setOnClickPendingIntent(R.id.w_ac_minus, cmdPendingIntent(ctx, AcWidget::class.java, 322, "ac_step", "-1"))
        setOnClickPendingIntent(R.id.w_ac_plus, cmdPendingIntent(ctx, AcWidget::class.java, 323, "ac_step", "+1"))
        setOnClickPendingIntent(R.id.w_ac_off30, cmdPendingIntent(ctx, AcWidget::class.java, 324, "timer_ac30", ""))
        setOnClickPendingIntent(R.id.w_ac_temp, openAppIntent(ctx, 325, page = "remote"))

        val mode = ac?.mode?.lowercase(Locale.US) ?: "cool"
        listOf(
            R.id.w_ac_m_cool to "cool",
            R.id.w_ac_m_dry to "dry",
            R.id.w_ac_m_fan to "fan",
            R.id.w_ac_m_auto to "auto",
        ).forEachIndexed { idx, (id, m) ->
            styleTextBtn(ctx, this, id, isOn && mode == m, R.drawable.widget_btn_ac_on)
            setOnClickPendingIntent(id, cmdPendingIntent(ctx, AcWidget::class.java, 330 + idx, "ac_mode", m))
        }

        val fan = ac?.fan?.lowercase(Locale.US) ?: "auto"
        listOf(
            R.id.w_ac_f_auto to "auto",
            R.id.w_ac_f_1 to "1",
            R.id.w_ac_f_2 to "2",
            R.id.w_ac_f_3 to "3",
            R.id.w_ac_f_4 to "4",
            R.id.w_ac_f_5 to "5",
        ).forEachIndexed { idx, (id, f) ->
            styleTextBtn(ctx, this, id, isOn && fan == f, R.drawable.widget_btn_ac_on)
            setOnClickPendingIntent(id, cmdPendingIntent(ctx, AcWidget::class.java, 340 + idx, "ac_fan", f))
        }
    }

    return responsive(
        v4x2,
        SizeF(110f, 110f) to v2x2,
        SizeF(220f, 56f) to v4x1,
        SizeF(220f, 130f) to v4x2,
    )
}

// ============================================================================================
// 4. THEATRE (2x2, 4x2, 4x1)
// ============================================================================================
private fun buildTheatreViews(ctx: Context, res: WidgetFetchResult, overrideErr: String? = null): RemoteViews {
    val th = res.snap?.theatre
    val isOn = th?.known == true && th.on
    val isMuted = th?.muted == true
    val volTxt = formatTheatreVol(th)
    val src = th?.source?.uppercase(Locale.US).orEmpty()

    val v4x1 = RemoteViews(ctx.packageName, R.layout.widget_theatre_4x1).apply {
        setInt(R.id.w_th_root, "setBackgroundResource", if (isOn) R.drawable.widget_card_theatre_on else R.drawable.widget_bg)
        styleIconBtn(ctx, this, R.id.w_th_power, isOn, R.drawable.widget_btn_theatre_on)
        styleIconBtn(ctx, this, R.id.w_th_minus, false, R.drawable.widget_btn_bg)
        styleIconBtn(ctx, this, R.id.w_th_plus, false, R.drawable.widget_btn_bg)
        setImageViewResource(R.id.w_th_mute, if (isMuted) R.drawable.ic_w_vol_off else R.drawable.ic_w_vol_on)
        styleIconBtn(ctx, this, R.id.w_th_mute, isMuted, R.drawable.widget_btn_theatre_on)
        setTextViewText(R.id.w_th_vol, volTxt)
        setTextColor(R.id.w_th_vol, col(ctx, if (isOn) R.color.w_theatre_text else R.color.w_text_primary))
        setOnClickPendingIntent(R.id.w_th_power, cmdPendingIntent(ctx, TheatreWidget::class.java, 401, "th_toggle", ""))
        setOnClickPendingIntent(R.id.w_th_minus, cmdPendingIntent(ctx, TheatreWidget::class.java, 402, "th_vol", "-1"))
        setOnClickPendingIntent(R.id.w_th_plus, cmdPendingIntent(ctx, TheatreWidget::class.java, 403, "th_vol", "+1"))
        setOnClickPendingIntent(R.id.w_th_mute, cmdPendingIntent(ctx, TheatreWidget::class.java, 404, "th_mute", ""))
        setOnClickPendingIntent(R.id.w_th_vol, openAppIntent(ctx, 405, page = "remote"))
    }

    val v2x2 = RemoteViews(ctx.packageName, R.layout.widget_theatre_2x2).apply {
        setInt(R.id.w_th_root, "setBackgroundResource", if (isOn) R.drawable.widget_card_theatre_on else R.drawable.widget_bg)
        styleIconBtn(ctx, this, R.id.w_th_power, isOn, R.drawable.widget_btn_theatre_on)
        styleIconBtn(ctx, this, R.id.w_th_minus, false, R.drawable.widget_btn_bg)
        styleIconBtn(ctx, this, R.id.w_th_plus, false, R.drawable.widget_btn_bg)
        setImageViewResource(R.id.w_th_mute, if (isMuted) R.drawable.ic_w_vol_off else R.drawable.ic_w_vol_on)
        styleIconBtn(ctx, this, R.id.w_th_mute, isMuted, R.drawable.widget_btn_theatre_on)
        setTextViewText(R.id.w_th_vol, volTxt)
        setTextColor(R.id.w_th_vol, col(ctx, if (isOn) R.color.w_theatre_text else R.color.w_text_primary))
        setTextViewText(R.id.w_th_state, if (th?.known == true) th.source.ifBlank { if (isOn) "On" else "Off" } else "Not known")
        bindOfflineLine(this, R.id.w_offline_line, res, overrideErr)
        setOnClickPendingIntent(R.id.w_th_power, cmdPendingIntent(ctx, TheatreWidget::class.java, 411, "th_toggle", ""))
        setOnClickPendingIntent(R.id.w_th_minus, cmdPendingIntent(ctx, TheatreWidget::class.java, 412, "th_vol", "-1"))
        setOnClickPendingIntent(R.id.w_th_plus, cmdPendingIntent(ctx, TheatreWidget::class.java, 413, "th_vol", "+1"))
        setOnClickPendingIntent(R.id.w_th_mute, cmdPendingIntent(ctx, TheatreWidget::class.java, 414, "th_mute", ""))
        setOnClickPendingIntent(R.id.w_th_vol, openAppIntent(ctx, 415, page = "remote"))
    }

    val v4x2 = RemoteViews(ctx.packageName, R.layout.widget_theatre_4x2).apply {
        setInt(R.id.w_th_root, "setBackgroundResource", if (isOn) R.drawable.widget_card_theatre_on else R.drawable.widget_bg)
        styleIconBtn(ctx, this, R.id.w_th_power, isOn, R.drawable.widget_btn_theatre_on)
        styleIconBtn(ctx, this, R.id.w_th_minus, false, R.drawable.widget_btn_bg)
        styleIconBtn(ctx, this, R.id.w_th_plus, false, R.drawable.widget_btn_bg)
        setImageViewResource(R.id.w_th_mute, if (isMuted) R.drawable.ic_w_vol_off else R.drawable.ic_w_vol_on)
        styleIconBtn(ctx, this, R.id.w_th_mute, isMuted, R.drawable.widget_btn_theatre_on)
        setTextViewText(R.id.w_th_vol, volTxt)
        setTextColor(R.id.w_th_vol, col(ctx, if (isOn) R.color.w_theatre_text else R.color.w_text_primary))
        bindOfflineLine(this, R.id.w_offline_line, res, overrideErr)

        setOnClickPendingIntent(R.id.w_th_power, cmdPendingIntent(ctx, TheatreWidget::class.java, 421, "th_toggle", ""))
        setOnClickPendingIntent(R.id.w_th_minus, cmdPendingIntent(ctx, TheatreWidget::class.java, 422, "th_vol", "-1"))
        setOnClickPendingIntent(R.id.w_th_plus, cmdPendingIntent(ctx, TheatreWidget::class.java, 423, "th_vol", "+1"))
        setOnClickPendingIntent(R.id.w_th_mute, cmdPendingIntent(ctx, TheatreWidget::class.java, 424, "th_mute", ""))
        setOnClickPendingIntent(R.id.w_th_vol, openAppIntent(ctx, 425, page = "remote"))

        listOf(
            R.id.w_th_src_tv to "TV",
            R.id.w_th_src_music to "MUSIC",
            R.id.w_th_src_movie to "MOVIE",
            R.id.w_th_src_input to "INPUT",
        ).forEachIndexed { idx, (id, s) ->
            styleTextBtn(ctx, this, id, isOn && src == s, R.drawable.widget_btn_theatre_on)
            setOnClickPendingIntent(id, cmdPendingIntent(ctx, TheatreWidget::class.java, 430 + idx, "th_src", s))
        }
    }

    return responsive(
        v4x2,
        SizeF(110f, 110f) to v2x2,
        SizeF(220f, 56f) to v4x1,
        SizeF(220f, 130f) to v4x2,
    )
}

// ============================================================================================
// 5. MUSIC (4x2, 4x1, 2x2)
// ============================================================================================
private fun buildMusicViews(ctx: Context, res: WidgetFetchResult, overrideErr: String? = null): RemoteViews {
    val m = res.snap?.music
    val isPlaying = m?.known == true && m.playing
    val title = when {
        m?.known == true -> cleanSongTitle(m.title)
        res.needsPairing -> "Open app once"
        else -> "Nothing playing"
    }
    val sub = when {
        m?.known == true -> "${if (isPlaying) "Playing" else "Paused"} · Vol ${m.volume}%"
        else -> "Mac music"
    }

    val v4x1 = RemoteViews(ctx.packageName, R.layout.widget_music_4x1).apply {
        setInt(R.id.w_music_root, "setBackgroundResource", if (isPlaying) R.drawable.widget_card_music_on else R.drawable.widget_bg)
        setTextViewText(R.id.w_music_title, title)
        setImageViewResource(R.id.w_music_toggle, if (isPlaying) R.drawable.ic_w_pause else R.drawable.ic_w_play)
        styleIconBtn(ctx, this, R.id.w_music_prev, false, R.drawable.widget_btn_bg)
        styleIconBtn(ctx, this, R.id.w_music_toggle, isPlaying, R.drawable.widget_btn_music_on)
        styleIconBtn(ctx, this, R.id.w_music_next, false, R.drawable.widget_btn_bg)
        setOnClickPendingIntent(R.id.w_music_title, openAppIntent(ctx, 500, page = "remote"))
        setOnClickPendingIntent(R.id.w_music_prev, cmdPendingIntent(ctx, MusicWidget::class.java, 501, "music_prev", ""))
        setOnClickPendingIntent(R.id.w_music_toggle, cmdPendingIntent(ctx, MusicWidget::class.java, 502, "music_toggle", ""))
        setOnClickPendingIntent(R.id.w_music_next, cmdPendingIntent(ctx, MusicWidget::class.java, 503, "music_next", ""))
    }

    val v2x2 = RemoteViews(ctx.packageName, R.layout.widget_music_2x2).apply {
        setInt(R.id.w_music_root, "setBackgroundResource", if (isPlaying) R.drawable.widget_card_music_on else R.drawable.widget_bg)
        setTextViewText(R.id.w_music_title, title)
        setTextViewText(R.id.w_music_sub, sub)
        bindOfflineLine(this, R.id.w_offline_line, res, overrideErr)
        setImageViewResource(R.id.w_music_toggle, if (isPlaying) R.drawable.ic_w_pause else R.drawable.ic_w_play)
        styleIconBtn(ctx, this, R.id.w_music_prev, false, R.drawable.widget_btn_bg)
        styleIconBtn(ctx, this, R.id.w_music_toggle, isPlaying, R.drawable.widget_btn_music_on)
        styleIconBtn(ctx, this, R.id.w_music_next, false, R.drawable.widget_btn_bg)
        setOnClickPendingIntent(R.id.w_music_title, openAppIntent(ctx, 510, page = "remote"))
        setOnClickPendingIntent(R.id.w_music_prev, cmdPendingIntent(ctx, MusicWidget::class.java, 511, "music_prev", ""))
        setOnClickPendingIntent(R.id.w_music_toggle, cmdPendingIntent(ctx, MusicWidget::class.java, 512, "music_toggle", ""))
        setOnClickPendingIntent(R.id.w_music_next, cmdPendingIntent(ctx, MusicWidget::class.java, 513, "music_next", ""))
    }

    val v4x2 = RemoteViews(ctx.packageName, R.layout.widget_music_4x2).apply {
        setInt(R.id.w_music_root, "setBackgroundResource", if (isPlaying) R.drawable.widget_card_music_on else R.drawable.widget_bg)
        setTextViewText(R.id.w_music_title, title)
        setTextViewText(R.id.w_music_sub, sub)
        setTextViewText(R.id.w_music_vol, if (m?.known == true) "${m.volume}%" else "—%")
        bindOfflineLine(this, R.id.w_offline_line, res, overrideErr)
        setImageViewResource(R.id.w_music_toggle, if (isPlaying) R.drawable.ic_w_pause else R.drawable.ic_w_play)
        styleIconBtn(ctx, this, R.id.w_music_prev, false, R.drawable.widget_btn_bg)
        styleIconBtn(ctx, this, R.id.w_music_toggle, isPlaying, R.drawable.widget_btn_music_on)
        styleIconBtn(ctx, this, R.id.w_music_next, false, R.drawable.widget_btn_bg)
        styleIconBtn(ctx, this, R.id.w_music_vdown, false, R.drawable.widget_btn_bg)
        styleIconBtn(ctx, this, R.id.w_music_vup, false, R.drawable.widget_btn_bg)
        setOnClickPendingIntent(R.id.w_music_title, openAppIntent(ctx, 520, page = "remote"))
        setOnClickPendingIntent(R.id.w_music_prev, cmdPendingIntent(ctx, MusicWidget::class.java, 521, "music_prev", ""))
        setOnClickPendingIntent(R.id.w_music_toggle, cmdPendingIntent(ctx, MusicWidget::class.java, 522, "music_toggle", ""))
        setOnClickPendingIntent(R.id.w_music_next, cmdPendingIntent(ctx, MusicWidget::class.java, 523, "music_next", ""))
        setOnClickPendingIntent(R.id.w_music_vdown, cmdPendingIntent(ctx, MusicWidget::class.java, 524, "music_vol", "-10"))
        setOnClickPendingIntent(R.id.w_music_vup, cmdPendingIntent(ctx, MusicWidget::class.java, 525, "music_vol", "+10"))
    }

    return responsive(
        v4x2,
        SizeF(110f, 110f) to v2x2,
        SizeF(220f, 56f) to v4x1,
        SizeF(220f, 130f) to v4x2,
    )
}

// ============================================================================================
// 6. LIMITS (4x2, 2x2, 4x1) — thick bars, 32sp %, full again HH:mm, 3 talking models
// ============================================================================================
private fun buildGeminiViews(ctx: Context, res: WidgetFetchResult, overrideErr: String? = null): RemoteViews {
    val gl = res.snap?.geminiLimit
    val models = res.snap?.answers?.models.orEmpty()
    val p5 = gl?.fiveHour?.percent?.coerceIn(0, 100) ?: 0
    val pWk = gl?.weekly?.percent?.coerceIn(0, 100) ?: 0
    val t5 = gl?.fiveHour?.let { formatClockFromIso(it.resetTime) }.orEmpty()
    val tWk = gl?.weekly?.let { formatClockFromIso(it.resetTime) }.orEmpty()
    val s5Full = if (t5.isNotBlank()) "full again $t5" else "Waiting for Mac"
    val sWkFull = if (tWk.isNotBlank()) "full again $tWk" else "Weekly limit"

    fun bindBars(v: RemoteViews, shortSub: Boolean) {
        v.setTextViewText(R.id.w_gemini_5h, gl?.fiveHour?.let { "${it.percent}%" } ?: "—%")
        v.setProgressBar(R.id.w_gemini_5h_bar, 100, p5, false)
        v.setTextViewText(R.id.w_gemini_5h_sub, if (shortSub) (t5.ifBlank { "5h" }) else s5Full)
        v.setTextViewText(R.id.w_gemini_wk, gl?.weekly?.let { "${it.percent}%" } ?: "—%")
        v.setProgressBar(R.id.w_gemini_wk_bar, 100, pWk, false)
        v.setTextViewText(R.id.w_gemini_wk_sub, if (shortSub) (tWk.ifBlank { "Wk" }) else sWkFull)
        v.setOnClickPendingIntent(R.id.w_gemini_root, refreshPendingIntent(ctx, GeminiLimitWidget::class.java, 601))
    }

    val v4x1 = RemoteViews(ctx.packageName, R.layout.widget_gemini_4x1).also { bindBars(it, true) }
    val v2x2 = RemoteViews(ctx.packageName, R.layout.widget_gemini_2x2).also {
        bindBars(it, false)
        bindOfflineLine(it, R.id.w_offline_line, res, overrideErr)
    }
    val v4x2 = RemoteViews(ctx.packageName, R.layout.widget_gemini_4x2).also { v ->
        bindBars(v, false)
        bindOfflineLine(v, R.id.w_offline_line, res, overrideErr)
        val slots = listOf(
            Triple(R.id.w_g_m1_box, R.id.w_g_m1_name, R.id.w_g_m1_state),
            Triple(R.id.w_g_m2_box, R.id.w_g_m2_name, R.id.w_g_m2_state),
            Triple(R.id.w_g_m3_box, R.id.w_g_m3_name, R.id.w_g_m3_state),
        )
        val fallbackTags = listOf("4-LIVE", "3.8-LIVE", "3.1-LIVE")
        slots.forEachIndexed { idx, (boxId, nameId, stateId) ->
            val m = models.getOrNull(idx)
            v.setTextViewText(nameId, m?.tag ?: fallbackTags[idx])
            when {
                m == null -> {
                    v.setInt(boxId, "setBackgroundResource", R.drawable.widget_chip_idle)
                    v.setTextViewText(stateId, "—")
                    v.setTextColor(stateId, col(ctx, R.color.w_text_secondary))
                }
                m.free -> {
                    v.setInt(boxId, "setBackgroundResource", R.drawable.widget_chip_ok)
                    v.setTextViewText(stateId, "free")
                    v.setTextColor(stateId, col(ctx, R.color.w_ok_text))
                }
                else -> {
                    v.setInt(boxId, "setBackgroundResource", R.drawable.widget_chip_rest)
                    val until = formatEpochClock(m.untilSec)
                    v.setTextViewText(stateId, if (until.isNotBlank()) "until $until" else "resting")
                    v.setTextColor(stateId, col(ctx, R.color.w_rest_text))
                }
            }
            v.setOnClickPendingIntent(boxId, openAppIntent(ctx, 610 + idx, page = "rowlet"))
        }
    }

    return responsive(
        v4x2,
        SizeF(110f, 110f) to v2x2,
        SizeF(220f, 56f) to v4x1,
        SizeF(220f, 130f) to v4x2,
    )
}

// ============================================================================================
// 7. TIMERS (4x2, 2x2) — live Chronometer countdown, +5, cancel, +10 min, AC off 30m
// ============================================================================================
private fun buildTimersViews(ctx: Context, res: WidgetFetchResult, overrideErr: String? = null): RemoteViews {
    val timers = res.snap?.timers.orEmpty().filter { it.remainingSec > 0 }

    val v2x2 = RemoteViews(ctx.packageName, R.layout.widget_timers_2x2).apply {
        bindOfflineLine(this, R.id.w_offline_line, res, overrideErr)
        val first = timers.firstOrNull()
        if (first != null) {
            setTextViewText(R.id.w_t1_label, first.label)
            setViewVisibility(R.id.w_t1_chrono, View.VISIBLE)
            setViewVisibility(R.id.w_t1_btns, View.VISIBLE)
            bindChrono(this, R.id.w_t1_chrono, first.remainingSec)
            styleIconBtn(ctx, this, R.id.w_t1_cancel, false, R.drawable.widget_btn_bg)
            setOnClickPendingIntent(
                R.id.w_t1_plus5,
                cmdPendingIntent(ctx, TimersWidget::class.java, 701, "timer_plus5", "${first.id}|${first.remainingSec}|${first.label}"),
            )
            setOnClickPendingIntent(
                R.id.w_t1_cancel,
                cmdPendingIntent(ctx, TimersWidget::class.java, 702, "timer_cancel", "${first.id}"),
            )
        } else {
            setTextViewText(R.id.w_t1_label, "No timers")
            setViewVisibility(R.id.w_t1_chrono, View.GONE)
            setViewVisibility(R.id.w_t1_btns, View.GONE)
        }
        setOnClickPendingIntent(R.id.w_t_add10, cmdPendingIntent(ctx, TimersWidget::class.java, 703, "timer_add10", ""))
        setOnClickPendingIntent(R.id.w_timers_root, refreshPendingIntent(ctx, TimersWidget::class.java, 704))
    }

    val v4x2 = RemoteViews(ctx.packageName, R.layout.widget_timers_4x2).apply {
        bindOfflineLine(this, R.id.w_offline_line, res, overrideErr)
        setViewVisibility(R.id.w_t_empty, if (timers.isEmpty()) View.VISIBLE else View.GONE)

        val rows = listOf(
            listOf(R.id.w_t1_row, R.id.w_t1_label, R.id.w_t1_chrono, R.id.w_t1_plus5, R.id.w_t1_cancel),
            listOf(R.id.w_t2_row, R.id.w_t2_label, R.id.w_t2_chrono, R.id.w_t2_plus5, R.id.w_t2_cancel),
        )
        rows.forEachIndexed { idx, ids ->
            val t = timers.getOrNull(idx)
            if (t != null) {
                setViewVisibility(ids[0], View.VISIBLE)
                setTextViewText(ids[1], t.label)
                bindChrono(this, ids[2], t.remainingSec)
                styleIconBtn(ctx, this, ids[4], false, R.drawable.widget_btn_bg)
                setOnClickPendingIntent(
                    ids[3],
                    cmdPendingIntent(ctx, TimersWidget::class.java, 710 + idx * 2, "timer_plus5", "${t.id}|${t.remainingSec}|${t.label}"),
                )
                setOnClickPendingIntent(
                    ids[4],
                    cmdPendingIntent(ctx, TimersWidget::class.java, 711 + idx * 2, "timer_cancel", "${t.id}"),
                )
            } else {
                setViewVisibility(ids[0], View.GONE)
            }
        }
        setOnClickPendingIntent(R.id.w_t_add10, cmdPendingIntent(ctx, TimersWidget::class.java, 720, "timer_add10", ""))
        setOnClickPendingIntent(R.id.w_t_ac30, cmdPendingIntent(ctx, TimersWidget::class.java, 721, "timer_ac30", ""))
        setOnClickPendingIntent(R.id.w_timers_root, refreshPendingIntent(ctx, TimersWidget::class.java, 722))
    }

    return responsive(
        v4x2,
        SizeF(110f, 100f) to v2x2,
        SizeF(220f, 100f) to v4x2,
    )
}

// ============================================================================================
// 8. TALK (1x1, 2x1) — Rowlet's eyes + microphone; tap opens app and listens at once
// ============================================================================================
private fun buildTalkViews(ctx: Context, res: WidgetFetchResult, @Suppress("UNUSED_PARAMETER") overrideErr: String? = null): RemoteViews {
    val snap = res.snap
    val isOffline = snap == null || res.isStale
    val whiteEyes = renderFaceBitmap(ctx, snap?.faceSnapshot, snap?.mood ?: "idle", snap?.phase ?: 0, isOffline = false, forceWhite = true, widthPx = 200, heightPx = 100)
    val themeEyes = renderFaceBitmap(ctx, snap?.faceSnapshot, snap?.mood ?: "idle", snap?.phase ?: 0, isOffline = isOffline, forceWhite = false, widthPx = 200, heightPx = 100)

    val v1x1 = RemoteViews(ctx.packageName, R.layout.widget_talk_1x1).apply {
        setImageViewBitmap(R.id.w_talk_eyes, whiteEyes)
        setOnClickPendingIntent(R.id.w_talk_root, openAppIntent(ctx, 801, page = "rowlet", extraAction = "talk"))
        setOnClickPendingIntent(R.id.w_talk_eyes, openAppIntent(ctx, 802, page = "rowlet", extraAction = "talk"))
        setOnClickPendingIntent(R.id.w_talk_mic, openAppIntent(ctx, 803, page = "rowlet", extraAction = "talk"))
    }
    val v2x1 = RemoteViews(ctx.packageName, R.layout.widget_talk_2x1).apply {
        setImageViewBitmap(R.id.w_talk_eyes, themeEyes)
        setOnClickPendingIntent(R.id.w_talk_root, openAppIntent(ctx, 811, page = "rowlet", extraAction = "talk"))
        setOnClickPendingIntent(R.id.w_talk_eyes, openAppIntent(ctx, 812, page = "rowlet", extraAction = "talk"))
        setOnClickPendingIntent(R.id.w_talk_mic, openAppIntent(ctx, 813, page = "rowlet", extraAction = "talk"))
    }
    return responsive(
        v1x1,
        SizeF(48f, 48f) to v1x1,
        SizeF(130f, 48f) to v2x1,
    )
}

// ============================================================================================
// Base Provider helper
// ============================================================================================
abstract class BaseRowletWidget(
    private val builder: (Context, WidgetFetchResult, String?) -> RemoteViews,
) : AppWidgetProvider() {
    override fun onUpdate(context: Context, manager: AppWidgetManager, ids: IntArray) {
        val pending = goAsync()
        CoroutineScope(Dispatchers.IO).launch {
            try {
                refreshWidgetProvider(context, manager, ids, builder)
            } finally {
                pending.finish()
            }
        }
    }

    override fun onReceive(context: Context, intent: Intent) {
        super.onReceive(context, intent)
        val mgr = AppWidgetManager.getInstance(context)
        val ids = mgr.getAppWidgetIds(ComponentName(context, javaClass))
        if (ids.isEmpty()) return
        when (intent.action) {
            ACTION_REFRESH -> onUpdate(context, mgr, ids)
            ACTION_CMD -> {
                val cmd = intent.getStringExtra("cmd") ?: return
                val arg = intent.getStringExtra("arg") ?: ""
                val receiverCls = this@BaseRowletWidget.javaClass
                val pending = goAsync()
                CoroutineScope(Dispatchers.IO).launch {
                    try {
                        executeWidgetCommand(context, receiverCls, cmd, arg, builder)
                    } catch (t: Throwable) {
                        Log.w("RowletWidgets", "${receiverCls.simpleName} cmd failed", t)
                    } finally {
                        pending.finish()
                    }
                }
            }
        }
    }
}

// Preserved legacy receiver names so existing home screen widgets keep working after update
class RowletFaceWidget : BaseRowletWidget(::buildRowletFaceViews)
class RemoteWidget : BaseRowletWidget(::buildRemoteViews)
class AcWidget : BaseRowletWidget(::buildAcViews)
class TheatreWidget : BaseRowletWidget(::buildTheatreViews)
class MusicWidget : BaseRowletWidget(::buildMusicViews)
class GeminiLimitWidget : BaseRowletWidget(::buildGeminiViews)
class TimersWidget : BaseRowletWidget(::buildTimersViews)
class TalkWidget : BaseRowletWidget(::buildTalkViews)

class WidgetBootReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        when (intent.action) {
            Intent.ACTION_BOOT_COMPLETED, Intent.ACTION_MY_PACKAGE_REPLACED -> {
                WidgetNetwork.refreshAllWidgets(context)
                home.rowlet.app.phone.LocationBody.rearmIfPending(context)
            }
        }
    }
}
