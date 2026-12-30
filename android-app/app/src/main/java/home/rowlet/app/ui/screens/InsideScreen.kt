package home.rowlet.app.ui.screens

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.ArrowBack
import androidx.compose.material3.Icon
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import home.rowlet.app.data.LinkMode
import home.rowlet.app.data.NoteItem
import home.rowlet.app.data.RowletSnapshot
import home.rowlet.app.ui.components.CompactChip
import home.rowlet.app.ui.theme.LocalRowletPalette
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

@Composable
fun InsideScreen(
    snap: RowletSnapshot,
    onVolume: (Int) -> Unit,
    onToggleMic: () -> Unit,
    onTalkMode: (Boolean) -> Unit,
    onSwitchMacWorker: (String) -> Unit,
    onBack: () -> Unit,
) {
    val p = LocalRowletPalette.current
    val reachable = snap.linkMode != LinkMode.UNREACHABLE

    Column(
        modifier = Modifier
            .fillMaxSize()
            .background(p.bg)
            .statusBarsPadding()
            .navigationBarsPadding()
            .verticalScroll(rememberScrollState())
            .padding(horizontal = 16.dp, vertical = 12.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        // Header
        Row(modifier = Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
            Box(
                modifier = Modifier
                    .size(48.dp)
                    .clip(CircleShape)
                    .background(p.surface)
                    .semantics { contentDescription = "Back to dashboard"; role = Role.Button }
                    .clickable { onBack() },
                contentAlignment = Alignment.Center,
            ) {
                Icon(Icons.AutoMirrored.Rounded.ArrowBack, contentDescription = null, tint = p.textPrimary)
            }
            Spacer(Modifier.width(12.dp))
            Column {
                Text("Inside", style = MaterialTheme.typography.headlineMedium, color = p.textPrimary)
                Text("Live view of Rowlet, Mac and Gemini", style = MaterialTheme.typography.bodySmall, color = p.textMuted)
            }
        }

        // Gemini Limit Card (Gemini ONLY — never Claude)
        Surface(shape = RoundedCornerShape(18.dp), color = p.surface, modifier = Modifier.fillMaxWidth()) {
            Column(modifier = Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                    Text("GEMINI LIMIT", style = MaterialTheme.typography.labelMedium, color = p.textMuted)
                    val ageText = snap.geminiLimit?.let {
                        val ageMin = ((System.currentTimeMillis() / 1000L) - it.updatedAtSec).coerceAtLeast(0) / 60
                        if (ageMin < 1) "Just updated" else "${ageMin}m ago"
                    } ?: "Not known"
                    Text(ageText, style = MaterialTheme.typography.labelSmall, color = p.textMuted)
                }
                val gl = snap.geminiLimit
                if (gl == null) {
                    Text("Waiting for Mac to send Gemini usage.", style = MaterialTheme.typography.bodyMedium, color = p.textMuted)
                } else {
                    gl.fiveHour?.let { b ->
                        LimitBar("5-hour limit", b.percent, b.description.ifBlank { b.resetTime }, if (b.percent < 20) p.warm else p.cool)
                    }
                    gl.weekly?.let { b ->
                        LimitBar("Weekly limit", b.percent, b.description.ifBlank { b.resetTime }, if (b.percent < 20) p.warm else p.cool)
                    }
                }
            }
        }

        // Last pipeline turn
        Surface(shape = RoundedCornerShape(18.dp), color = p.surface, modifier = Modifier.fillMaxWidth()) {
            Column(modifier = Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                Text("WHAT JUST HAPPENED", style = MaterialTheme.typography.labelMedium, color = p.textMuted)
                MetricLine("Heard", snap.lastHeard.ifBlank { "Nothing yet" }, if (snap.lastHeard.isNotBlank()) "Received clearly." else "Quiet.")
                MetricLine("Model", snap.model.ifBlank { "Not known" }, if (snap.lineOpen) "Line to Gemini is open." else "Line opens on the next wish.")
                MetricLine("Answer", snap.lastSaid.ifBlank { "None" }, snap.lastFirstSoundMs?.let { "First sound in ${it} ms." } ?: "Timing not reported.")
                snap.lastActionMs?.let {
                    MetricLine("Action time", "$it ms", if (it < 1200) "Fast and healthy." else "Slower than usual.")
                }
            }
        }

        // Hardware & network metrics
        Surface(shape = RoundedCornerShape(18.dp), color = p.surface, modifier = Modifier.fillMaxWidth()) {
            Column(modifier = Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Text("HEALTH VALUES", style = MaterialTheme.typography.labelMedium, color = p.textMuted)
                MetricLine(
                    "Connection",
                    when (snap.linkMode) {
                        LinkMode.HOME -> "At home (Wi-Fi)"
                        LinkMode.INTERNET -> "Over the internet"
                        LinkMode.UNREACHABLE -> "Not reachable"
                    },
                    when (snap.linkMode) {
                        LinkMode.HOME -> "Direct local link — lowest delay."
                        LinkMode.INTERNET -> "Secure signed commands via meeting point."
                        LinkMode.UNREACHABLE -> "Offline since ${snap.unreachableSince.ifBlank { "now" }}."
                    },
                )
                MetricLine(
                    "Wi-Fi signal",
                    if (snap.rssi != 0) "${snap.rssi} dBm" else "Not known",
                    when {
                        snap.rssi == 0 -> "No Wi-Fi reading yet."
                        snap.rssi > -60 -> "Strong and steady."
                        snap.rssi > -75 -> "Good enough for voice."
                        else -> "Weak signal — move Rowlet closer."
                    },
                )
                MetricLine(
                    "Room noise",
                    snap.noiseDb?.let { "%.1f dB".format(it) } ?: "Not known",
                    when {
                        snap.noiseDb == null -> "Not reported."
                        snap.noiseDb < 60 -> "Calm room."
                        snap.noiseDb < 75 -> "Moderate background noise (e.g. fan)."
                        else -> "Loud room — Rowlet boosts its voice."
                    },
                )
                MetricLine(
                    "Fast memory",
                    if (snap.ramFreeBytes != null) "${snap.ramFreeBytes / 1024} kB free" else "Not known",
                    when {
                        snap.ramFreeBytes == null -> "Not reported."
                        (snap.ramLowBytes ?: 99999) >= 35000 -> "Safe margin (min ${(snap.ramLowBytes ?: 0) / 1024} kB)."
                        else -> "Low memory margin — keep an eye on it."
                    },
                )
                MetricLine(
                    "Lost audio",
                    snap.lostAudio?.toString() ?: "Not known",
                    if ((snap.lostAudio ?: 0) == 0) "Perfect — no dropped 10 ms pieces." else "${snap.lostAudio} pieces were dropped.",
                )
                MetricLine(
                    "Uptime",
                    snap.uptimeSec?.let { "${it / 3600}h ${(it % 3600) / 60}m" } ?: "Not known",
                    "Last start: ${snap.startReason ?: "unknown"}.",
                )
                MetricLine(
                    "Learned buttons",
                    snap.buttonsCount?.toString() ?: "Not known",
                    if ((snap.buttonsCount ?: 0) > 0) "Infrared remotes ready." else "No remote codes loaded.",
                )
            }
        }

        // Notes of the last hour (from /devices/main/notes)
        NotesLastHourCard(
            notes = snap.notes,
            notesKnown = snap.notesKnown,
            notesQueued = snap.notesQueued,
        )

        // Quick Controls
        Surface(shape = RoundedCornerShape(18.dp), color = p.surface, modifier = Modifier.fillMaxWidth()) {
            Column(modifier = Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Text("CONTROLS", style = MaterialTheme.typography.labelMedium, color = p.textMuted)
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.fillMaxWidth()) {
                    CompactChip(
                        text = if (snap.muted == true) "Mics off" else "Mics on",
                        selected = snap.muted == true,
                        accent = p.warm,
                        enabled = reachable,
                        onClick = onToggleMic,
                        modifier = Modifier.weight(1f),
                    )
                    CompactChip(
                        text = "Talk mode",
                        selected = snap.phase == 1,
                        accent = p.cool,
                        enabled = reachable,
                        onClick = { onTalkMode(snap.phase != 1) },
                        modifier = Modifier.weight(1f),
                    )
                }
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.fillMaxWidth()) {
                    CompactChip(text = "Vol 40", selected = false, accent = p.cool, enabled = reachable, onClick = { onVolume(40) }, modifier = Modifier.weight(1f))
                    CompactChip(text = "Vol 75", selected = false, accent = p.cool, enabled = reachable, onClick = { onVolume(75) }, modifier = Modifier.weight(1f))
                    CompactChip(text = "Vol 100", selected = false, accent = p.cool, enabled = reachable, onClick = { onVolume(100) }, modifier = Modifier.weight(1f))
                }
                Spacer(Modifier.height(2.dp))
                Text("MAC HELPER", style = MaterialTheme.typography.labelSmall, color = p.textMuted)
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.fillMaxWidth()) {
                    CompactChip(text = "Use Gemini", selected = false, accent = p.cool, enabled = reachable, onClick = { onSwitchMacWorker("gemini") }, modifier = Modifier.weight(1f))
                    CompactChip(text = "Use Claude", selected = false, accent = p.warm, enabled = reachable, onClick = { onSwitchMacWorker("claude") }, modifier = Modifier.weight(1f))
                }
            }
        }
    }
}

@Composable
private fun NotesLastHourCard(
    notes: List<NoteItem>,
    notesKnown: Boolean,
    notesQueued: Int,
) {
    val p = LocalRowletPalette.current
    var filterKind by remember { mutableStateOf("all") }
    val kinds = listOf("all", "ear", "error", "heard", "said", "action", "timer", "mac", "start")
    val filtered = if (filterKind == "all") notes else notes.filter { it.kind.equals(filterKind, ignoreCase = true) }

    Surface(shape = RoundedCornerShape(18.dp), color = p.surface, modifier = Modifier.fillMaxWidth()) {
        Column(modifier = Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically) {
                Text("NOTES (LAST HOUR)", style = MaterialTheme.typography.labelMedium, color = p.textMuted)
                val badge = buildString {
                    append("${notes.size}")
                    if (notesQueued > 0) append(" · $notesQueued queued")
                }
                Text(badge, style = MaterialTheme.typography.labelSmall, color = p.textMuted)
            }
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .horizontalScroll(rememberScrollState()),
                horizontalArrangement = Arrangement.spacedBy(6.dp),
            ) {
                kinds.forEach { k ->
                    val accent = when (k) {
                        "error" -> p.error
                        "ear" -> p.warm
                        else -> p.cool
                    }
                    CompactChip(
                        text = if (k == "all") "All" else k,
                        selected = filterKind == k,
                        accent = accent,
                        onClick = { filterKind = k },
                    )
                }
            }
            if (!notesKnown && notes.isEmpty()) {
                Text("Waiting for notes from Rowlet.", style = MaterialTheme.typography.bodySmall, color = p.textMuted)
            } else if (filtered.isEmpty()) {
                Text(
                    if (filterKind == "all") "No notes in the last hour." else "No '$filterKind' notes in the last hour.",
                    style = MaterialTheme.typography.bodySmall,
                    color = p.textMuted,
                )
            } else {
                Column(
                    modifier = Modifier
                        .fillMaxWidth()
                        .heightIn(max = 320.dp)
                        .verticalScroll(rememberScrollState()),
                    verticalArrangement = Arrangement.spacedBy(6.dp),
                ) {
                    filtered.take(100).forEach { n ->
                        val kindColor = when (n.kind.lowercase()) {
                            "error" -> p.error
                            "ear" -> p.warm
                            "said", "action" -> p.cool
                            else -> p.textSecondary
                        }
                        Surface(
                            shape = RoundedCornerShape(10.dp),
                            color = p.bg,
                            modifier = Modifier.fillMaxWidth(),
                        ) {
                            Column(modifier = Modifier.padding(horizontal = 10.dp, vertical = 7.dp), verticalArrangement = Arrangement.spacedBy(2.dp)) {
                                Row(
                                    modifier = Modifier.fillMaxWidth(),
                                    horizontalArrangement = Arrangement.SpaceBetween,
                                    verticalAlignment = Alignment.CenterVertically,
                                ) {
                                    Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
                                        Text(
                                            text = n.kind.uppercase(),
                                            style = MaterialTheme.typography.labelSmall.copy(fontWeight = FontWeight.Bold),
                                            color = kindColor,
                                        )
                                        n.ms?.let {
                                            Text("(${it} ms)", style = MaterialTheme.typography.labelSmall, color = p.textMuted)
                                        }
                                    }
                                    Text(formatNoteTime(n.atSec), style = MaterialTheme.typography.labelSmall, color = p.textMuted)
                                }
                                Text(n.text, style = MaterialTheme.typography.bodySmall, color = p.textPrimary)
                            }
                        }
                    }
                }
            }
        }
    }
}

private fun formatNoteTime(sec: Long): String {
    if (sec <= 0L) return ""
    return SimpleDateFormat("HH:mm:ss", Locale.getDefault()).format(Date(sec * 1000L))
}

@Composable
private fun LimitBar(title: String, percent: Int, sub: String, color: androidx.compose.ui.graphics.Color) {
    val p = LocalRowletPalette.current
    Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
            Text(title, style = MaterialTheme.typography.titleSmall, color = p.textPrimary)
            Text("$percent% left", style = MaterialTheme.typography.titleSmall, color = color)
        }
        LinearProgressIndicator(
            progress = { (percent / 100f).coerceIn(0f, 1f) },
            modifier = Modifier
                .fillMaxWidth()
                .height(8.dp)
                .clip(RoundedCornerShape(4.dp)),
            color = color,
            trackColor = p.border,
            strokeCap = StrokeCap.Round,
            drawStopIndicator = {},
        )
        Text(sub, style = MaterialTheme.typography.bodySmall, color = p.textMuted)
    }
}

@Composable
private fun MetricLine(label: String, value: String, verdict: String) {
    val p = LocalRowletPalette.current
    Column {
        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.Top) {
            Text(label, style = MaterialTheme.typography.bodySmall, color = p.textMuted)
            Spacer(Modifier.width(12.dp))
            Text(
                value,
                style = MaterialTheme.typography.titleSmall,
                color = p.textPrimary,
                textAlign = TextAlign.End,
                maxLines = 2,
                overflow = TextOverflow.Ellipsis,
                modifier = Modifier.weight(1f),
            )
        }
        Text(verdict, style = MaterialTheme.typography.bodySmall, color = p.textSecondary)
    }
}
