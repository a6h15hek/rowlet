package home.rowlet.app.ui.screens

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
import androidx.compose.material.icons.automirrored.rounded.HelpOutline
import androidx.compose.material.icons.rounded.CheckCircle
import androidx.compose.material.icons.rounded.ErrorOutline
import androidx.compose.material.icons.rounded.WarningAmber
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Icon
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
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
import androidx.compose.ui.unit.dp
import home.rowlet.app.data.CheckStatus
import home.rowlet.app.data.CheckupItem
import home.rowlet.app.data.RowletConfigState
import home.rowlet.app.data.RowletUpdateState
import home.rowlet.app.ui.components.CompactChip
import home.rowlet.app.ui.theme.LocalRowletPalette

@Composable
fun CheckupScreen(
    items: List<CheckupItem>,
    running: Boolean,
    reportSentNote: String?,
    appVersion: String = "1.0.0",
    updateState: RowletUpdateState? = null,
    updateBlockedByTimer: Boolean = false,
    configState: RowletConfigState? = null,
    reachable: Boolean = true,
    onInstallUpdate: (version: Int) -> Unit = {},
    onCheckUpdate: () -> Unit = {},
    onSetSensitivity: (level: String) -> Unit = {}, // "careful" | "normal" | "sensitive"
    onRunCheckup: () -> Unit,
    onRepair: (String) -> Unit,
    onSendReportToMac: () -> Unit,
    onBack: () -> Unit,
) {
    val p = LocalRowletPalette.current
    var showInstallConfirm by remember { mutableStateOf(false) }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .background(p.bg)
            .statusBarsPadding()
            .navigationBarsPadding()
            .verticalScroll(rememberScrollState())
            .padding(horizontal = 16.dp, vertical = 12.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp),
    ) {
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
            Column(modifier = Modifier.weight(1f)) {
                Text("Check-up", style = MaterialTheme.typography.headlineMedium, color = p.textPrimary)
                Text("Test phone, meeting point, Rowlet & Mac", style = MaterialTheme.typography.bodySmall, color = p.textMuted)
            }
        }

        Button(
            onClick = onRunCheckup,
            enabled = !running,
            colors = ButtonDefaults.buttonColors(containerColor = p.cool, contentColor = p.bg),
            shape = RoundedCornerShape(14.dp),
            modifier = Modifier
                .fillMaxWidth()
                .height(48.dp),
        ) {
            Text(if (running) "Checking everything…" else "Run full check-up")
        }

        // Running version summary
        Surface(shape = RoundedCornerShape(16.dp), color = p.surface, modifier = Modifier.fillMaxWidth()) {
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(horizontal = 14.dp, vertical = 10.dp),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text("Running version", style = MaterialTheme.typography.titleSmall, color = p.textPrimary)
                val verText = buildString {
                    if (updateState != null && updateState.running > 0) {
                        append("Rowlet v${updateState.running} · ")
                    }
                    append("App $appVersion")
                }
                Text(verText, style = MaterialTheme.typography.bodySmall, color = p.textSecondary)
            }
        }

        // Update card — shown ONLY when state.update is present (never read update/... directly)
        if (updateState != null) {
            val st = updateState.state.lowercase()
            val inProgress = st == "downloading" || st == "verifying" || st == "installing"
            val showCard = updateState.available || inProgress || st == "ready" || updateState.lastError.isNotBlank() || updateState.rollbackPending
            if (showCard) {
                Surface(shape = RoundedCornerShape(16.dp), color = p.surface, modifier = Modifier.fillMaxWidth()) {
                    Column(modifier = Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                        val heading = when {
                            inProgress -> "Updating Rowlet (${st})"
                            st == "ready" -> "Rowlet update ready (v${updateState.version})"
                            updateState.available -> "New version for Rowlet: ${updateState.note.ifBlank { "v${updateState.version}" }}"
                            else -> "Rowlet update (v${updateState.running})"
                        }
                        Text(heading, style = MaterialTheme.typography.titleSmall, color = p.textPrimary)
                        if (updateState.version > 0 && updateState.sizeBytes > 0) {
                            val sizeStr = if (updateState.sizeBytes >= 1024 * 1024) {
                                "%.1f MB".format(updateState.sizeBytes / (1024.0 * 1024.0))
                            } else {
                                "${(updateState.sizeBytes / 1024).coerceAtLeast(1)} KB"
                            }
                            Text("Version ${updateState.version} · $sizeStr", style = MaterialTheme.typography.bodySmall, color = p.textMuted)
                        }
                        if (inProgress) {
                            LinearProgressIndicator(
                                progress = { (updateState.progress / 100f).coerceIn(0f, 1f) },
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .height(7.dp)
                                    .clip(RoundedCornerShape(4.dp)),
                                color = p.cool,
                                trackColor = p.border,
                                strokeCap = StrokeCap.Round,
                                drawStopIndicator = {},
                            )
                            val progText = if (updateState.piecesTotal > 0) {
                                "${updateState.progress}% (${updateState.piecesDone}/${updateState.piecesTotal})"
                            } else {
                                "${updateState.progress}%"
                            }
                            Text(progText, style = MaterialTheme.typography.bodySmall, color = p.textSecondary)
                        }
                        if (updateState.rollbackPending) {
                            Text("Rollback safety check is active.", style = MaterialTheme.typography.bodySmall, color = p.warm)
                        }
                        if (updateState.lastError.isNotBlank()) {
                            Text(updateState.lastError, style = MaterialTheme.typography.bodySmall, color = p.error)
                        }
                        if (updateBlockedByTimer && updateState.available && !inProgress) {
                            Text("Install paused while a timer is ringing or within 2 minutes of ending.", style = MaterialTheme.typography.bodySmall, color = p.warm)
                        }
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            if (updateState.available && !inProgress) {
                                Button(
                                    onClick = { showInstallConfirm = true },
                                    enabled = reachable && !updateBlockedByTimer,
                                    colors = ButtonDefaults.buttonColors(containerColor = p.cool, contentColor = p.bg),
                                    shape = RoundedCornerShape(12.dp),
                                    modifier = Modifier.height(42.dp),
                                ) {
                                    Text("Install")
                                }
                            }
                            CompactChip(
                                text = "Check now",
                                selected = false,
                                accent = p.cool,
                                enabled = reachable && !inProgress,
                                onClick = onCheckUpdate,
                            )
                        }
                    }
                }
            }
        }

        // "How sensitive is Lexa" — strictly 3 steps, no other sliders
        Surface(shape = RoundedCornerShape(16.dp), color = p.surface, modifier = Modifier.fillMaxWidth()) {
            Column(modifier = Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Text("How sensitive is Lexa", style = MaterialTheme.typography.titleSmall, color = p.textPrimary)
                val activeStep = when {
                    configState == null || configState.normal -> "normal"
                    (configState.ear1 ?: 0.75) >= 0.80 -> "careful"
                    (configState.ear1 ?: 0.75) <= 0.65 -> "sensitive"
                    else -> "normal"
                }
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(6.dp),
                ) {
                    CompactChip(
                        text = "Careful",
                        selected = activeStep == "careful",
                        accent = p.cool,
                        enabled = reachable,
                        onClick = { onSetSensitivity("careful") },
                        modifier = Modifier.weight(1f),
                    )
                    CompactChip(
                        text = "Normal",
                        selected = activeStep == "normal",
                        accent = p.cool,
                        enabled = reachable,
                        onClick = { onSetSensitivity("normal") },
                        modifier = Modifier.weight(1f),
                    )
                    CompactChip(
                        text = "Very sensitive",
                        selected = activeStep == "sensitive",
                        accent = p.warm,
                        enabled = reachable,
                        onClick = { onSetSensitivity("sensitive") },
                        modifier = Modifier.weight(1f),
                    )
                }
                Text(
                    text = "Very sensitive: it hears you better, but it also wakes up by mistake more often.",
                    style = MaterialTheme.typography.bodySmall,
                    color = p.textMuted,
                )
                if (configState != null) {
                    val earText = buildString {
                        if (configState.ear1 != null) append("ear1 ${"%.2f".format(configState.ear1)}")
                        if (configState.ear2 != null) {
                            if (isNotEmpty()) append(" · ")
                            append("ear2 ${"%.2f".format(configState.ear2)}")
                        }
                        if (configState.trial) {
                            if (isNotEmpty()) append(" · ")
                            append("10-min trial active")
                        }
                    }
                    if (earText.isNotEmpty()) {
                        Text(earText, style = MaterialTheme.typography.labelSmall, color = p.textSecondary)
                    }
                    if (configState.lastError.isNotBlank()) {
                        Text(configState.lastError, style = MaterialTheme.typography.bodySmall, color = p.error)
                    }
                }
            }
        }

        items.forEach { item ->
            val iconColor = when (item.status) {
                CheckStatus.OK -> p.cool
                CheckStatus.WARN -> p.warm
                CheckStatus.FAIL -> p.error
                CheckStatus.UNKNOWN -> p.textMuted
                CheckStatus.CHECKING -> p.cool
            }
            Surface(shape = RoundedCornerShape(16.dp), color = p.surface, modifier = Modifier.fillMaxWidth()) {
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(12.dp),
                    verticalAlignment = Alignment.Top,
                ) {
                    if (item.status == CheckStatus.CHECKING) {
                        CircularProgressIndicator(modifier = Modifier.size(20.dp), strokeWidth = 2.dp, color = p.cool)
                    } else {
                        val icon = when (item.status) {
                            CheckStatus.OK -> Icons.Rounded.CheckCircle
                            CheckStatus.WARN -> Icons.Rounded.WarningAmber
                            CheckStatus.FAIL -> Icons.Rounded.ErrorOutline
                            else -> Icons.AutoMirrored.Rounded.HelpOutline
                        }
                        Icon(icon, contentDescription = item.status.name, tint = iconColor, modifier = Modifier.size(20.dp))
                    }
                    Spacer(Modifier.width(10.dp))
                    Column(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(3.dp)) {
                        Text(item.label, style = MaterialTheme.typography.titleSmall, color = p.textPrimary)
                        Text(item.verdict, style = MaterialTheme.typography.bodySmall, color = p.textSecondary)
                        if (item.repairLabel != null && (item.status == CheckStatus.WARN || item.status == CheckStatus.FAIL)) {
                            Spacer(Modifier.height(4.dp))
                            CompactChip(
                                text = item.repairLabel,
                                selected = true,
                                accent = p.warm,
                                onClick = { onRepair(item.id) },
                            )
                        }
                    }
                }
            }
        }

        if (items.isNotEmpty()) {
            Spacer(Modifier.height(4.dp))
            Button(
                onClick = onSendReportToMac,
                colors = ButtonDefaults.buttonColors(containerColor = p.surfaceElevated, contentColor = p.textPrimary),
                shape = RoundedCornerShape(14.dp),
                modifier = Modifier
                    .fillMaxWidth()
                    .height(48.dp),
            ) {
                Text("Send report to AI on Mac")
            }
            reportSentNote?.let {
                Text(it, style = MaterialTheme.typography.bodySmall, color = p.cool)
            }
        }
    }

    if (showInstallConfirm && updateState != null) {
        AlertDialog(
            onDismissRequest = { showInstallConfirm = false },
            containerColor = p.surface,
            title = { Text("Install Rowlet v${updateState.version}?", color = p.textPrimary) },
            text = {
                Text(
                    updateState.note.ifBlank { "This will ask for your fingerprint before installing the update." },
                    style = MaterialTheme.typography.bodyMedium,
                    color = p.textSecondary,
                )
            },
            confirmButton = {
                TextButton(onClick = {
                    showInstallConfirm = false
                    onInstallUpdate(updateState.version)
                }) {
                    Text("Confirm & Install", color = p.cool)
                }
            },
            dismissButton = {
                TextButton(onClick = { showInstallConfirm = false }) {
                    Text("Cancel", color = p.textMuted)
                }
            },
        )
    }
}
