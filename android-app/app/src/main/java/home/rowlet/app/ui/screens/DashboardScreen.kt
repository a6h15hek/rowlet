package home.rowlet.app.ui.screens

import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.IntrinsicSize
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.VolumeOff
import androidx.compose.material.icons.automirrored.rounded.VolumeUp
import androidx.compose.material.icons.rounded.AcUnit
import androidx.compose.material.icons.rounded.Air
import androidx.compose.material.icons.rounded.AutoAwesome
import androidx.compose.material.icons.rounded.WaterDrop
import androidx.compose.material.icons.rounded.Add
import androidx.compose.material.icons.rounded.ArrowUpward
import androidx.compose.material.icons.rounded.Close
import androidx.compose.material.icons.rounded.GraphicEq
import androidx.compose.material.icons.rounded.HealthAndSafety
import androidx.compose.material.icons.rounded.History
import androidx.compose.material.icons.rounded.Home
import androidx.compose.material.icons.rounded.Insights
import androidx.compose.material.icons.rounded.Mic
import androidx.compose.material.icons.rounded.MicOff
import androidx.compose.material.icons.rounded.MusicNote
import androidx.compose.material.icons.rounded.Pause
import androidx.compose.material.icons.rounded.PlayArrow
import androidx.compose.material.icons.rounded.Remove
import androidx.compose.material.icons.rounded.Settings
import androidx.compose.material.icons.rounded.SkipNext
import androidx.compose.material.icons.rounded.SkipPrevious
import androidx.compose.material.icons.rounded.Speaker
import androidx.compose.material.icons.rounded.Timer
import androidx.compose.material.icons.rounded.VolumeUp
import androidx.compose.material.icons.rounded.Wifi
import androidx.compose.material.icons.rounded.WifiOff
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.rememberModalBottomSheetState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import kotlinx.coroutines.delay
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.hapticfeedback.HapticFeedbackType
import android.content.res.Configuration
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalHapticFeedback
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import home.rowlet.app.data.AppUiState
import home.rowlet.app.data.LinkMode
import home.rowlet.app.ui.components.CompactChip
import home.rowlet.app.ui.components.FormatTimer
import home.rowlet.app.ui.components.GeminiRingBadge
import home.rowlet.app.ui.components.PowerIconButton
import home.rowlet.app.ui.components.RowletTile
import home.rowlet.app.ui.components.SlimSlider
import home.rowlet.app.ui.components.TemperatureDial
import home.rowlet.app.ui.components.resolveTileStatus
import home.rowlet.app.ui.face.RowletFaceView
import home.rowlet.app.ui.theme.LocalRowletPalette

enum class DesignDirection {
    OBSIDIAN_CONSOLE, // Direction A: Deep OLED sanctuary, huge floating glowing eyes, borderless tinted tiles, bottom thumb bar
    TACTILE_GLASS,    // Direction B: Soft horizontal hero card, wide rounded deck, neutral elevated surfaces
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun DashboardScreen(
    ui: AppUiState,
    direction: DesignDirection,
    onOpenRowlet: () -> Unit = {},
    onOpenTalks: () -> Unit,
    onOpenInside: () -> Unit,
    onOpenCheckup: () -> Unit,
    onOpenSettings: () -> Unit,
    onAcToggle: () -> Unit,
    onAcTemp: (Int) -> Unit,
    onAcMode: (String) -> Unit,
    onAcFan: (String) -> Unit,
    onTheatreToggle: () -> Unit,
    onTheatreVolumeDelta: (Int) -> Unit,
    onTheatreMute: () -> Unit,
    onTheatreSource: (String) -> Unit,
    onMusicToggle: () -> Unit,
    onMusicPrev: () -> Unit,
    onMusicNext: () -> Unit,
    onMusicVolume: (Int) -> Unit,
    onAskSubmit: (String) -> Unit,
    onVoiceAsk: () -> Unit,
    onRowletVolume: (Int) -> Unit,
    onToggleMic: () -> Unit,
    onToggleSpeakAloud: () -> Unit,
    onAddTimer: (Int, String) -> Unit,
    onAddTimerFull: (seconds: Int, name: String, device: String, goal: String) -> Unit = { s, n, _, _ -> onAddTimer(s, n) },
    onEditTimer: (id: Int, jsonPatch: String) -> Unit = { _, _ -> },
    onCancelTimer: (Int) -> Unit,
    onCancelAllTimers: () -> Unit = {},
    onConfirmDeviceState: (device: String, isOn: Boolean) -> Unit = { _, _ -> },
) {
    val p = LocalRowletPalette.current
    val haptic = LocalHapticFeedback.current
    val snap = ui.snapshot
    val reachable = snap.linkMode != LinkMode.UNREACHABLE
    val fontScale = LocalDensity.current.fontScale
    val isLandscape = LocalConfiguration.current.orientation == Configuration.ORIENTATION_LANDSCAPE
    val isDirectionA = direction == DesignDirection.OBSIDIAN_CONSOLE

    var showAskSheet by remember { mutableStateOf(false) }
    var showTimersSheet by remember { mutableStateOf(false) }
    var confirmDeviceDialog by remember { mutableStateOf<String?>(null) } // "AC" or "THEATRE"
    // Infrared theatre loudness is one-way — track only relative presses, never invent a number!
    var theatreDelta by remember { mutableIntStateOf(0) }
    val acUnsure = isDeviceUnsure(snap.ac.sure)
    val theatreUnsure = isDeviceUnsure(snap.theatre.sure)

    val acAccent = when {
        !snap.ac.known || !snap.ac.on -> p.off
        snap.ac.mode.equals("heat", ignoreCase = true) -> p.warm
        else -> p.cool
    }
    val glowColor = when {
        !reachable -> p.off.copy(alpha = 0.14f)
        snap.ac.known && snap.ac.on && snap.ac.mode.equals("heat", true) -> p.warm.copy(alpha = 0.26f)
        snap.theatre.known && snap.theatre.on && (!snap.ac.known || !snap.ac.on) -> p.warm.copy(alpha = 0.20f)
        else -> p.cool.copy(alpha = 0.26f)
    }
    val statusWords = when (snap.linkMode) {
        LinkMode.HOME -> if (snap.isExample) "At home" else "At home"
        LinkMode.INTERNET -> "Over the internet"
        LinkMode.UNREACHABLE -> "Not reachable since ${snap.unreachableSince.ifBlank { "now" }}"
    }
    val faceSubtitle = when {
        snap.linkMode == LinkMode.UNREACHABLE -> "Not reachable since ${snap.unreachableSince.ifBlank { "now" }}"
        ui.askBusy -> "Thinking…"
        ui.askReply.isNotBlank() -> ui.askReply
        snap.lastSaid.isNotBlank() -> snap.lastSaid
        else -> snap.mood.replaceFirstChar { it.uppercase() }
    }

    val cardRadius = if (isDirectionA) 22.dp else 28.dp
    val elevated = !isDirectionA

    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(p.bg),
    ) {
        // Soft ambient eye glow falling on the dark canvas (Direction A)
        if (isDirectionA) {
            Canvas(
                modifier = Modifier
                    .fillMaxWidth()
                    .height(290.dp),
            ) {
                drawRect(
                    brush = Brush.radialGradient(
                        colors = listOf(
                            glowColor.copy(alpha = if (p.isDark) 0.22f else 0.14f),
                            Color.Transparent,
                        ),
                        center = Offset(size.width / 2f, size.height * 0.56f),
                        radius = size.width * 0.68f,
                    )
                )
            }
        }

        Column(
            modifier = Modifier
                .fillMaxSize()
                .statusBarsPadding()
                .navigationBarsPadding(),
        ) {
            Column(
                modifier = Modifier
                    .weight(1f)
                    .fillMaxWidth()
                    .let { if (fontScale > 1.12f || isLandscape) it.verticalScroll(rememberScrollState()) else it }
                    .padding(horizontal = 14.dp),
                verticalArrangement = Arrangement.spacedBy(7.dp),
            ) {
                // ------------------------------------------------ REMOTE PAGE HEADER
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(top = 8.dp, bottom = 2.dp, start = 2.dp),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.SpaceBetween,
                ) {
                    Column {
                        Text(
                            text = "Remote",
                            style = MaterialTheme.typography.headlineMedium,
                            color = p.textPrimary,
                        )
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            Icon(
                                imageVector = if (reachable) Icons.Rounded.Wifi else Icons.Rounded.WifiOff,
                                contentDescription = null,
                                tint = when (snap.linkMode) {
                                    LinkMode.HOME -> p.cool
                                    LinkMode.INTERNET -> p.warm
                                    LinkMode.UNREACHABLE -> p.textMuted
                                },
                                modifier = Modifier.size(13.dp),
                            )
                            Spacer(Modifier.width(5.dp))
                            Text(
                                text = statusWords,
                                style = MaterialTheme.typography.bodySmall,
                                color = if (reachable) p.textSecondary else p.textMuted,
                                maxLines = 1,
                            )
                        }
                    }
                    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                        if (!reachable) {
                            CompactChip(
                                text = "Check-up",
                                selected = false,
                                accent = p.off,
                                onClick = onOpenCheckup,
                            )
                        }
                        snap.geminiLimit?.fiveHour?.let { b ->
                            GeminiRingBadge(percent = b.percent, onClick = onOpenRowlet)
                        }
                        Box(
                            modifier = Modifier
                                .size(36.dp)
                                .clip(CircleShape)
                                .semantics { contentDescription = "Settings"; role = Role.Button }
                                .clickable { onOpenSettings() },
                            contentAlignment = Alignment.Center,
                        ) {
                            Icon(Icons.Rounded.Settings, contentDescription = null, tint = p.textSecondary, modifier = Modifier.size(20.dp))
                        }
                    }
                }
                Spacer(Modifier.height(2.dp))

                // ------------------------------------------------ 2. AIR CONDITIONER + THEATRE / TIMERS
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .height(IntrinsicSize.Min),
                    horizontalArrangement = Arrangement.spacedBy(10.dp),
                ) {
                    // Air Conditioner (left column)
                    val acStatus = resolveTileStatus(reachable, snap.ac.known && snap.ac.on, ui.acFeedback)
                    RowletTile(
                        title = "Air con",
                        icon = Icons.Rounded.AcUnit,
                        status = acStatus,
                        accent = acAccent,
                        cornerRadius = cardRadius,
                        elevatedSurface = elevated,
                        feedback = ui.acFeedback,
                        modifier = Modifier
                            .weight(1.06f)
                            .fillMaxHeight(),
                        headerTrailing = {
                            PowerIconButton(
                                isOn = snap.ac.on,
                                enabled = reachable,
                                accent = acAccent,
                                label = "Air conditioner",
                                onClick = onAcToggle,
                            )
                        },
                    ) {
                        if (!snap.ac.known) {
                            Box(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .height(126.dp),
                                contentAlignment = Alignment.CenterStart,
                            ) {
                                Column {
                                    Text("Not known", style = MaterialTheme.typography.headlineMedium, color = p.textMuted)
                                    Text("Tap Talk to set AC", style = MaterialTheme.typography.bodySmall, color = p.textMuted)
                                }
                            }
                        } else {
                            Box(
                                modifier = Modifier.fillMaxWidth(),
                                contentAlignment = Alignment.Center,
                            ) {
                                TemperatureDial(
                                    temp = snap.ac.temp,
                                    enabled = reachable && snap.ac.on,
                                    accent = acAccent,
                                    onTempChange = onAcTemp,
                                    modifier = Modifier.size(116.dp),
                                )
                                if (acUnsure) {
                                    UnsureBadge(
                                        contentDescription = "Air conditioner state not sure. Tap to confirm.",
                                        accent = p.warm,
                                        onClick = { confirmDeviceDialog = "AC" },
                                        modifier = Modifier
                                            .align(Alignment.TopEnd)
                                            .padding(top = 4.dp, end = 2.dp),
                                    )
                                }
                            }
                        }
                        Spacer(Modifier.height(8.dp))
                        // Slim single row of 4 mode icons (with TalkBack names!)
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(5.dp),
                        ) {
                            listOf(
                                Triple("cool", "Cool", Icons.Rounded.AcUnit),
                                Triple("dry", "Dry", Icons.Rounded.WaterDrop),
                                Triple("fan", "Fan", Icons.Rounded.Air),
                                Triple("auto", "Auto", Icons.Rounded.AutoAwesome),
                            ).forEach { (key, label, icon) ->
                                val sel = snap.ac.known && snap.ac.mode.equals(key, true)
                                Box(
                                    modifier = Modifier
                                        .weight(1f)
                                        .height(36.dp)
                                        .clip(RoundedCornerShape(11.dp))
                                        .background(if (sel && reachable) acAccent.copy(alpha = 0.24f) else if (p.isDark) Color(0x28FFFFFF) else Color(0x14000000))
                                        .semantics { contentDescription = "AC mode $label"; role = Role.Button }
                                        .clickable(enabled = reachable) {
                                            haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                            onAcMode(key)
                                        },
                                    contentAlignment = Alignment.Center,
                                ) {
                                    Icon(
                                        imageVector = icon,
                                        contentDescription = null,
                                        tint = if (!reachable) p.textMuted.copy(alpha = 0.45f) else if (sel) acAccent else p.textSecondary,
                                        modifier = Modifier.size(18.dp),
                                    )
                                }
                            }
                        }
                        Spacer(Modifier.height(6.dp))
                        // Slim 4-step fan bar (Low, Med, High, Auto)
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(4.dp),
                        ) {
                            listOf("1" to "Low", "3" to "Med", "5" to "High", "auto" to "Auto").forEach { (key, lbl) ->
                                val sel = snap.ac.known && (
                                    snap.ac.fan.equals(key, true) ||
                                        (key == "1" && snap.ac.fan.equals("low", true)) ||
                                        (key == "3" && snap.ac.fan.equals("medium", true)) ||
                                        (key == "5" && snap.ac.fan.equals("high", true))
                                    )
                                Box(
                                    modifier = Modifier
                                        .weight(1f)
                                        .height(30.dp)
                                        .clip(RoundedCornerShape(9.dp))
                                        .background(if (sel && reachable) acAccent.copy(alpha = 0.22f) else if (p.isDark) Color(0x20FFFFFF) else Color(0x10000000))
                                        .semantics {
                                            contentDescription = "Fan ${if (lbl == "Med") "Medium" else lbl}"
                                            role = Role.Button
                                        }
                                        .clickable(enabled = reachable) {
                                            haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                            onAcFan(key)
                                        },
                                    contentAlignment = Alignment.Center,
                                ) {
                                    Text(
                                        text = lbl,
                                        style = MaterialTheme.typography.labelSmall.copy(fontSize = 10.sp, fontWeight = if (sel) FontWeight.Bold else FontWeight.Medium),
                                        color = if (!reachable) p.textMuted.copy(alpha = 0.45f) else if (sel) acAccent else p.textSecondary,
                                        maxLines = 1,
                                    )
                                }
                            }
                        }
                    }

                    // Right column: Home Theatre + Timers
                    Column(
                        modifier = Modifier
                            .weight(0.94f)
                            .fillMaxHeight(),
                        verticalArrangement = Arrangement.spacedBy(10.dp),
                    ) {
                        val thAccent = if (snap.theatre.known && snap.theatre.on && !snap.theatre.muted) p.warm else p.off
                        val thStatus = resolveTileStatus(reachable, snap.theatre.known && snap.theatre.on, ui.theatreFeedback)
                        RowletTile(
                            title = "Theatre",
                            icon = Icons.Rounded.Speaker,
                            status = thStatus,
                            accent = p.warm,
                            cornerRadius = cardRadius,
                            elevatedSurface = elevated,
                            feedback = ui.theatreFeedback,
                            modifier = Modifier.weight(1.3f),
                            headerTrailing = {
                                PowerIconButton(
                                    isOn = snap.theatre.on,
                                    enabled = reachable,
                                    accent = p.warm,
                                    label = "Home theatre",
                                    onClick = onTheatreToggle,
                                )
                            },
                        ) {
                            // Never show fake absolute volume for IR! Only minus / relative delta / plus.
                            Row(
                                modifier = Modifier.fillMaxWidth(),
                                verticalAlignment = Alignment.CenterVertically,
                                horizontalArrangement = Arrangement.SpaceBetween,
                            ) {
                                Box(
                                    modifier = Modifier
                                        .size(44.dp)
                                        .clip(CircleShape)
                                        .background(if (p.isDark) Color(0x28FFFFFF) else Color(0x14000000))
                                        .semantics { contentDescription = "Home theatre quieter"; role = Role.Button }
                                        .clickable(enabled = reachable) {
                                            theatreDelta--
                                            haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                            onTheatreVolumeDelta(-1)
                                        },
                                    contentAlignment = Alignment.Center,
                                ) {
                                    Icon(Icons.Rounded.Remove, contentDescription = null, tint = if (reachable) p.textPrimary else p.textMuted, modifier = Modifier.size(20.dp))
                                }
                                Box(
                                    modifier = Modifier
                                        .heightIn(min = 44.dp)
                                        .clip(RoundedCornerShape(10.dp))
                                        .semantics {
                                            contentDescription = when {
                                                theatreUnsure && snap.theatre.known -> "Home theatre state not sure. Tap to confirm."
                                                snap.theatre.muted -> "Unmute home theatre"
                                                else -> "Mute home theatre"
                                            }
                                            role = Role.Button
                                        }
                                        .clickable(enabled = reachable) {
                                            haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                            if (theatreUnsure && snap.theatre.known) confirmDeviceDialog = "THEATRE"
                                            else onTheatreMute()
                                        }
                                        .padding(horizontal = 6.dp),
                                    contentAlignment = Alignment.Center,
                                ) {
                                    Text(
                                        text = when {
                                            theatreDelta > 0 -> "+$theatreDelta"
                                            theatreDelta < 0 -> "$theatreDelta"
                                            snap.theatre.known && snap.theatre.muted -> "Muted"
                                            snap.theatre.known && snap.theatre.viaMac && snap.theatre.volume > 0 -> "${snap.theatre.volume}%"
                                            else -> "Sound"
                                        } + if (theatreUnsure && snap.theatre.known) " ?" else "",
                                        style = MaterialTheme.typography.titleMedium.copy(fontWeight = FontWeight.Bold),
                                        color = if (theatreUnsure && snap.theatre.known) p.warm else if (reachable && theatreDelta != 0) thAccent else if (snap.theatre.muted) p.warm else p.textSecondary,
                                        maxLines = 1,
                                    )
                                }
                                Box(
                                    modifier = Modifier
                                        .size(44.dp)
                                        .clip(CircleShape)
                                        .background(if (p.isDark) Color(0x28FFFFFF) else Color(0x14000000))
                                        .semantics { contentDescription = "Home theatre louder"; role = Role.Button }
                                        .clickable(enabled = reachable) {
                                            theatreDelta++
                                            haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                            onTheatreVolumeDelta(1)
                                        },
                                    contentAlignment = Alignment.Center,
                                ) {
                                    Icon(Icons.Rounded.Add, contentDescription = null, tint = if (reachable) p.textPrimary else p.textMuted, modifier = Modifier.size(20.dp))
                                }
                            }
                            Spacer(Modifier.height(6.dp))
                            Column(verticalArrangement = Arrangement.spacedBy(5.dp)) {
                                listOf(listOf("TV" to "TV", "MUSIC" to "Music"), listOf("MOVIE" to "Movie", "INPUT" to "Input")).forEach { pair ->
                                    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                                        pair.forEach { (src, lbl) ->
                                            CompactChip(
                                                text = lbl,
                                                selected = snap.theatre.known && snap.theatre.source.equals(src, true),
                                                accent = p.warm,
                                                enabled = reachable,
                                                onClick = { onTheatreSource(src) },
                                                modifier = Modifier.weight(1f),
                                            )
                                        }
                                    }
                                }
                            }
                        }

                        // Timers (tap card to open full timers sheet)
                        val anyRinging = snap.timers.any { it.ringing }
                        val timerStatus = resolveTileStatus(reachable, snap.timersKnown && snap.timers.isNotEmpty(), ui.timerFeedback)
                        RowletTile(
                            title = "Timers",
                            icon = Icons.Rounded.Timer,
                            status = timerStatus,
                            accent = p.warm,
                            cornerRadius = cardRadius,
                            elevatedSurface = elevated,
                            feedback = ui.timerFeedback,
                            modifier = Modifier
                                .weight(0.7f)
                                .semantics { contentDescription = "Timers. Tap to manage all timers."; role = Role.Button }
                                .clickable { showTimersSheet = true },
                            headerTrailing = {
                                Box(
                                    modifier = Modifier
                                        .clip(RoundedCornerShape(10.dp))
                                        .background(if (p.isDark) Color(0x28FFFFFF) else Color(0x14000000))
                                        .semantics { contentDescription = "Add 5 minute timer"; role = Role.Button }
                                        .clickable(enabled = reachable) {
                                            haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                            onAddTimer(300, "Timer")
                                        }
                                        .padding(horizontal = 9.dp, vertical = 4.dp),
                                    contentAlignment = Alignment.Center,
                                ) {
                                    Text("+5m", style = MaterialTheme.typography.labelSmall.copy(fontWeight = FontWeight.Bold), color = if (reachable) p.warm else p.textMuted)
                                }
                            },
                        ) {
                            if (!snap.timersKnown) {
                                Text("Not known", style = MaterialTheme.typography.titleMedium, color = p.textMuted)
                            } else if (snap.timers.isEmpty()) {
                                Text("None running", style = MaterialTheme.typography.bodyMedium, color = p.textMuted)
                            } else {
                                val first = snap.timers.first()
                                var tickOffset by remember(first.id, first.remainingSec) { mutableIntStateOf(0) }
                                LaunchedEffect(first.id, first.remainingSec, reachable, first.ringing) {
                                    while (reachable && !first.ringing && (first.remainingSec - tickOffset) > 0) {
                                        delay(1000L)
                                        tickOffset++
                                    }
                                }
                                val displaySec = (first.remainingSec - tickOffset).coerceAtLeast(0)
                                Row(
                                    modifier = Modifier.fillMaxWidth(),
                                    verticalAlignment = Alignment.CenterVertically,
                                    horizontalArrangement = Arrangement.SpaceBetween,
                                ) {
                                    Column(modifier = Modifier.weight(1f)) {
                                        Text(
                                            text = if (anyRinging) "Ringing" else FormatTimer(displaySec),
                                            style = MaterialTheme.typography.headlineMedium,
                                            color = if (reachable) p.warm else p.textMuted,
                                            maxLines = 1,
                                        )
                                        Text(
                                            text = first.displayName + if (snap.timers.size > 1) " (+${snap.timers.size - 1})" else "",
                                            style = MaterialTheme.typography.bodySmall,
                                            color = if (reachable) p.textSecondary else p.textMuted,
                                            maxLines = 1,
                                            overflow = TextOverflow.Ellipsis,
                                        )
                                    }
                                    Box(
                                        modifier = Modifier
                                            .size(36.dp)
                                            .clip(CircleShape)
                                            .background(if (p.isDark) Color(0x28FFFFFF) else Color(0x14000000))
                                            .semantics { contentDescription = if (first.ringing) "Stop alarm" else "Cancel timer"; role = Role.Button }
                                            .clickable(enabled = reachable) {
                                                haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                                onCancelTimer(first.id)
                                            },
                                        contentAlignment = Alignment.Center,
                                    ) {
                                        Icon(Icons.Rounded.Close, contentDescription = null, tint = p.textSecondary, modifier = Modifier.size(16.dp))
                                    }
                                }
                            }
                        }
                    }
                }

                // ------------------------------------------------ 3. MUSIC ON MAC
                val musicAccent = if (snap.music.known && snap.music.playing) p.cool else p.off
                val musicStatus = resolveTileStatus(reachable, snap.music.known && snap.music.playing, ui.musicFeedback)
                RowletTile(
                    title = "Music",
                    icon = Icons.Rounded.MusicNote,
                    status = musicStatus,
                    accent = musicAccent,
                    cornerRadius = cardRadius,
                    elevatedSurface = elevated,
                    feedback = ui.musicFeedback,
                ) {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.SpaceBetween,
                    ) {
                        Column(modifier = Modifier.weight(1f)) {
                            val rawTitle = if (snap.music.known) snap.music.title.trim() else ""
                            val titleParts = rawTitle.split("|").map { it.trim('|', ' ') }.filter { it.isNotBlank() }
                            val mainTitle = when {
                                !snap.music.known -> "Not known"
                                titleParts.isNotEmpty() -> titleParts[0]
                                else -> "Nothing playing"
                            }
                            val subTitle = when {
                                !snap.music.known -> "Waiting for Mac"
                                titleParts.size > 1 -> titleParts.drop(1).joinToString(" · ")
                                snap.music.playing -> "Playing on Mac"
                                else -> "Paused"
                            }
                            Text(
                                text = mainTitle,
                                style = MaterialTheme.typography.titleMedium,
                                color = if (snap.music.known && reachable) p.textPrimary else p.textMuted,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis,
                            )
                            Text(
                                text = subTitle,
                                style = MaterialTheme.typography.bodySmall,
                                color = p.textMuted,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis,
                            )
                        }
                        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                            Box(
                                modifier = Modifier
                                    .size(44.dp)
                                    .clip(CircleShape)
                                    .semantics { contentDescription = "Previous song"; role = Role.Button }
                                    .clickable(enabled = reachable) {
                                        haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                        onMusicPrev()
                                    },
                                contentAlignment = Alignment.Center,
                            ) {
                                Icon(Icons.Rounded.SkipPrevious, contentDescription = null, tint = if (reachable) p.textPrimary else p.textMuted, modifier = Modifier.size(22.dp))
                            }
                            Box(
                                modifier = Modifier
                                    .size(46.dp)
                                    .clip(CircleShape)
                                    .background(if (snap.music.known && snap.music.playing && reachable) p.cool.copy(alpha = 0.24f) else if (p.isDark) Color(0x28FFFFFF) else Color(0x14000000))
                                    .semantics {
                                        contentDescription = if (snap.music.playing) "Pause music" else "Play music"
                                        role = Role.Button
                                    }
                                    .clickable(enabled = reachable) {
                                        haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                                        onMusicToggle()
                                    },
                                contentAlignment = Alignment.Center,
                            ) {
                                Icon(
                                    imageVector = if (snap.music.playing) Icons.Rounded.Pause else Icons.Rounded.PlayArrow,
                                    contentDescription = null,
                                    tint = if (snap.music.known && snap.music.playing && reachable) p.cool else p.textPrimary,
                                    modifier = Modifier.size(24.dp),
                                )
                            }
                            Box(
                                modifier = Modifier
                                    .size(44.dp)
                                    .clip(CircleShape)
                                    .semantics { contentDescription = "Next song"; role = Role.Button }
                                    .clickable(enabled = reachable) {
                                        haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                        onMusicNext()
                                    },
                                contentAlignment = Alignment.Center,
                            ) {
                                Icon(Icons.Rounded.SkipNext, contentDescription = null, tint = if (reachable) p.textPrimary else p.textMuted, modifier = Modifier.size(22.dp))
                            }
                        }
                    }
                    if (snap.music.known) {
                        var localVol by remember(snap.music.volume) { mutableStateOf(snap.music.volume.toFloat()) }
                        Spacer(Modifier.height(4.dp))
                        SlimSlider(
                            value = localVol,
                            enabled = reachable,
                            accent = musicAccent,
                            onValueChange = { localVol = it },
                            onValueChangeFinished = {
                                haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                onMusicVolume(localVol.toInt())
                            },
                        )
                    }
                }

                // ------------------------------------------------ 4. ROWLET ITSELF
                val rowletStatus = resolveTileStatus(reachable, snap.muted != true, ui.rowletFeedback)
                RowletTile(
                    title = "Rowlet",
                    icon = Icons.AutoMirrored.Rounded.VolumeUp,
                    status = rowletStatus,
                    accent = if (snap.muted == true) p.warm else p.cool,
                    cornerRadius = cardRadius,
                    tintWhenOn = false,
                    elevatedSurface = elevated,
                    feedback = ui.rowletFeedback,
                ) {
                    var localRowletVol by remember(snap.volume) { mutableStateOf(snap.volume.coerceIn(10, 100).toFloat()) }
                    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                        SlimSlider(
                            value = localRowletVol,
                            valueRange = 10f..100f,
                            enabled = reachable,
                            accent = p.cool,
                            onValueChange = { localRowletVol = it },
                            onValueChangeFinished = {
                                haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                onRowletVolume(localRowletVol.toInt())
                            },
                            modifier = Modifier.weight(1f),
                        )
                        val micOff = snap.muted == true
                        CompactChip(
                            text = when (snap.muted) {
                                true -> "Mics off"
                                false -> "Mics on"
                                null -> "Mics"
                            },
                            selected = micOff,
                            accent = p.warm,
                            enabled = reachable,
                            onClick = onToggleMic,
                        )
                        CompactChip(
                            text = if (ui.speakAloud) "Room voice" else "Silent",
                            selected = ui.speakAloud,
                            accent = p.cool,
                            enabled = reachable,
                            onClick = onToggleSpeakAloud,
                        )
                    }
                }
            }

            RowletBottomBar(
                selected = "Remote",
                onOpenRowlet = onOpenRowlet,
                onOpenRemote = {},
                onOpenTalks = onOpenTalks,
                onOpenInside = onOpenInside,
                onOpenCheckup = onOpenCheckup,
            )
        }
    }

    // Sleek Ask / Talk Bottom Sheet
    if (showAskSheet) {
        val sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true)
        var askInput by remember { mutableStateOf("") }
        ModalBottomSheet(
            onDismissRequest = { showAskSheet = false },
            sheetState = sheetState,
            containerColor = p.surface,
        ) {
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .imePadding()
                    .padding(horizontal = 16.dp, vertical = 8.dp),
                verticalArrangement = Arrangement.spacedBy(12.dp),
            ) {
                Text("Ask Rowlet", style = MaterialTheme.typography.headlineMedium, color = p.textPrimary)
                if (ui.askReply.isNotBlank()) {
                    Text(ui.askReply, style = MaterialTheme.typography.bodyMedium, color = p.cool)
                }
                ui.askError?.let {
                    Text(it, style = MaterialTheme.typography.bodySmall, color = p.error)
                }
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .heightIn(min = 52.dp)
                        .clip(RoundedCornerShape(16.dp))
                        .background(p.bg)
                        .padding(start = 14.dp, end = 6.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Box(modifier = Modifier.weight(1f)) {
                        if (askInput.isEmpty()) {
                            Text("Write a wish for Rowlet…", style = MaterialTheme.typography.bodyMedium, color = p.textMuted)
                        }
                        BasicTextField(
                            value = askInput,
                            onValueChange = { askInput = it },
                            singleLine = true,
                            textStyle = MaterialTheme.typography.bodyMedium.copy(color = p.textPrimary),
                            cursorBrush = SolidColor(p.cool),
                            keyboardOptions = KeyboardOptions(imeAction = ImeAction.Send),
                            keyboardActions = KeyboardActions(
                                onSend = {
                                    if (askInput.isNotBlank()) {
                                        onAskSubmit(askInput.trim())
                                        askInput = ""
                                    }
                                }
                            ),
                            modifier = Modifier.fillMaxWidth(),
                        )
                    }
                    Box(
                        modifier = Modifier
                            .size(42.dp)
                            .clip(CircleShape)
                            .background(p.cool.copy(alpha = 0.18f))
                            .clickable {
                                showAskSheet = false
                                onVoiceAsk()
                            },
                        contentAlignment = Alignment.Center,
                    ) {
                        Icon(Icons.Rounded.Mic, contentDescription = "Speak", tint = p.cool, modifier = Modifier.size(20.dp))
                    }
                    Spacer(Modifier.width(6.dp))
                    Box(
                        modifier = Modifier
                            .size(42.dp)
                            .clip(CircleShape)
                            .background(if (askInput.isNotBlank()) p.cool else p.surfaceElevated)
                            .clickable(enabled = askInput.isNotBlank() && !ui.askBusy) {
                                onAskSubmit(askInput.trim())
                                askInput = ""
                            },
                        contentAlignment = Alignment.Center,
                    ) {
                        if (ui.askBusy) {
                            CircularProgressIndicator(modifier = Modifier.size(16.dp), strokeWidth = 2.dp, color = p.textPrimary)
                        } else {
                            Icon(Icons.Rounded.ArrowUpward, contentDescription = "Send", tint = if (askInput.isNotBlank()) p.bg else p.textMuted)
                        }
                    }
                }
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .horizontalScroll(rememberScrollState()),
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    listOf("Weather?", "AC 24°", "Pause music", "AC off").forEach { chip ->
                        CompactChip(
                            text = chip,
                            selected = false,
                            accent = p.cool,
                            enabled = reachable && !ui.askBusy,
                            onClick = {
                                val prompt = when (chip) {
                                    "Weather?" -> "What is the weather?"
                                    "AC 24°" -> "Set the AC to 24 degrees"
                                    "AC off" -> "Turn off the AC"
                                    else -> chip
                                }
                                onAskSubmit(prompt)
                            },
                        )
                    }
                }
                Spacer(Modifier.height(16.dp))
            }
        }
    }

    // Part 1: Full Timers Bottom Sheet (independent edit/rename/delete/stop/new timer)
    if (showTimersSheet) {
        TimersSheet(
            timers = snap.timers,
            reachable = reachable,
            onDismiss = { showTimersSheet = false },
            onAdd = onAddTimerFull,
            onEdit = onEditTimer,
            onCancel = onCancelTimer,
            onCancelAll = onCancelAllTimers,
        )
    }

    // Part 2: Honest Devices confirmation dialog ("Is it on?")
    confirmDeviceDialog?.let { dev ->
        val niceName = if (dev == "AC") "Air conditioner" else "Home theatre"
        AlertDialog(
            onDismissRequest = { confirmDeviceDialog = null },
            containerColor = p.surface,
            title = { Text(niceName, color = p.textPrimary) },
            text = { Text("Is it on?", style = MaterialTheme.typography.bodyLarge, color = p.textSecondary) },
            confirmButton = {
                TextButton(onClick = {
                    confirmDeviceDialog = null
                    onConfirmDeviceState(dev, true)
                }) {
                    Text("Yes, on", color = p.cool)
                }
            },
            dismissButton = {
                Row {
                    TextButton(onClick = { confirmDeviceDialog = null }) {
                        Text("Cancel", color = p.textMuted)
                    }
                    TextButton(onClick = {
                        confirmDeviceDialog = null
                        onConfirmDeviceState(dev, false)
                    }) {
                        Text("No, off", color = p.warm)
                    }
                }
            },
        )
    }
}

private fun isDeviceUnsure(sure: String): Boolean {
    val s = sure.trim().lowercase()
    return s == "not sure" || s == "unsure" || s == "unknown"
}

@Composable
private fun UnsureBadge(
    contentDescription: String,
    accent: Color,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
) {
    Box(
        modifier = modifier
            .size(26.dp)
            .clip(CircleShape)
            .background(accent.copy(alpha = 0.22f))
            .semantics { this.contentDescription = contentDescription; role = Role.Button }
            .clickable { onClick() },
        contentAlignment = Alignment.Center,
    ) {
        Text(
            text = "?",
            style = MaterialTheme.typography.labelMedium.copy(fontWeight = FontWeight.Bold),
            color = accent,
        )
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun TimersSheet(
    timers: List<home.rowlet.app.data.TimerItem>,
    reachable: Boolean,
    onDismiss: () -> Unit,
    onAdd: (seconds: Int, name: String, device: String, goal: String) -> Unit,
    onEdit: (id: Int, jsonPatch: String) -> Unit,
    onCancel: (id: Int) -> Unit,
    onCancelAll: () -> Unit,
) {
    val p = LocalRowletPalette.current
    val haptic = LocalHapticFeedback.current
    val sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true)
    var selectedId by remember { mutableStateOf<Int?>(null) }
    var renameText by remember { mutableStateOf("") }
    var showNewForm by remember { mutableStateOf(timers.isEmpty()) }
    var newMinutes by remember { mutableStateOf("10") }
    var newName by remember { mutableStateOf("") }
    var newActionIdx by remember { mutableIntStateOf(0) }
    val actionOptions = listOf(
        Triple("Rings", "", ""),
        Triple("AC off", "AC", "off"),
        Triple("AC on", "AC", "on"),
        Triple("Theatre off", "THEATRE", "off"),
        Triple("Music pause", "MUSIC", "pause"),
    )

    ModalBottomSheet(
        onDismissRequest = onDismiss,
        sheetState = sheetState,
        containerColor = p.surface,
    ) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .imePadding()
                .verticalScroll(rememberScrollState())
                .padding(horizontal = 16.dp, vertical = 8.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text("Timers", style = MaterialTheme.typography.headlineMedium, color = p.textPrimary)
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    if (timers.size > 1) {
                        CompactChip(
                            text = "Cancel all",
                            selected = false,
                            accent = p.error,
                            enabled = reachable,
                            onClick = { onCancelAll() },
                        )
                    }
                    CompactChip(
                        text = if (showNewForm) "Hide new" else "New timer",
                        selected = showNewForm,
                        accent = p.cool,
                        enabled = reachable,
                        onClick = { showNewForm = !showNewForm },
                    )
                }
            }

            if (timers.isEmpty()) {
                Text("No timers running.", style = MaterialTheme.typography.bodyMedium, color = p.textMuted)
            }

            timers.forEach { t ->
                var tickOffset by remember(t.id, t.remainingSec) { mutableIntStateOf(0) }
                LaunchedEffect(t.id, t.remainingSec, reachable, t.ringing) {
                    while (reachable && !t.ringing && (t.remainingSec - tickOffset) > 0) {
                        delay(1000L)
                        tickOffset++
                    }
                }
                val remSec = (t.remainingSec - tickOffset).coerceAtLeast(0)
                val expanded = selectedId == t.id

                Surface(
                    shape = RoundedCornerShape(16.dp),
                    color = if (t.ringing) p.warm.copy(alpha = 0.20f) else p.bg,
                    modifier = Modifier
                        .fillMaxWidth()
                        .clickable {
                            if (!t.ringing) {
                                if (expanded) {
                                    selectedId = null
                                } else {
                                    selectedId = t.id
                                    renameText = t.displayName
                                }
                            }
                        },
                ) {
                    Column(
                        modifier = Modifier.padding(12.dp),
                        verticalArrangement = Arrangement.spacedBy(8.dp),
                    ) {
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.SpaceBetween,
                        ) {
                            Column(modifier = Modifier.weight(1f)) {
                                Text(
                                    text = t.displayName,
                                    style = MaterialTheme.typography.titleMedium.copy(fontWeight = FontWeight.SemiBold),
                                    color = p.textPrimary,
                                    maxLines = 1,
                                    overflow = TextOverflow.Ellipsis,
                                )
                                Text(
                                    text = t.actionSummary,
                                    style = MaterialTheme.typography.bodySmall,
                                    color = if (t.ringing) p.warm else p.textSecondary,
                                    maxLines = 2,
                                    overflow = TextOverflow.Ellipsis,
                                )
                            }
                            Spacer(Modifier.width(10.dp))
                            Text(
                                text = if (t.ringing) "RINGING" else FormatTimer(remSec),
                                style = MaterialTheme.typography.titleLarge.copy(fontWeight = FontWeight.Bold),
                                color = if (t.ringing) p.warm else p.cool,
                                maxLines = 1,
                            )
                        }

                        if (t.ringing) {
                            Button(
                                onClick = {
                                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                                    onCancel(t.id)
                                },
                                enabled = reachable,
                                colors = ButtonDefaults.buttonColors(containerColor = p.warm, contentColor = p.bg),
                                shape = RoundedCornerShape(14.dp),
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .height(56.dp),
                            ) {
                                Text("Stop", style = MaterialTheme.typography.titleMedium.copy(fontWeight = FontWeight.Bold))
                            }
                        } else if (expanded) {
                            Row(
                                modifier = Modifier.fillMaxWidth(),
                                horizontalArrangement = Arrangement.spacedBy(5.dp),
                            ) {
                                listOf(-600 to "-10m", -300 to "-5m", -60 to "-1m", 60 to "+1m", 300 to "+5m", 600 to "+10m").forEach { (delta, lbl) ->
                                    CompactChip(
                                        text = lbl,
                                        selected = false,
                                        accent = if (delta > 0) p.cool else p.warm,
                                        enabled = reachable,
                                        onClick = { onEdit(t.id, """{"delta_seconds":$delta}""") },
                                        modifier = Modifier.weight(1f),
                                    )
                                }
                            }
                            Row(
                                modifier = Modifier.fillMaxWidth(),
                                verticalAlignment = Alignment.CenterVertically,
                                horizontalArrangement = Arrangement.spacedBy(8.dp),
                            ) {
                                OutlinedTextField(
                                    value = renameText,
                                    onValueChange = { renameText = it },
                                    singleLine = true,
                                    label = { Text("Rename") },
                                    modifier = Modifier.weight(1f),
                                )
                                CompactChip(
                                    text = "Save",
                                    selected = true,
                                    accent = p.cool,
                                    enabled = reachable && renameText.isNotBlank(),
                                    onClick = {
                                        val esc = renameText.trim().replace("\\", "\\\\").replace("\"", "\\\"")
                                        onEdit(t.id, """{"new_label":"$esc"}""")
                                        selectedId = null
                                    },
                                )
                            }
                            Row(
                                modifier = Modifier.fillMaxWidth(),
                                horizontalArrangement = Arrangement.End,
                            ) {
                                CompactChip(
                                    text = "Delete timer",
                                    selected = true,
                                    accent = p.error,
                                    enabled = reachable,
                                    onClick = {
                                        onCancel(t.id)
                                        selectedId = null
                                    },
                                )
                            }
                        }
                    }
                }
            }

            if (showNewForm) {
                Surface(
                    shape = RoundedCornerShape(16.dp),
                    color = p.bg,
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Column(
                        modifier = Modifier.padding(12.dp),
                        verticalArrangement = Arrangement.spacedBy(8.dp),
                    ) {
                        Text("New timer", style = MaterialTheme.typography.titleMedium, color = p.textPrimary)
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(5.dp),
                        ) {
                            listOf("1", "5", "10", "15", "30", "60").forEach { m ->
                                CompactChip(
                                    text = if (m == "60") "1h" else "${m}m",
                                    selected = newMinutes == m,
                                    accent = p.cool,
                                    enabled = reachable,
                                    onClick = { newMinutes = m },
                                    modifier = Modifier.weight(1f),
                                )
                            }
                        }
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(8.dp),
                        ) {
                            OutlinedTextField(
                                value = newMinutes,
                                onValueChange = { newMinutes = it.filter { ch -> ch.isDigit() }.take(4) },
                                singleLine = true,
                                label = { Text("Min") },
                                modifier = Modifier.width(86.dp),
                            )
                            OutlinedTextField(
                                value = newName,
                                onValueChange = { newName = it },
                                singleLine = true,
                                label = { Text("Name (optional)") },
                                modifier = Modifier.weight(1f),
                            )
                        }
                        Text("What happens", style = MaterialTheme.typography.labelSmall, color = p.textMuted)
                        Row(
                            modifier = Modifier
                                .fillMaxWidth()
                                .horizontalScroll(rememberScrollState()),
                            horizontalArrangement = Arrangement.spacedBy(6.dp),
                        ) {
                            actionOptions.forEachIndexed { idx, (lbl, _, _) ->
                                CompactChip(
                                    text = lbl,
                                    selected = newActionIdx == idx,
                                    accent = p.warm,
                                    enabled = reachable,
                                    onClick = { newActionIdx = idx },
                                )
                            }
                        }
                        Button(
                            onClick = {
                                val mins = newMinutes.toIntOrNull()?.coerceAtLeast(1) ?: return@Button
                                val (_, dev, goal) = actionOptions[newActionIdx]
                                onAdd(mins * 60, newName.trim(), dev, goal)
                                newName = ""
                                showNewForm = false
                            },
                            enabled = reachable && (newMinutes.toIntOrNull() ?: 0) >= 1,
                            colors = ButtonDefaults.buttonColors(containerColor = p.cool, contentColor = p.bg),
                            shape = RoundedCornerShape(14.dp),
                            modifier = Modifier
                                .fillMaxWidth()
                                .height(48.dp),
                        ) {
                            Text("Start timer")
                        }
                    }
                }
            }

            Spacer(Modifier.height(16.dp))
        }
    }
}

@Composable
private fun NavBarItem(
    icon: ImageVector,
    label: String,
    selected: Boolean,
    onClick: () -> Unit,
) {
    val p = LocalRowletPalette.current
    Column(
        modifier = Modifier
            .clip(RoundedCornerShape(14.dp))
            .clickable { onClick() }
            .padding(horizontal = 10.dp, vertical = 6.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Icon(
            imageVector = icon,
            contentDescription = label,
            tint = if (selected) p.cool else p.textMuted,
            modifier = Modifier.size(22.dp),
        )
        Spacer(Modifier.height(2.dp))
        Text(
            text = label,
            style = MaterialTheme.typography.labelSmall.copy(
                fontWeight = if (selected) FontWeight.Bold else FontWeight.Medium,
            ),
            color = if (selected) p.cool else p.textMuted,
            maxLines = 1,
        )
    }
}
