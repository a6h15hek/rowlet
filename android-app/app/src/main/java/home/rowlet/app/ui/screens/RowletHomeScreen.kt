package home.rowlet.app.ui.screens

import android.content.res.Configuration
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.spring
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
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
import androidx.compose.material.icons.rounded.ArrowUpward
import androidx.compose.material.icons.rounded.AutoAwesome
import androidx.compose.material.icons.rounded.CameraAlt
import androidx.compose.material.icons.rounded.Close
import androidx.compose.material.icons.rounded.NotificationsActive
import androidx.compose.material.icons.rounded.Computer
import androidx.compose.material.icons.rounded.Face
import androidx.compose.material.icons.rounded.HealthAndSafety
import androidx.compose.material.icons.rounded.History
import androidx.compose.material.icons.rounded.Insights
import androidx.compose.material.icons.rounded.Keyboard
import androidx.compose.material.icons.rounded.Mic
import androidx.compose.material.icons.rounded.Settings
import androidx.compose.material.icons.rounded.Tune
import androidx.compose.material.icons.rounded.Wifi
import androidx.compose.material.icons.rounded.WifiOff
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.rememberModalBottomSheetState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.hapticfeedback.HapticFeedbackType
import androidx.compose.ui.input.pointer.pointerInput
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
import home.rowlet.app.ui.face.RowletFaceView
import home.rowlet.app.ui.theme.LocalRowletPalette
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import kotlin.math.hypot

/**
 * Page 1 ("Rowlet"): face, answer model selector, Mac worker selector (Gemini/Claude),
 * honest limits (Rowlet's own models without invented % + Mac Gemini 5h/weekly bars),
 * and a thumb-reachable press-and-hold mic button with live voice level & slide-to-cancel.
 */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun RowletHomeScreen(
    ui: AppUiState,
    holdListening: Boolean,
    holdPartial: String,
    holdLevel: Float,
    speakOnPhone: Boolean,
    phoneRinging: Boolean = false,
    onStopRinging: () -> Unit = {},
    onCameraAsk: () -> Unit = {},
    onToggleSpeakOnPhone: () -> Unit,
    onSelectModel: (String) -> Unit,
    onSwitchMacWorker: (String) -> Unit,
    onHoldStart: () -> Unit,
    onHoldEnd: () -> Unit,
    onHoldCancel: () -> Unit,
    onAskSubmit: (String) -> Unit,
    onOpenRemote: () -> Unit,
    onOpenTalks: () -> Unit,
    onOpenInside: () -> Unit,
    onOpenCheckup: () -> Unit,
    onOpenSettings: () -> Unit,
) {
    val p = LocalRowletPalette.current
    val haptic = LocalHapticFeedback.current
    val snap = ui.snapshot
    val reachable = snap.linkMode != LinkMode.UNREACHABLE
    val fontScale = LocalDensity.current.fontScale
    val isLandscape = LocalConfiguration.current.orientation == Configuration.ORIENTATION_LANDSCAPE

    var showTypeSheet by remember { mutableStateOf(false) }
    var slideCancelled by remember { mutableStateOf(false) }

    val statusWords = when (snap.linkMode) {
        LinkMode.HOME -> "At home"
        LinkMode.INTERNET -> "Over the internet"
        LinkMode.UNREACHABLE -> "Not reachable since ${snap.unreachableSince.ifBlank { "now" }}"
    }
    val faceSubtitle = when {
        holdListening && slideCancelled -> "Release to cancel"
        holdListening && holdPartial.isNotBlank() -> holdPartial
        holdListening -> "Listening… slide away to cancel"
        !reachable -> "Not reachable since ${snap.unreachableSince.ifBlank { "now" }}"
        ui.askBusy -> "Thinking…"
        ui.askReply.isNotBlank() -> ui.askReply
        snap.lastSaid.isNotBlank() -> snap.lastSaid
        else -> snap.mood.replaceFirstChar { it.uppercase() }
    }
    val glowColor = when {
        holdListening && slideCancelled -> p.warm
        holdListening -> p.cool
        !reachable -> p.off
        snap.mac.worker == "claude" -> p.warm
        else -> p.cool
    }

    val pulseScale by animateFloatAsState(
        targetValue = if (holdListening && !slideCancelled) 1.0f + holdLevel * 0.42f else 1.0f,
        animationSpec = spring(dampingRatio = 0.65f, stiffness = 350f),
        label = "micPulse",
    )

    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(p.bg),
    ) {
        Canvas(
            modifier = Modifier
                .fillMaxWidth()
                .height(260.dp),
        ) {
            drawRect(
                brush = Brush.radialGradient(
                    colors = listOf(
                        glowColor.copy(alpha = if (p.isDark) 0.22f else 0.14f),
                        Color.Transparent,
                    ),
                    center = Offset(size.width / 2f, size.height * 0.56f),
                    radius = size.width * 0.66f,
                )
            )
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
                verticalArrangement = Arrangement.spacedBy(9.dp),
            ) {
                // Quiet top strip
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(top = 6.dp, start = 2.dp),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.SpaceBetween,
                ) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Icon(
                            imageVector = if (reachable) Icons.Rounded.Wifi else Icons.Rounded.WifiOff,
                            contentDescription = null,
                            tint = when (snap.linkMode) {
                                LinkMode.HOME -> p.cool
                                LinkMode.INTERNET -> p.warm
                                LinkMode.UNREACHABLE -> p.textMuted
                            },
                            modifier = Modifier.size(14.dp),
                        )
                        Spacer(Modifier.width(6.dp))
                        Text(
                            text = statusWords,
                            style = MaterialTheme.typography.bodySmall.copy(fontWeight = FontWeight.SemiBold),
                            color = if (reachable) p.textSecondary else p.textMuted,
                        )
                    }
                    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                        Box(
                            modifier = Modifier
                                .clip(RoundedCornerShape(99.dp))
                                .background(if (speakOnPhone) p.cool.copy(alpha = 0.20f) else p.surface)
                                .semantics {
                                    contentDescription = if (speakOnPhone) "Speak reply on phone on" else "Speak reply on phone off"
                                    role = Role.Switch
                                }
                                .clickable {
                                    haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                    onToggleSpeakOnPhone()
                                }
                                .padding(horizontal = 10.dp, vertical = 6.dp),
                        ) {
                            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                                Icon(
                                    imageVector = if (speakOnPhone) Icons.AutoMirrored.Rounded.VolumeUp else Icons.AutoMirrored.Rounded.VolumeOff,
                                    contentDescription = null,
                                    tint = if (speakOnPhone) p.cool else p.textMuted,
                                    modifier = Modifier.size(14.dp),
                                )
                                Text(
                                    text = if (speakOnPhone) "Phone voice" else "Silent",
                                    style = MaterialTheme.typography.labelSmall.copy(fontWeight = FontWeight.SemiBold),
                                    color = if (speakOnPhone) p.cool else p.textMuted,
                                )
                            }
                        }
                        Box(
                            modifier = Modifier
                                .size(38.dp)
                                .clip(CircleShape)
                                .semantics { contentDescription = "Settings"; role = Role.Button }
                                .clickable { onOpenSettings() },
                            contentAlignment = Alignment.Center,
                        ) {
                            Icon(Icons.Rounded.Settings, contentDescription = null, tint = p.textSecondary, modifier = Modifier.size(20.dp))
                        }
                    }
                }

                // Live Rowlet Face (full width, 2:1)
                Column(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalAlignment = Alignment.CenterHorizontally,
                ) {
                    Box(
                        modifier = Modifier
                            .fillMaxWidth()
                            .height(176.dp)
                            .clipToBounds(),
                        contentAlignment = Alignment.Center,
                    ) {
                        RowletFaceView(
                            faceSnapshot = snap.faceSnapshot,
                            snapshotSeq = snap.faceSeq,
                            mood = when {
                                holdListening -> "listen"
                                ui.askBusy -> "think"
                                else -> snap.mood
                            },
                            phase = when {
                                holdListening -> 1
                                ui.askBusy -> 2
                                else -> snap.phase
                            },
                            eyeColor = p.eye,
                            opacity = if (!reachable) 0.45f else 1f,
                            modifier = Modifier.height(172.dp),
                            onTap = { haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove) },
                        )
                    }
                    Spacer(Modifier.height(4.dp))
                    Row(
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(8.dp),
                        modifier = Modifier.padding(horizontal = 12.dp),
                    ) {
                        Text(
                            text = faceSubtitle,
                            style = MaterialTheme.typography.bodyMedium,
                            color = when {
                                holdListening && slideCancelled -> p.warm
                                holdListening -> p.cool
                                !reachable -> p.textMuted
                                else -> p.textSecondary
                            },
                            textAlign = TextAlign.Center,
                            maxLines = 2,
                            overflow = TextOverflow.Ellipsis,
                        )
                        if (!reachable) {
                            CompactChip(text = "Check-up", selected = false, accent = p.off, onClick = onOpenCheckup)
                        }
                    }
                }

                // 1. Answers with (model switch)
                val activeChoice = if (snap.answers.known) snap.answers.choice.lowercase() else "auto"
                val activeNowLabel = when {
                    snap.answers.known && snap.answers.now.isNotBlank() -> prettyModelTag(snap.answers.now)
                    snap.model.isNotBlank() -> snap.model
                    else -> "Not known yet"
                }
                Surface(
                    shape = RoundedCornerShape(20.dp),
                    color = p.surface,
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Column(
                        modifier = Modifier.padding(horizontal = 14.dp, vertical = 11.dp),
                        verticalArrangement = Arrangement.spacedBy(8.dp),
                    ) {
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.SpaceBetween,
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                                Icon(Icons.Rounded.AutoAwesome, contentDescription = null, tint = p.cool, modifier = Modifier.size(16.dp))
                                Text("Answers with", style = MaterialTheme.typography.titleSmall.copy(fontWeight = FontWeight.SemiBold), color = p.textPrimary)
                            }
                            Text(activeNowLabel, style = MaterialTheme.typography.labelMedium, color = p.cool, maxLines = 1)
                        }
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(6.dp),
                        ) {
                            listOf(
                                "auto" to "Auto",
                                "gemini-4-live" to "4-LIVE",
                                "gemini-3.8-live" to "3.8-LIVE",
                                "gemini-3.1-flash-live-preview" to "3.1-LIVE",
                            ).forEach { (cmdArg, label) ->
                                val selected = activeChoice == cmdArg ||
                                    (snap.answers.known && snap.answers.choice.equals(label, ignoreCase = true))
                                CompactChip(
                                    text = label,
                                    selected = selected,
                                    accent = p.cool,
                                    enabled = reachable,
                                    onClick = { onSelectModel(cmdArg) },
                                    modifier = Modifier.weight(1f),
                                )
                            }
                        }
                    }
                }

                // 2. On the Mac works (Gemini / Claude)
                val macWorker = snap.mac.worker.lowercase()
                val macStatusText = when {
                    !snap.mac.known -> "Not known yet"
                    !snap.mac.online -> "Mac offline"
                    snap.mac.step.isNotBlank() -> snap.mac.step
                    snap.mac.busy -> "Working…"
                    else -> "Online and ready"
                }
                Surface(
                    shape = RoundedCornerShape(20.dp),
                    color = p.surface,
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Column(
                        modifier = Modifier.padding(horizontal = 14.dp, vertical = 11.dp),
                        verticalArrangement = Arrangement.spacedBy(8.dp),
                    ) {
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.SpaceBetween,
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                                Icon(Icons.Rounded.Computer, contentDescription = null, tint = if (macWorker == "claude") p.warm else p.cool, modifier = Modifier.size(16.dp))
                                Text("On the Mac works", style = MaterialTheme.typography.titleSmall.copy(fontWeight = FontWeight.SemiBold), color = p.textPrimary)
                            }
                            Text(
                                text = when (macWorker) {
                                    "gemini" -> "Gemini"
                                    "claude" -> "Claude"
                                    else -> if (snap.mac.online) "Ready" else "Not known"
                                },
                                style = MaterialTheme.typography.labelMedium,
                                color = if (macWorker == "claude") p.warm else p.textSecondary,
                                maxLines = 1,
                            )
                        }
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(8.dp),
                        ) {
                            CompactChip(
                                text = "Gemini",
                                selected = macWorker == "gemini",
                                accent = p.cool,
                                enabled = reachable,
                                onClick = { onSwitchMacWorker("Gemini") },
                                modifier = Modifier.weight(1f),
                            )
                            CompactChip(
                                text = "Claude",
                                selected = macWorker == "claude",
                                accent = p.warm,
                                enabled = reachable,
                                onClick = { onSwitchMacWorker("Claude") },
                                modifier = Modifier.weight(1f),
                            )
                        }
                        Text(
                            text = macStatusText,
                            style = MaterialTheme.typography.bodySmall,
                            color = p.textMuted,
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis,
                        )
                    }
                }

                // 3. Limits left (Rowlet's own honest status + Mac Gemini 5h/weekly bars)
                Surface(
                    shape = RoundedCornerShape(20.dp),
                    color = p.surface,
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Column(
                        modifier = Modifier.padding(horizontal = 14.dp, vertical = 11.dp),
                        verticalArrangement = Arrangement.spacedBy(8.dp),
                    ) {
                        Text("Limits left", style = MaterialTheme.typography.titleSmall.copy(fontWeight = FontWeight.SemiBold), color = p.textPrimary)

                        // (a) Rowlet answering models — NO invented percentage!
                        Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
                            Text("Rowlet answers", style = MaterialTheme.typography.labelSmall, color = p.textMuted)
                            if (!snap.answers.known || snap.answers.models.isEmpty()) {
                                Text("Not known yet", style = MaterialTheme.typography.bodySmall, color = p.textMuted)
                            } else {
                                snap.answers.models.forEach { m ->
                                    Row(
                                        modifier = Modifier.fillMaxWidth(),
                                        horizontalArrangement = Arrangement.SpaceBetween,
                                        verticalAlignment = Alignment.CenterVertically,
                                    ) {
                                        Text(m.tag, style = MaterialTheme.typography.bodySmall.copy(fontWeight = FontWeight.SemiBold), color = p.textPrimary)
                                        val restText = if (m.free) {
                                            "free"
                                        } else {
                                            "rests until ${formatClock(m.untilSec)}"
                                        }
                                        Text(
                                            text = "$restText · ${m.today} today",
                                            style = MaterialTheme.typography.bodySmall,
                                            color = if (m.free) p.cool else p.warm,
                                        )
                                    }
                                }
                            }
                        }

                        // (b) Gemini on Mac (5h + weekly %)
                        val gl = snap.geminiLimit
                        Column(verticalArrangement = Arrangement.spacedBy(5.dp)) {
                            Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                                Text("Gemini on Mac", style = MaterialTheme.typography.labelSmall, color = p.textMuted)
                                val age = gl?.let {
                                    val mins = ((System.currentTimeMillis() / 1000L) - it.updatedAtSec).coerceAtLeast(0) / 60
                                    if (mins < 1) "now" else "${mins}m old"
                                } ?: "waiting for Mac"
                                Text(age, style = MaterialTheme.typography.labelSmall, color = p.textMuted)
                            }
                            if (gl == null) {
                                Text("Not known yet", style = MaterialTheme.typography.bodySmall, color = p.textMuted)
                            } else {
                                Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                                    CompactLimitBar(
                                        label = "5-hour",
                                        percent = gl.fiveHour?.percent,
                                        resetText = gl.fiveHour?.description?.ifBlank { gl.fiveHour.resetTime.take(16) }.orEmpty(),
                                        color = if ((gl.fiveHour?.percent ?: 100) < 20) p.warm else p.cool,
                                        modifier = Modifier.weight(1f),
                                    )
                                    CompactLimitBar(
                                        label = "Weekly",
                                        percent = gl.weekly?.percent,
                                        resetText = gl.weekly?.description?.ifBlank { gl.weekly.resetTime.take(16) }.orEmpty(),
                                        color = if ((gl.weekly?.percent ?: 100) < 20) p.warm else p.warm.copy(alpha = 0.85f),
                                        modifier = Modifier.weight(1f),
                                    )
                                }
                            }
                        }
                    }
                }

                ui.askError?.let { err ->
                    Text(err, style = MaterialTheme.typography.bodySmall, color = p.error, modifier = Modifier.padding(horizontal = 4.dp))
                }
            }

            if (phoneRinging) {
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(horizontal = 16.dp, vertical = 4.dp)
                        .clip(RoundedCornerShape(14.dp))
                        .background(p.warm)
                        .clickable { onStopRinging() }
                        .padding(horizontal = 14.dp, vertical = 10.dp),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.Center,
                ) {
                    Icon(Icons.Rounded.NotificationsActive, contentDescription = null, tint = p.bg, modifier = Modifier.size(18.dp))
                    Spacer(Modifier.width(8.dp))
                    Text("Ringing — tap to stop", style = MaterialTheme.typography.labelLarge.copy(fontWeight = FontWeight.Bold), color = p.bg)
                }
            }

            // Hold-to-talk thumb zone right above bottom nav bar
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(horizontal = 20.dp, vertical = 10.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.Center,
            ) {
                Box(
                    modifier = Modifier
                        .size(46.dp)
                        .clip(CircleShape)
                        .background(p.surface)
                        .semantics { contentDescription = "Type a command to Rowlet"; role = Role.Button }
                        .clickable(enabled = reachable) { showTypeSheet = true },
                    contentAlignment = Alignment.Center,
                ) {
                    Icon(Icons.Rounded.Keyboard, contentDescription = null, tint = if (reachable) p.textSecondary else p.textMuted, modifier = Modifier.size(20.dp))
                }

                Spacer(Modifier.width(18.dp))

                // Big round Hold-to-Talk Microphone button (slide away to cancel)
                Box(
                    modifier = Modifier
                        .size(82.dp)
                        .semantics {
                            contentDescription = "Hold to talk to Rowlet, slide away to cancel"
                            role = Role.Button
                        }
                        .pointerInput(reachable) {
                            if (!reachable) return@pointerInput
                            val cancelThresholdPx = 88.dp.toPx()
                            awaitEachGesture {
                                val down = awaitFirstDown(requireUnconsumed = false)
                                val origin = down.position
                                slideCancelled = false
                                haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                                onHoldStart()
                                var released = false
                                while (!released) {
                                    val event = awaitPointerEvent()
                                    val change = event.changes.firstOrNull { it.id == down.id }
                                    if (change == null || !change.pressed) {
                                        released = true
                                    } else {
                                        val dist = hypot(change.position.x - origin.x, change.position.y - origin.y)
                                        val shouldCancel = dist > cancelThresholdPx
                                        if (shouldCancel != slideCancelled) {
                                            slideCancelled = shouldCancel
                                            haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                        }
                                        change.consume()
                                    }
                                }
                                haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                if (slideCancelled) {
                                    slideCancelled = false
                                    onHoldCancel()
                                } else {
                                    onHoldEnd()
                                }
                            }
                        },
                    contentAlignment = Alignment.Center,
                ) {
                    Box(
                        modifier = Modifier
                            .size(72.dp)
                            .graphicsLayer {
                                scaleX = pulseScale
                                scaleY = pulseScale
                            }
                            .clip(CircleShape)
                            .background(
                                when {
                                    holdListening && slideCancelled -> p.warm.copy(alpha = 0.28f)
                                    holdListening -> p.cool.copy(alpha = 0.30f)
                                    else -> Color.Transparent
                                }
                            )
                    )
                    Box(
                        modifier = Modifier
                            .size(66.dp)
                            .clip(CircleShape)
                            .background(
                                when {
                                    !reachable -> p.offContainer
                                    holdListening && slideCancelled -> p.warm
                                    else -> p.cool
                                }
                            ),
                        contentAlignment = Alignment.Center,
                    ) {
                        Icon(
                            imageVector = if (holdListening && slideCancelled) Icons.Rounded.Close else Icons.Rounded.Mic,
                            contentDescription = null,
                            tint = if (reachable) p.bg else p.textMuted,
                            modifier = Modifier.size(30.dp),
                        )
                    }
                }

                Spacer(Modifier.width(18.dp))

                Box(
                    modifier = Modifier
                        .size(46.dp)
                        .clip(CircleShape)
                        .background(p.surface)
                        .semantics { contentDescription = "What is this? Take one picture"; role = Role.Button }
                        .clickable { onCameraAsk() },
                    contentAlignment = Alignment.Center,
                ) {
                    Icon(Icons.Rounded.CameraAlt, contentDescription = null, tint = p.textSecondary, modifier = Modifier.size(20.dp))
                }

                Spacer(Modifier.width(12.dp))

                Column(modifier = Modifier.width(56.dp)) {
                    AnimatedVisibility(visible = holdListening) {
                        Text(
                            text = if (slideCancelled) "Cancel" else "Release\nto send",
                            style = MaterialTheme.typography.labelSmall.copy(fontWeight = FontWeight.SemiBold),
                            color = if (slideCancelled) p.warm else p.cool,
                            lineHeight = 13.sp,
                        )
                    }
                    AnimatedVisibility(visible = !holdListening) {
                        Text(
                            text = "Hold to\ntalk",
                            style = MaterialTheme.typography.labelSmall,
                            color = p.textMuted,
                            lineHeight = 13.sp,
                        )
                    }
                }
            }

            RowletBottomBar(
                selected = "Rowlet",
                onOpenRowlet = {},
                onOpenRemote = onOpenRemote,
                onOpenTalks = onOpenTalks,
                onOpenInside = onOpenInside,
                onOpenCheckup = onOpenCheckup,
            )
        }
    }

    if (showTypeSheet) {
        val sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true)
        var askInput by remember { mutableStateOf("") }
        ModalBottomSheet(
            onDismissRequest = { showTypeSheet = false },
            sheetState = sheetState,
            containerColor = p.surface,
        ) {
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .imePadding()
                    .padding(horizontal = 16.dp, vertical = 10.dp),
                verticalArrangement = Arrangement.spacedBy(12.dp),
            ) {
                Text("Write to Rowlet", style = MaterialTheme.typography.headlineMedium, color = p.textPrimary)
                if (ui.askReply.isNotBlank()) {
                    Text(ui.askReply, style = MaterialTheme.typography.bodyMedium, color = p.cool)
                }
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(16.dp))
                        .background(p.bg)
                        .padding(start = 14.dp, end = 6.dp, top = 6.dp, bottom = 6.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Box(modifier = Modifier.weight(1f)) {
                        if (askInput.isEmpty()) {
                            Text("Ask Rowlet anything…", style = MaterialTheme.typography.bodyMedium, color = p.textMuted)
                        }
                        BasicTextField(
                            value = askInput,
                            onValueChange = { askInput = it },
                            singleLine = true,
                            textStyle = MaterialTheme.typography.bodyMedium.copy(color = p.textPrimary),
                            cursorBrush = SolidColor(p.cool),
                            keyboardOptions = KeyboardOptions(imeAction = ImeAction.Send),
                            keyboardActions = KeyboardActions(onSend = {
                                if (askInput.isNotBlank()) {
                                    onAskSubmit(askInput.trim())
                                    askInput = ""
                                    showTypeSheet = false
                                }
                            }),
                            modifier = Modifier.fillMaxWidth(),
                        )
                    }
                    Box(
                        modifier = Modifier
                            .size(42.dp)
                            .clip(CircleShape)
                            .background(if (askInput.isNotBlank()) p.cool else p.surfaceElevated)
                            .clickable(enabled = askInput.isNotBlank() && !ui.askBusy) {
                                onAskSubmit(askInput.trim())
                                askInput = ""
                                showTypeSheet = false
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
                Spacer(Modifier.height(14.dp))
            }
        }
    }
}

@Composable
private fun CompactLimitBar(
    label: String,
    percent: Int?,
    resetText: String,
    color: Color,
    modifier: Modifier = Modifier,
) {
    val p = LocalRowletPalette.current
    Column(modifier = modifier, verticalArrangement = Arrangement.spacedBy(3.dp)) {
        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
            Text(label, style = MaterialTheme.typography.labelSmall, color = p.textSecondary)
            Text(
                text = percent?.let { "$it%" } ?: "—%",
                style = MaterialTheme.typography.labelSmall.copy(fontWeight = FontWeight.Bold),
                color = if (percent != null) color else p.textMuted,
            )
        }
        LinearProgressIndicator(
            progress = { ((percent ?: 0) / 100f).coerceIn(0f, 1f) },
            modifier = Modifier
                .fillMaxWidth()
                .height(6.dp)
                .clip(RoundedCornerShape(3.dp)),
            color = color,
            trackColor = p.border,
            strokeCap = StrokeCap.Round,
            drawStopIndicator = {},
        )
        Text(
            text = if (resetText.isNotBlank()) resetText else "—",
            style = MaterialTheme.typography.labelSmall.copy(fontSize = 10.sp),
            color = p.textMuted,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
    }
}

@Composable
fun RowletBottomBar(
    selected: String,
    onOpenRowlet: () -> Unit,
    onOpenRemote: () -> Unit,
    onOpenTalks: () -> Unit,
    onOpenInside: () -> Unit,
    onOpenCheckup: () -> Unit,
) {
    val p = LocalRowletPalette.current
    Surface(
        modifier = Modifier.fillMaxWidth(),
        color = if (p.isDark) Color(0xFF0D1117) else Color(0xFFFFFFFF),
        tonalElevation = 0.dp,
    ) {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .padding(horizontal = 6.dp, vertical = 7.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.SpaceAround,
        ) {
            RowletBarTab(Icons.Rounded.Face, "Rowlet", selected == "Rowlet", onOpenRowlet)
            RowletBarTab(Icons.Rounded.Tune, "Remote", selected == "Remote", onOpenRemote)
            RowletBarTab(Icons.Rounded.History, "Talks", selected == "Talks", onOpenTalks)
            RowletBarTab(Icons.Rounded.Insights, "Inside", selected == "Inside", onOpenInside)
            RowletBarTab(Icons.Rounded.HealthAndSafety, "Check-up", selected == "Check-up", onOpenCheckup)
        }
    }
}

@Composable
private fun RowletBarTab(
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
            .padding(horizontal = 10.dp, vertical = 5.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Icon(
            imageVector = icon,
            contentDescription = label,
            tint = if (selected) p.cool else p.textMuted,
            modifier = Modifier.size(21.dp),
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

private fun prettyModelTag(raw: String): String = when {
    raw.contains("4") -> "4-LIVE"
    raw.contains("3.8") -> "3.8-LIVE"
    raw.contains("3.1") -> "3.1-LIVE"
    else -> raw
}

private fun formatClock(epochSec: Long): String {
    if (epochSec <= 0L) return "later"
    return SimpleDateFormat("HH:mm", Locale.getDefault()).format(Date(epochSec * 1000L))
}
