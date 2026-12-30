package home.rowlet.app.ui.screens

import android.appwidget.AppWidgetManager
import android.content.ComponentName
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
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
import androidx.compose.material.icons.rounded.Add
import androidx.compose.material.icons.rounded.Pause
import androidx.compose.material.icons.rounded.PlayArrow
import androidx.compose.material.icons.rounded.Remove
import androidx.compose.material.icons.rounded.SkipNext
import androidx.compose.material3.Icon
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import home.rowlet.app.data.RowletSnapshot
import home.rowlet.app.ui.components.CompactChip
import home.rowlet.app.ui.face.RowletFaceView
import home.rowlet.app.ui.theme.LocalRowletPalette
import home.rowlet.app.widget.AcWidget
import home.rowlet.app.widget.GeminiLimitWidget
import home.rowlet.app.widget.MusicWidget
import home.rowlet.app.widget.RowletFaceWidget

/**
 * Shows faithful live previews of all 4 home-screen widgets and lets the owner pin each one
 * cleanly with one tap (`AppWidgetManager.requestPinAppWidget`).
 */
@Composable
fun WidgetsScreen(
    snap: RowletSnapshot,
    onBack: () -> Unit,
) {
    val p = LocalRowletPalette.current
    val ctx = LocalContext.current

    fun pin(cls: Class<*>) {
        val mgr = AppWidgetManager.getInstance(ctx)
        if (mgr.isRequestPinAppWidgetSupported) {
            mgr.requestPinAppWidget(ComponentName(ctx, cls), null, null)
        }
    }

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
        Row(modifier = Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
            Box(
                modifier = Modifier
                    .size(48.dp)
                    .clip(CircleShape)
                    .background(p.surface)
                    .semantics { contentDescription = "Back"; role = Role.Button }
                    .clickable { onBack() },
                contentAlignment = Alignment.Center,
            ) {
                Icon(Icons.AutoMirrored.Rounded.ArrowBack, contentDescription = null, tint = p.textPrimary)
            }
            Spacer(Modifier.width(12.dp))
            Column {
                Text("Widgets", style = MaterialTheme.typography.headlineMedium, color = p.textPrimary)
                Text("Preview and pin to your home screen", style = MaterialTheme.typography.bodySmall, color = p.textMuted)
            }
        }

        // 1. Gemini Limit Widget (most requested!)
        WidgetCard("Gemini limit widget", onPin = { pin(GeminiLimitWidget::class.java) }) {
            val gl = snap.geminiLimit
            Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                Text("Gemini limit", style = MaterialTheme.typography.titleSmall, color = p.textSecondary)
                val ageText = gl?.let {
                    val m = ((System.currentTimeMillis() / 1000L) - it.updatedAtSec).coerceAtLeast(0) / 60
                    if (m < 1) "Updated now" else "${m}m old"
                } ?: "Waiting for Mac"
                Text(ageText, style = MaterialTheme.typography.labelSmall, color = p.textMuted)
            }
            Spacer(Modifier.height(10.dp))
            Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(14.dp)) {
                Column(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                    Text(
                        text = gl?.fiveHour?.let { "${it.percent}%" } ?: "—%",
                        style = MaterialTheme.typography.headlineMedium,
                        color = p.cool,
                    )
                    LinearProgressIndicator(
                        progress = { ((gl?.fiveHour?.percent ?: 0) / 100f).coerceIn(0f, 1f) },
                        modifier = Modifier.fillMaxWidth().height(6.dp).clip(RoundedCornerShape(3.dp)),
                        color = p.cool,
                        trackColor = p.border,
                        strokeCap = StrokeCap.Round,
                        drawStopIndicator = {},
                    )
                    Text(
                        text = "5-hour · resets ${gl?.fiveHour?.description?.ifBlank { gl.fiveHour.resetTime.take(16) } ?: "—"}",
                        style = MaterialTheme.typography.labelSmall,
                        color = p.textMuted,
                        maxLines = 2,
                    )
                }
                Column(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                    Text(
                        text = gl?.weekly?.let { "${it.percent}%" } ?: "—%",
                        style = MaterialTheme.typography.headlineMedium,
                        color = p.textPrimary,
                    )
                    LinearProgressIndicator(
                        progress = { ((gl?.weekly?.percent ?: 0) / 100f).coerceIn(0f, 1f) },
                        modifier = Modifier.fillMaxWidth().height(6.dp).clip(RoundedCornerShape(3.dp)),
                        color = p.warm,
                        trackColor = p.border,
                        strokeCap = StrokeCap.Round,
                        drawStopIndicator = {},
                    )
                    Text(
                        text = "Weekly · resets ${gl?.weekly?.description?.ifBlank { gl.weekly.resetTime.take(16) } ?: "—"}",
                        style = MaterialTheme.typography.labelSmall,
                        color = p.textMuted,
                        maxLines = 2,
                    )
                }
            }
        }

        // 2. Rowlet Face Widget
        WidgetCard("Rowlet face widget", onPin = { pin(RowletFaceWidget::class.java) }) {
            Row(modifier = Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                Box(modifier = Modifier.width(104.dp)) {
                    RowletFaceView(
                        faceSnapshot = snap.faceSnapshot,
                        snapshotSeq = snap.faceSeq,
                        mood = snap.mood,
                        phase = snap.phase,
                        eyeColor = p.eye,
                        modifier = Modifier.fillMaxWidth(),
                    )
                }
                Spacer(Modifier.width(12.dp))
                Column(modifier = Modifier.weight(1f)) {
                    Text("Rowlet", style = MaterialTheme.typography.titleSmall, color = p.textSecondary)
                    Text(
                        text = snap.lastSaid.ifBlank { snap.mood.replaceFirstChar { it.uppercase() } },
                        style = MaterialTheme.typography.bodyMedium,
                        color = p.textPrimary,
                        maxLines = 2,
                        overflow = TextOverflow.Ellipsis,
                    )
                }
            }
            Spacer(Modifier.height(10.dp))
            Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                listOf("Talk", "AC off", "Theatre", "Music").forEach { lbl ->
                    CompactChip(
                        text = lbl,
                        selected = lbl == "Talk",
                        accent = p.cool,
                        onClick = {},
                        modifier = Modifier.weight(1f),
                    )
                }
            }
        }

        // 3. Air Conditioner Widget
        WidgetCard("Air conditioner widget", onPin = { pin(AcWidget::class.java) }) {
            Row(modifier = Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                Column(modifier = Modifier.weight(1f)) {
                    Text("Air con", style = MaterialTheme.typography.labelMedium, color = p.textMuted)
                    Text(
                        text = if (snap.ac.known) "${snap.ac.temp}°" else "—",
                        style = MaterialTheme.typography.headlineMedium,
                        color = p.textPrimary,
                    )
                    Text(
                        text = if (!snap.ac.known) "Not known" else if (snap.ac.on) snap.ac.mode.replaceFirstChar { it.uppercase() } else "Off",
                        style = MaterialTheme.typography.bodySmall,
                        color = if (snap.ac.on) p.cool else p.textMuted,
                    )
                }
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
                    Box(Modifier.size(40.dp).clip(RoundedCornerShape(12.dp)).background(p.surfaceElevated), contentAlignment = Alignment.Center) {
                        Icon(Icons.Rounded.Remove, contentDescription = null, tint = p.textPrimary, modifier = Modifier.size(18.dp))
                    }
                    Box(Modifier.size(40.dp).clip(RoundedCornerShape(12.dp)).background(p.surfaceElevated), contentAlignment = Alignment.Center) {
                        Icon(Icons.Rounded.Add, contentDescription = null, tint = p.textPrimary, modifier = Modifier.size(18.dp))
                    }
                    CompactChip(text = if (snap.ac.on) "Off" else "On", selected = snap.ac.on, accent = p.cool, onClick = {})
                }
            }
        }

        // 4. Music Widget
        WidgetCard("Music widget", onPin = { pin(MusicWidget::class.java) }) {
            Row(modifier = Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                Column(modifier = Modifier.weight(1f)) {
                    Text("Music · Mac", style = MaterialTheme.typography.labelMedium, color = p.textMuted)
                    val title = if (snap.music.known) snap.music.title.split("|").first().trim().ifBlank { "Nothing playing" } else "Not known"
                    Text(title, style = MaterialTheme.typography.titleMedium, color = p.textPrimary, maxLines = 1, overflow = TextOverflow.Ellipsis)
                    Text(if (snap.music.known) "Vol ${snap.music.volume}%" else "—", style = MaterialTheme.typography.bodySmall, color = p.textMuted)
                }
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    Box(Modifier.size(40.dp).clip(RoundedCornerShape(12.dp)).background(p.cool.copy(alpha = 0.22f)), contentAlignment = Alignment.Center) {
                        Icon(if (snap.music.playing) Icons.Rounded.Pause else Icons.Rounded.PlayArrow, contentDescription = null, tint = p.cool)
                    }
                    Box(Modifier.size(40.dp).clip(RoundedCornerShape(12.dp)).background(p.surfaceElevated), contentAlignment = Alignment.Center) {
                        Icon(Icons.Rounded.SkipNext, contentDescription = null, tint = p.textPrimary)
                    }
                }
            }
        }
    }
}

@Composable
private fun WidgetCard(
    label: String,
    onPin: () -> Unit,
    content: @Composable () -> Unit,
) {
    val p = LocalRowletPalette.current
    Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Text(label, style = MaterialTheme.typography.labelMedium, color = p.textMuted)
            CompactChip(text = "Add to home", selected = true, accent = p.cool, onClick = onPin)
        }
        Surface(
            modifier = Modifier.fillMaxWidth(),
            shape = RoundedCornerShape(22.dp),
            color = p.surface,
        ) {
            Column(modifier = Modifier.padding(14.dp)) {
                content()
            }
        }
    }
}
