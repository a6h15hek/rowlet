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
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import home.rowlet.app.data.CheckStatus
import home.rowlet.app.data.CheckupItem
import home.rowlet.app.ui.components.CompactChip
import home.rowlet.app.ui.theme.LocalRowletPalette

@Composable
fun CheckupScreen(
    items: List<CheckupItem>,
    running: Boolean,
    reportSentNote: String?,
    onRunCheckup: () -> Unit,
    onRepair: (String) -> Unit,
    onSendReportToMac: () -> Unit,
    onBack: () -> Unit,
) {
    val p = LocalRowletPalette.current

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
}
