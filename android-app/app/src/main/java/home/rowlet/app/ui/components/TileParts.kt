package home.rowlet.app.ui.components

import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.Spring
import androidx.compose.animation.core.spring
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.ErrorOutline
import androidx.compose.material.icons.rounded.PowerSettingsNew
import androidx.compose.material.icons.rounded.Refresh
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Icon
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
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.hapticfeedback.HapticFeedbackType
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalHapticFeedback
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import home.rowlet.app.data.TileFeedback
import home.rowlet.app.data.TileStatus
import home.rowlet.app.ui.theme.LocalRowletPalette
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.roundToInt
import kotlin.math.sin

fun resolveTileStatus(
    isReachable: Boolean,
    isOn: Boolean,
    feedback: TileFeedback,
): TileStatus {
    if (feedback.status == TileStatus.WAITING) return TileStatus.WAITING
    if (feedback.status == TileStatus.FAILED) return TileStatus.FAILED
    if (!isReachable) return TileStatus.UNREACHABLE
    return if (isOn) TileStatus.ON else TileStatus.OFF
}

/**
 * Borderless tonal tile: depth comes purely from surface tone, zero template outlines.
 * Only active (ON) devices carry a gentle semantic tint (cool blue for cooling, warm amber for power/heat).
 */
@Composable
fun RowletTile(
    title: String,
    icon: ImageVector? = null,
    status: TileStatus,
    accent: Color,
    cornerRadius: Dp = 22.dp,
    tintWhenOn: Boolean = true,
    elevatedSurface: Boolean = false,
    feedback: TileFeedback = TileFeedback(),
    headerTrailing: (@Composable () -> Unit)? = null,
    modifier: Modifier = Modifier,
    content: @Composable ColumnScope.() -> Unit,
) {
    val p = LocalRowletPalette.current
    val baseBg = when (status) {
        TileStatus.FAILED -> p.errorContainer.copy(alpha = if (p.isDark) 0.72f else 0.85f)
        TileStatus.UNREACHABLE -> if (p.isDark) Color(0xFF0E1218) else Color(0xFFEAEEF4)
        TileStatus.ON -> if (tintWhenOn) {
            if (p.isDark) lerpColor(p.surface, accent, 0.13f) else lerpColor(p.surface, accent, 0.11f)
        } else {
            if (elevatedSurface) p.surfaceElevated else p.surface
        }
        else -> if (elevatedSurface) p.surfaceElevated else p.surface
    }
    val animBg by animateColorAsState(
        targetValue = baseBg,
        animationSpec = spring(stiffness = Spring.StiffnessMediumLow),
        label = "tileBg",
    )

    Surface(
        modifier = modifier,
        shape = RoundedCornerShape(cornerRadius),
        color = animBg,
        tonalElevation = 0.dp,
    ) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .padding(horizontal = 13.dp, vertical = 9.dp),
            verticalArrangement = Arrangement.SpaceBetween,
        ) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceBetween,
            ) {
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    modifier = Modifier.weight(1f),
                ) {
                    if (icon != null) {
                        val iconTint = when (status) {
                            TileStatus.ON -> accent
                            TileStatus.FAILED -> p.error
                            TileStatus.WAITING -> accent
                            TileStatus.OFF -> p.textMuted
                            TileStatus.UNREACHABLE -> p.textMuted.copy(alpha = 0.45f)
                        }
                        Icon(
                            imageVector = icon,
                            contentDescription = null,
                            tint = iconTint,
                            modifier = Modifier.size(16.dp),
                        )
                        Spacer(Modifier.width(6.dp))
                    }
                    Text(
                        text = title,
                        style = MaterialTheme.typography.titleSmall.copy(fontWeight = FontWeight.SemiBold),
                        color = if (status == TileStatus.UNREACHABLE) p.textMuted else p.textPrimary.copy(alpha = 0.92f),
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                }
                when (status) {
                    TileStatus.WAITING -> {
                        CircularProgressIndicator(
                            modifier = Modifier.size(16.dp),
                            strokeWidth = 2.dp,
                            color = accent,
                        )
                    }
                    TileStatus.FAILED -> {
                        Icon(
                            imageVector = Icons.Rounded.ErrorOutline,
                            contentDescription = "Failed",
                            tint = p.error,
                            modifier = Modifier.size(18.dp),
                        )
                    }
                    else -> headerTrailing?.invoke()
                }
            }
            Spacer(Modifier.height(6.dp))
            content()
            if (status == TileStatus.FAILED && feedback.retryAction != null) {
                Spacer(Modifier.height(8.dp))
                val haptic = LocalHapticFeedback.current
                Row(
                    modifier = Modifier
                        .clip(RoundedCornerShape(10.dp))
                        .background(p.error.copy(alpha = 0.18f))
                        .clickable {
                            haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                            feedback.retryAction.invoke()
                        }
                        .padding(horizontal = 10.dp, vertical = 6.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Icon(Icons.Rounded.Refresh, contentDescription = null, tint = p.error, modifier = Modifier.size(14.dp))
                    Spacer(Modifier.width(4.dp))
                    Text(
                        text = "Try again",
                        style = MaterialTheme.typography.labelMedium,
                        color = p.error,
                        maxLines = 1,
                    )
                }
            }
        }
    }
}

private fun lerpColor(a: Color, b: Color, t: Float): Color {
    val k = t.coerceIn(0f, 1f)
    return Color(
        red = a.red + (b.red - a.red) * k,
        green = a.green + (b.green - a.green) * k,
        blue = a.blue + (b.blue - a.blue) * k,
        alpha = a.alpha + (b.alpha - a.alpha) * k,
    )
}

@Composable
fun PowerIconButton(
    isOn: Boolean,
    enabled: Boolean,
    accent: Color,
    label: String,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val p = LocalRowletPalette.current
    val haptic = LocalHapticFeedback.current
    val bg by animateColorAsState(
        targetValue = when {
            !enabled -> p.offContainer.copy(alpha = 0.5f)
            isOn -> accent.copy(alpha = 0.24f)
            else -> if (p.isDark) Color(0xFF1F2733) else Color(0xFFE5EAF2)
        },
        animationSpec = spring(stiffness = Spring.StiffnessMedium),
        label = "pwrBg",
    )
    val fg by animateColorAsState(
        targetValue = when {
            !enabled -> p.textMuted.copy(alpha = 0.45f)
            isOn -> accent
            else -> p.textSecondary
        },
        animationSpec = spring(stiffness = Spring.StiffnessMedium),
        label = "pwrFg",
    )
    Box(
        modifier = modifier
            .size(38.dp)
            .clip(CircleShape)
            .background(bg)
            .semantics {
                contentDescription = "$label ${if (isOn) "on" else "off"}"
                role = Role.Switch
            }
            .clickable(enabled = enabled) {
                haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                onClick()
            },
        contentAlignment = Alignment.Center,
    ) {
        Icon(
            imageVector = Icons.Rounded.PowerSettingsNew,
            contentDescription = null,
            tint = fg,
            modifier = Modifier.size(19.dp),
        )
    }
}

@Composable
fun CompactChip(
    text: String,
    selected: Boolean,
    accent: Color,
    enabled: Boolean = true,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val p = LocalRowletPalette.current
    val haptic = LocalHapticFeedback.current
    val bg by animateColorAsState(
        targetValue = when {
            selected && enabled -> accent.copy(alpha = 0.24f)
            else -> if (p.isDark) Color(0x28FFFFFF) else Color(0x14000000)
        },
        animationSpec = spring(stiffness = Spring.StiffnessMedium),
        label = "chipBg",
    )
    val fg = when {
        !enabled -> p.textMuted.copy(alpha = 0.5f)
        selected -> accent
        else -> p.textSecondary
    }
    Box(
        modifier = modifier
            .heightIn(min = 30.dp)
            .clip(RoundedCornerShape(10.dp))
            .background(bg)
            .clickable(enabled = enabled) {
                haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                onClick()
            }
            .padding(horizontal = 7.dp, vertical = 4.dp),
        contentAlignment = Alignment.Center,
    ) {
        Text(
            text = text,
            style = MaterialTheme.typography.labelSmall.copy(
                fontWeight = if (selected) FontWeight.Bold else FontWeight.Medium,
            ),
            color = fg,
            maxLines = 1,
            softWrap = false,
            overflow = TextOverflow.Ellipsis,
        )
    }
}

@Composable
fun GeminiRingBadge(
    percent: Int,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val p = LocalRowletPalette.current
    val color = if (percent < 20) p.warm else p.cool
    Row(
        modifier = modifier
            .clip(RoundedCornerShape(99.dp))
            .background(if (p.isDark) Color(0xFF141A24) else Color(0xFFE7ECF4))
            .semantics {
                contentDescription = "Gemini limit $percent percent left"
                role = Role.Button
            }
            .clickable { onClick() }
            .padding(start = 6.dp, end = 10.dp, top = 5.dp, bottom = 5.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(modifier = Modifier.size(26.dp), contentAlignment = Alignment.Center) {
            Canvas(modifier = Modifier.fillMaxSize()) {
                val sw = 2.6.dp.toPx()
                val inset = sw / 2f
                val sz = Size(size.width - sw, size.height - sw)
                drawArc(
                    color = p.border,
                    startAngle = 0f,
                    sweepAngle = 360f,
                    useCenter = false,
                    topLeft = Offset(inset, inset),
                    size = sz,
                    style = Stroke(width = sw),
                )
                drawArc(
                    color = color,
                    startAngle = -90f,
                    sweepAngle = 360f * (percent / 100f).coerceIn(0f, 1f),
                    useCenter = false,
                    topLeft = Offset(inset, inset),
                    size = sz,
                    style = Stroke(width = sw, cap = StrokeCap.Round),
                )
            }
            Text(
                text = "$percent",
                style = MaterialTheme.typography.labelSmall.copy(fontSize = 9.sp, fontWeight = FontWeight.Bold),
                color = p.textPrimary,
                maxLines = 1,
            )
        }
        Spacer(Modifier.width(6.dp))
        Text(
            text = "Gemini",
            style = MaterialTheme.typography.labelSmall.copy(fontWeight = FontWeight.SemiBold),
            color = p.textSecondary,
            maxLines = 1,
        )
    }
}

@Composable
fun TemperatureDial(
    temp: Int,
    minTemp: Int = 16,
    maxTemp: Int = 30,
    enabled: Boolean,
    accent: Color,
    onTempChange: (Int) -> Unit,
    modifier: Modifier = Modifier,
) {
    val p = LocalRowletPalette.current
    val haptic = LocalHapticFeedback.current
    val startAngle = 140f
    val sweepAngle = 260f
    var previewTemp by remember(temp) { mutableStateOf(temp) }
    var dragging by remember { mutableStateOf(false) }
    val shownTemp = if (dragging) previewTemp else temp
    val frac = ((shownTemp - minTemp).toFloat() / (maxTemp - minTemp)).coerceIn(0f, 1f)

    fun angleToTemp(pos: Offset, size: Size): Int {
        val dx = pos.x - size.width / 2f
        val dy = pos.y - size.height / 2f
        var deg = Math.toDegrees(atan2(dy.toDouble(), dx.toDouble())).toFloat()
        if (deg < 0f) deg += 360f
        var rel = deg - startAngle
        if (rel < 0f) rel += 360f
        val clamped = rel.coerceIn(0f, sweepAngle)
        return (minTemp + (clamped / sweepAngle) * (maxTemp - minTemp)).roundToInt().coerceIn(minTemp, maxTemp)
    }

    Box(
        modifier = modifier
            .semantics { contentDescription = "Air conditioner temperature $shownTemp degrees" }
            .pointerInput(enabled, temp) {
                if (!enabled) return@pointerInput
                detectTapGestures { offset ->
                    val next = angleToTemp(offset, Size(size.width.toFloat(), size.height.toFloat()))
                    if (next != temp) {
                        haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                        previewTemp = next
                        onTempChange(next)
                    }
                }
            }
            .pointerInput(enabled, temp) {
                if (!enabled) return@pointerInput
                detectDragGestures(
                    onDragStart = {
                        dragging = true
                        previewTemp = temp
                    },
                    onDragEnd = {
                        dragging = false
                        if (previewTemp != temp) onTempChange(previewTemp)
                    },
                    onDragCancel = {
                        dragging = false
                        previewTemp = temp
                    },
                ) { change, _ ->
                    val next = angleToTemp(change.position, Size(size.width.toFloat(), size.height.toFloat()))
                    if (next != previewTemp) {
                        previewTemp = next
                        haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                    }
                }
            },
        contentAlignment = Alignment.Center,
    ) {
        Canvas(modifier = Modifier.fillMaxSize()) {
            val stroke = 6.dp.toPx()
            val inset = stroke / 2f + 2.dp.toPx()
            val arcSize = Size(size.width - inset * 2, size.height - inset * 2)
            val topLeft = Offset(inset, inset)
            drawArc(
                color = if (p.isDark) Color(0x28FFFFFF) else Color(0x18000000),
                startAngle = startAngle,
                sweepAngle = sweepAngle,
                useCenter = false,
                topLeft = topLeft,
                size = arcSize,
                style = Stroke(width = stroke, cap = StrokeCap.Round),
            )
            if (enabled) {
                drawArc(
                    color = accent,
                    startAngle = startAngle,
                    sweepAngle = sweepAngle * frac,
                    useCenter = false,
                    topLeft = topLeft,
                    size = arcSize,
                    style = Stroke(width = stroke, cap = StrokeCap.Round),
                )
                val rad = Math.toRadians((startAngle + sweepAngle * frac).toDouble())
                val cx = size.width / 2f + (arcSize.width / 2f) * cos(rad).toFloat()
                val cy = size.height / 2f + (arcSize.height / 2f) * sin(rad).toFloat()
                drawCircle(color = p.textPrimary, radius = stroke * 0.8f, center = Offset(cx, cy))
                drawCircle(color = accent, radius = stroke * 0.4f, center = Offset(cx, cy))
            }
        }
        Column(horizontalAlignment = Alignment.CenterHorizontally) {
            Text(
                text = if (enabled) "$shownTemp°" else "--",
                style = MaterialTheme.typography.displayLarge.copy(fontSize = 36.sp, lineHeight = 38.sp),
                color = if (enabled) p.textPrimary else p.textMuted,
                maxLines = 1,
            )
            Text(
                text = "16–30°",
                style = MaterialTheme.typography.labelSmall,
                color = p.textMuted,
                maxLines = 1,
            )
        }
    }
}

@Composable
fun FormatTimer(sec: Int): String {
    val s = sec.coerceAtLeast(0)
    val h = s / 3600
    val m = (s % 3600) / 60
    val rem = s % 60
    return if (h > 0) "%d:%02d:%02d".format(h, m, rem) else "%d:%02d".format(m, rem)
}

/**
 * Thinner bespoke slider with a floating percentage pill that appears only while dragging.
 */
@Composable
fun SlimSlider(
    value: Float,
    valueRange: ClosedFloatingPointRange<Float> = 0f..100f,
    enabled: Boolean,
    accent: Color,
    label: String = "Level",
    onValueChange: (Float) -> Unit,
    onValueChangeFinished: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val p = LocalRowletPalette.current
    var dragging by remember { mutableStateOf(false) }
    val frac = ((value - valueRange.start) / (valueRange.endInclusive - valueRange.start)).coerceIn(0f, 1f)

    Box(
        modifier = modifier
            .height(28.dp)
            .fillMaxWidth()
            .semantics {
                contentDescription = "$label ${value.roundToInt()} percent"
            }
            .pointerInput(enabled, valueRange) {
                if (!enabled) return@pointerInput
                detectTapGestures { offset ->
                    val f = (offset.x / size.width.coerceAtLeast(1)).coerceIn(0f, 1f)
                    onValueChange(valueRange.start + f * (valueRange.endInclusive - valueRange.start))
                    onValueChangeFinished()
                }
            }
            .pointerInput(enabled, valueRange) {
                if (!enabled) return@pointerInput
                detectDragGestures(
                    onDragStart = { dragging = true },
                    onDragEnd = { dragging = false; onValueChangeFinished() },
                    onDragCancel = { dragging = false; onValueChangeFinished() },
                ) { change, _ ->
                    val f = (change.position.x / size.width.coerceAtLeast(1)).coerceIn(0f, 1f)
                    onValueChange(valueRange.start + f * (valueRange.endInclusive - valueRange.start))
                }
            },
        contentAlignment = Alignment.Center,
    ) {
        Canvas(modifier = Modifier.fillMaxSize()) {
            val cy = size.height / 2f
            val trackH = 3.5.dp.toPx()
            val pad = 7.dp.toPx()
            val usable = (size.width - pad * 2).coerceAtLeast(1f)
            val thumbX = pad + usable * frac
            drawLine(
                color = if (p.isDark) Color(0x30FFFFFF) else Color(0x1E000000),
                start = Offset(pad, cy),
                end = Offset(size.width - pad, cy),
                strokeWidth = trackH,
                cap = StrokeCap.Round,
            )
            drawLine(
                color = if (enabled) accent else p.off,
                start = Offset(pad, cy),
                end = Offset(thumbX, cy),
                strokeWidth = trackH,
                cap = StrokeCap.Round,
            )
            drawCircle(
                color = if (enabled) accent.copy(alpha = 0.25f) else Color.Transparent,
                radius = (if (dragging) 13.dp else 9.dp).toPx(),
                center = Offset(thumbX, cy),
            )
            drawCircle(
                color = if (enabled) p.textPrimary else p.textMuted,
                radius = (if (dragging) 7.dp else 5.5.dp).toPx(),
                center = Offset(thumbX, cy),
            )
        }
        AnimatedVisibility(
            visible = dragging,
            enter = fadeIn(),
            exit = fadeOut(),
            modifier = Modifier
                .align(Alignment.TopCenter)
                .offset { IntOffset(0, -56) },
        ) {
            Box(
                modifier = Modifier
                    .clip(RoundedCornerShape(99.dp))
                    .background(accent)
                    .padding(horizontal = 8.dp, vertical = 2.dp),
            ) {
                Text(
                    text = "${value.roundToInt()}%",
                    style = MaterialTheme.typography.labelSmall.copy(fontWeight = FontWeight.Bold),
                    color = p.bg,
                )
            }
        }
    }
}
