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
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.ArrowBack
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import home.rowlet.app.data.AppUiState
import home.rowlet.app.data.PhoneCapabilities
import home.rowlet.app.ui.components.CompactChip
import home.rowlet.app.ui.theme.LocalRowletPalette

@Composable
fun SettingsScreen(
    ui: AppUiState,
    direction: DesignDirection,
    capabilities: PhoneCapabilities = PhoneCapabilities(),
    onCapabilityChange: (String, Boolean) -> Unit = { _, _ -> },
    locationHomeSaved: Boolean = false,
    locationDistanceText: String = "",
    locationWishText: String = "",
    locationStatusNote: String = "",
    onSetHomeHere: () -> Unit = {},
    onClearLocationWish: () -> Unit = {},
    liveVoiceStatusText: String = "",
    wakeWordStatusText: String = "",
    onDirectionChange: (DesignDirection) -> Unit,
    onToggleTheme: (Boolean) -> Unit,
    onSaveLanHost: (String) -> Unit,
    onOpenWidgets: () -> Unit = {},
    onPair: (String, String) -> Unit,
    onBack: () -> Unit,
) {
    val p = LocalRowletPalette.current
    var hostInput by remember(ui.lanHost) { mutableStateOf(ui.lanHost) }
    var bridgeInput by remember { mutableStateOf("192.168.1.x:18088") }
    var apiKeyInput by remember { mutableStateOf("") }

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
            Text("Settings", style = MaterialTheme.typography.headlineMedium, color = p.textPrimary)
        }

        // Look
        Surface(shape = RoundedCornerShape(18.dp), color = p.surface, modifier = Modifier.fillMaxWidth()) {
            Column(modifier = Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Text("APPEARANCE", style = MaterialTheme.typography.labelMedium, color = p.textMuted)
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.SpaceBetween,
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Text("Dark mode", style = MaterialTheme.typography.titleMedium, color = p.textPrimary)
                    Switch(
                        checked = ui.isDark,
                        onCheckedChange = onToggleTheme,
                        colors = SwitchDefaults.colors(checkedThumbColor = p.bg, checkedTrackColor = p.cool),
                    )
                }
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    CompactChip(
                        text = "Obsidian Console",
                        selected = direction == DesignDirection.OBSIDIAN_CONSOLE,
                        accent = p.cool,
                        onClick = { onDirectionChange(DesignDirection.OBSIDIAN_CONSOLE) },
                        modifier = Modifier.weight(1f),
                    )
                    CompactChip(
                        text = "Tactile Glass",
                        selected = direction == DesignDirection.TACTILE_GLASS,
                        accent = p.cool,
                        onClick = { onDirectionChange(DesignDirection.TACTILE_GLASS) },
                        modifier = Modifier.weight(1f),
                    )
                }
                Button(
                    onClick = onOpenWidgets,
                    colors = ButtonDefaults.buttonColors(containerColor = p.surfaceElevated, contentColor = p.textPrimary),
                    shape = RoundedCornerShape(12.dp),
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Text("Preview & pin home screen widgets")
                }
            }
        }

        // Home connection
        Surface(shape = RoundedCornerShape(18.dp), color = p.surface, modifier = Modifier.fillMaxWidth()) {
            Column(modifier = Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Text("HOME ADDRESS", style = MaterialTheme.typography.labelMedium, color = p.textMuted)
                Box(
                    modifier = Modifier
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(12.dp))
                        .background(p.bg)
                        .padding(horizontal = 12.dp, vertical = 12.dp),
                ) {
                    BasicTextField(
                        value = hostInput,
                        onValueChange = { hostInput = it },
                        singleLine = true,
                        textStyle = MaterialTheme.typography.bodyMedium.copy(color = p.textPrimary),
                        cursorBrush = SolidColor(p.cool),
                        modifier = Modifier.fillMaxWidth(),
                    )
                }
                Button(
                    onClick = { onSaveLanHost(hostInput) },
                    colors = ButtonDefaults.buttonColors(containerColor = p.cool, contentColor = p.bg),
                    shape = RoundedCornerShape(12.dp),
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Text("Save home address")
                }
            }
        }

        // Internet pairing
        Surface(shape = RoundedCornerShape(18.dp), color = p.surface, modifier = Modifier.fillMaxWidth()) {
            Column(modifier = Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Text("REMOTE PAIRING", style = MaterialTheme.typography.labelMedium, color = p.textMuted)
                Text(
                    text = if (ui.paired) "Paired for internet control." else "Not paired yet. Pair once on home Wi-Fi.",
                    style = MaterialTheme.typography.bodyMedium,
                    color = if (ui.paired) p.cool else p.textSecondary,
                )
                Box(
                    modifier = Modifier
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(12.dp))
                        .background(p.bg)
                        .padding(horizontal = 12.dp, vertical = 12.dp),
                ) {
                    BasicTextField(
                        value = bridgeInput,
                        onValueChange = { bridgeInput = it },
                        singleLine = true,
                        textStyle = MaterialTheme.typography.bodyMedium.copy(color = p.textPrimary),
                        cursorBrush = SolidColor(p.cool),
                        modifier = Modifier.fillMaxWidth(),
                    )
                }
                Box(
                    modifier = Modifier
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(12.dp))
                        .background(p.bg)
                        .padding(horizontal = 12.dp, vertical = 12.dp),
                ) {
                    if (apiKeyInput.isEmpty()) {
                        Text("Firebase API key (auto-filled when pairing door is open)", style = MaterialTheme.typography.bodySmall, color = p.textMuted)
                    }
                    BasicTextField(
                        value = apiKeyInput,
                        onValueChange = { apiKeyInput = it },
                        singleLine = true,
                        textStyle = MaterialTheme.typography.bodyMedium.copy(color = p.textPrimary),
                        cursorBrush = SolidColor(p.cool),
                        modifier = Modifier.fillMaxWidth(),
                    )
                }
                ui.pairingStatus?.let {
                    Text(it, style = MaterialTheme.typography.bodySmall, color = p.warm)
                }
                Button(
                    onClick = { onPair(bridgeInput, apiKeyInput) },
                    enabled = !ui.pairingBusy,
                    colors = ButtonDefaults.buttonColors(containerColor = p.warm, contentColor = p.bg),
                    shape = RoundedCornerShape(12.dp),
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Text(if (ui.pairingBusy) "Pairing…" else "Pair on home Wi-Fi")
                }
            }
        }

        // Location & Home (privacy-preserving geofence)
        Surface(shape = RoundedCornerShape(18.dp), color = p.surface, modifier = Modifier.fillMaxWidth()) {
            Column(modifier = Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Text("HOME & LOCATION", style = MaterialTheme.typography.labelMedium, color = p.textMuted)
                Text(
                    text = if (locationHomeSaved) {
                        if (locationDistanceText.isNotBlank()) "Home saved on this phone • $locationDistanceText" else "Home saved on this phone."
                    } else {
                        "Home is not set yet. Coordinates never leave this phone."
                    },
                    style = MaterialTheme.typography.bodyMedium,
                    color = if (locationHomeSaved) p.cool else p.textSecondary,
                )
                if (locationWishText.isNotBlank()) {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.SpaceBetween,
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        Text("Waiting: $locationWishText", style = MaterialTheme.typography.bodySmall, color = p.warm, modifier = Modifier.weight(1f))
                        Text(
                            "Cancel",
                            style = MaterialTheme.typography.labelMedium,
                            color = p.error,
                            modifier = Modifier
                                .clip(RoundedCornerShape(8.dp))
                                .clickable { onClearLocationWish() }
                                .padding(horizontal = 8.dp, vertical = 4.dp),
                        )
                    }
                } else {
                    Text(
                        "No waiting location wish (zero battery).",
                        style = MaterialTheme.typography.bodySmall,
                        color = p.textMuted,
                    )
                }
                if (locationStatusNote.isNotBlank()) {
                    Text(locationStatusNote, style = MaterialTheme.typography.bodySmall, color = p.textSecondary)
                }
                Button(
                    onClick = onSetHomeHere,
                    colors = ButtonDefaults.buttonColors(containerColor = p.cool, contentColor = p.bg),
                    shape = RoundedCornerShape(12.dp),
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Text(if (locationHomeSaved) "Update home to here" else "Set home here")
                }
            }
        }

        // Hands-free Live Voice & Lexa Wake Word status
        Surface(shape = RoundedCornerShape(18.dp), color = p.surface, modifier = Modifier.fillMaxWidth()) {
            Column(modifier = Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                Text("HANDS-FREE & \"LEXA\"", style = MaterialTheme.typography.labelMedium, color = p.textMuted)
                if (liveVoiceStatusText.isNotBlank()) {
                    Text(liveVoiceStatusText, style = MaterialTheme.typography.bodySmall, color = p.textSecondary)
                }
                if (wakeWordStatusText.isNotBlank()) {
                    Text(wakeWordStatusText, style = MaterialTheme.typography.bodySmall, color = p.textMuted)
                }
            }
        }

        // Phone Capabilities (each one is an explicit switch)
        Surface(shape = RoundedCornerShape(18.dp), color = p.surface, modifier = Modifier.fillMaxWidth()) {
            Column(modifier = Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                Text("PHONE AS SECOND BODY", style = MaterialTheme.typography.labelMedium, color = p.textMuted)
                Text(
                    text = "Permissions are asked only when needed. Raw GPS never leaves this phone.",
                    style = MaterialTheme.typography.bodySmall,
                    color = p.textSecondary,
                )
                Spacer(Modifier.height(4.dp))
                CapRow("Microphone", capabilities.mic) { onCapabilityChange("mic", it) }
                CapRow("Speaker", capabilities.speaker) { onCapabilityChange("speaker", it) }
                CapRow("Location (zone & km only)", capabilities.location) { onCapabilityChange("location", it) }
                CapRow("Battery level", capabilities.battery) { onCapabilityChange("battery", it) }
                CapRow("Torch", capabilities.torch) { onCapabilityChange("torch", it) }
                CapRow("Vibration", capabilities.vibrate) { onCapabilityChange("vibrate", it) }
                CapRow("Find my phone ring", capabilities.ring) { onCapabilityChange("ring", it) }
                CapRow("Movement & light sensors", capabilities.sensors) { onCapabilityChange("sensors", it) }
                CapRow("Camera (\"What is this?\")", capabilities.camera) { onCapabilityChange("camera", it) }
                CapRow("Notifications", capabilities.notifications) { onCapabilityChange("notifications", it) }
                CapRow("Listen for \"Lexa\" in background", capabilities.backgroundLexa) { onCapabilityChange("background_lexa", it) }
                CapRow("Fingerprint for restarts & Mac wishes", capabilities.biometricForMacAndRestart) { onCapabilityChange("biometric_lock", it) }
            }
        }
    }
}

@Composable
private fun CapRow(label: String, checked: Boolean, onChange: (Boolean) -> Unit) {
    val p = LocalRowletPalette.current
    Row(
        modifier = Modifier.fillMaxWidth(),
        horizontalArrangement = Arrangement.SpaceBetween,
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(label, style = MaterialTheme.typography.bodyMedium, color = p.textPrimary, modifier = Modifier.weight(1f))
        Switch(
            checked = checked,
            onCheckedChange = onChange,
            colors = SwitchDefaults.colors(checkedThumbColor = p.bg, checkedTrackColor = p.cool),
        )
    }
}
