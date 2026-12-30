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
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.ArrowBack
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
import home.rowlet.app.data.TalkItem
import home.rowlet.app.ui.theme.LocalRowletPalette
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

@Composable
fun TalksScreen(
    talksKnown: Boolean,
    talks: List<TalkItem>,
    lastHeard: String,
    lastSaid: String,
    onBack: () -> Unit,
) {
    val p = LocalRowletPalette.current
    val fmt = SimpleDateFormat("HH:mm", Locale.getDefault())

    Column(
        modifier = Modifier
            .fillMaxSize()
            .background(p.bg)
            .statusBarsPadding()
            .navigationBarsPadding()
            .padding(horizontal = 16.dp, vertical = 12.dp),
    ) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            verticalAlignment = Alignment.CenterVertically,
        ) {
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
                Text(
                    text = "Last hour",
                    style = MaterialTheme.typography.headlineMedium,
                    color = p.textPrimary,
                )
                Text(
                    text = "Talks are deleted after 1 hour",
                    style = MaterialTheme.typography.bodySmall,
                    color = p.textMuted,
                )
            }
        }
        Spacer(Modifier.height(16.dp))

        if (!talksKnown && (lastHeard.isNotBlank() || lastSaid.isNotBlank())) {
            Surface(
                modifier = Modifier.fillMaxWidth(),
                shape = RoundedCornerShape(18.dp),
                color = p.surface,
            ) {
                Column(modifier = Modifier.padding(14.dp)) {
                    Text(
                        text = "Only the latest talk is reported right now",
                        style = MaterialTheme.typography.labelMedium,
                        color = p.textMuted,
                    )
                    Spacer(Modifier.height(6.dp))
                    if (lastHeard.isNotBlank()) {
                        Text("You: $lastHeard", style = MaterialTheme.typography.bodyMedium, color = p.textPrimary)
                    }
                    if (lastSaid.isNotBlank()) {
                        Spacer(Modifier.height(4.dp))
                        Text("Rowlet: $lastSaid", style = MaterialTheme.typography.bodyMedium, color = p.cool)
                    }
                }
            }
            Spacer(Modifier.height(12.dp))
            Text(
                text = "Full hourly talk history appears once Rowlet reports it.",
                style = MaterialTheme.typography.bodySmall,
                color = p.textMuted,
            )
        } else if (talks.isEmpty()) {
            Box(modifier = Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
                Text(
                    text = if (talksKnown) "Quiet hour — nothing said yet." else "Not known yet.",
                    style = MaterialTheme.typography.bodyMedium,
                    color = p.textMuted,
                )
            }
        } else {
            LazyColumn(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                items(talks) { item ->
                    Surface(
                        modifier = Modifier.fillMaxWidth(),
                        shape = RoundedCornerShape(18.dp),
                        color = p.surface,
                    ) {
                        Column(modifier = Modifier.padding(14.dp)) {
                            Row(
                                modifier = Modifier.fillMaxWidth(),
                                horizontalArrangement = Arrangement.SpaceBetween,
                            ) {
                                Text(
                                    text = fmt.format(Date(item.atSec * 1000L)),
                                    style = MaterialTheme.typography.labelMedium,
                                    color = p.textMuted,
                                )
                                if (item.did.isNotBlank()) {
                                    Text(
                                        text = item.did,
                                        style = MaterialTheme.typography.labelSmall,
                                        color = p.warm,
                                    )
                                }
                            }
                            if (item.heard.isNotBlank()) {
                                Spacer(Modifier.height(6.dp))
                                Text(
                                    text = item.heard,
                                    style = MaterialTheme.typography.titleMedium,
                                    color = p.textPrimary,
                                )
                            }
                            if (item.said.isNotBlank()) {
                                Spacer(Modifier.height(4.dp))
                                Text(
                                    text = item.said,
                                    style = MaterialTheme.typography.bodyMedium,
                                    color = p.cool,
                                )
                            }
                        }
                    }
                }
            }
        }
    }
}
