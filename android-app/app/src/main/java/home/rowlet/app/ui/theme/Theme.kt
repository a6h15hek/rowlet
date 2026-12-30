package home.rowlet.app.ui.theme

import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.ExperimentalTextApi
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.Font
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontVariation
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.sp
import home.rowlet.app.R

@OptIn(ExperimentalTextApi::class)
val NunitoFamily = FontFamily(
    Font(
        resId = R.font.nunito_variable,
        weight = FontWeight.Normal,
        variationSettings = FontVariation.Settings(FontVariation.weight(400)),
    ),
    Font(
        resId = R.font.nunito_variable,
        weight = FontWeight.Medium,
        variationSettings = FontVariation.Settings(FontVariation.weight(500)),
    ),
    Font(
        resId = R.font.nunito_variable,
        weight = FontWeight.SemiBold,
        variationSettings = FontVariation.Settings(FontVariation.weight(600)),
    ),
    Font(
        resId = R.font.nunito_variable,
        weight = FontWeight.Bold,
        variationSettings = FontVariation.Settings(FontVariation.weight(700)),
    ),
    Font(
        resId = R.font.nunito_variable,
        weight = FontWeight.ExtraBold,
        variationSettings = FontVariation.Settings(FontVariation.weight(800)),
    ),
)

val RowletTypography = Typography(
    displayLarge = TextStyle(
        fontFamily = NunitoFamily,
        fontWeight = FontWeight.Bold,
        fontSize = 36.sp,
        lineHeight = 40.sp,
        fontFeatureSettings = "tnum",
    ),
    headlineMedium = TextStyle(
        fontFamily = NunitoFamily,
        fontWeight = FontWeight.Bold,
        fontSize = 22.sp,
        lineHeight = 26.sp,
        fontFeatureSettings = "tnum",
    ),
    titleMedium = TextStyle(
        fontFamily = NunitoFamily,
        fontWeight = FontWeight.SemiBold,
        fontSize = 15.sp,
        lineHeight = 19.sp,
    ),
    titleSmall = TextStyle(
        fontFamily = NunitoFamily,
        fontWeight = FontWeight.SemiBold,
        fontSize = 13.sp,
        lineHeight = 16.sp,
    ),
    bodyMedium = TextStyle(
        fontFamily = NunitoFamily,
        fontWeight = FontWeight.Normal,
        fontSize = 13.sp,
        lineHeight = 17.sp,
    ),
    bodySmall = TextStyle(
        fontFamily = NunitoFamily,
        fontWeight = FontWeight.Medium,
        fontSize = 11.5.sp,
        lineHeight = 14.sp,
    ),
    labelMedium = TextStyle(
        fontFamily = NunitoFamily,
        fontWeight = FontWeight.SemiBold,
        fontSize = 11.sp,
        lineHeight = 13.sp,
        letterSpacing = 0.4.sp,
    ),
    labelSmall = TextStyle(
        fontFamily = NunitoFamily,
        fontWeight = FontWeight.Medium,
        fontSize = 10.5.sp,
        lineHeight = 12.sp,
        letterSpacing = 0.3.sp,
    ),
)

data class RowletPalette(
    val isDark: Boolean,
    val bg: Color,
    val surface: Color,
    val surfaceElevated: Color,
    val border: Color,
    val textPrimary: Color,
    val textSecondary: Color,
    val textMuted: Color,
    val cool: Color,         // Cooling / connected calm blue
    val coolContainer: Color,
    val warm: Color,         // Heat / active power / attention amber
    val warmContainer: Color,
    val off: Color,          // Neutral off grey
    val offContainer: Color,
    val error: Color,        // Failed state
    val errorContainer: Color,
    val eye: Color,          // Eye solid color
)

val DarkRowletPalette = RowletPalette(
    isDark = true,
    bg = Color(0xFF0A0D12),
    surface = Color(0xFF121720),
    surfaceElevated = Color(0xFF1A212E),
    border = Color(0xFF232C3B),
    textPrimary = Color(0xFFF2F5FA),
    textSecondary = Color(0xFFB4C0D2),
    textMuted = Color(0xFF7D8B9F),
    cool = Color(0xFF6BB7FF),
    coolContainer = Color(0xFF13263A),
    warm = Color(0xFFF4B15C),
    warmContainer = Color(0xFF332615),
    off = Color(0xFF6C7686),
    offContainer = Color(0xFF181D26),
    error = Color(0xFFFF7A7A),
    errorContainer = Color(0xFF3A1A1D),
    eye = Color(0xFFF2F6FC),
)

val LightRowletPalette = RowletPalette(
    isDark = false,
    bg = Color(0xFFF4F6FA),
    surface = Color(0xFFFFFFFF),
    surfaceElevated = Color(0xFFEAEEF5),
    border = Color(0xFFD5DCE8),
    textPrimary = Color(0xFF111827),
    textSecondary = Color(0xFF3F4B5E),
    textMuted = Color(0xFF5D6B80),
    cool = Color(0xFF1163B8),
    coolContainer = Color(0xFFE0EEFD),
    warm = Color(0xFFA85F08),
    warmContainer = Color(0xFFFBECDA),
    off = Color(0xFF5F6B7A),
    offContainer = Color(0xFFE7ECF3),
    error = Color(0xFFB92D2D),
    errorContainer = Color(0xFFFCE6E6),
    eye = Color(0xFF131922),
)

val LocalRowletPalette = staticCompositionLocalOf { DarkRowletPalette }

@Composable
fun RowletTheme(
    darkTheme: Boolean = isSystemInDarkTheme(),
    content: @Composable () -> Unit,
) {
    val palette = if (darkTheme) DarkRowletPalette else LightRowletPalette
    val colorScheme = if (darkTheme) {
        darkColorScheme(
            primary = palette.cool,
            onPrimary = Color(0xFF061A2E),
            secondary = palette.warm,
            background = palette.bg,
            surface = palette.surface,
            surfaceVariant = palette.surfaceElevated,
            onBackground = palette.textPrimary,
            onSurface = palette.textPrimary,
            onSurfaceVariant = palette.textSecondary,
            outline = palette.border,
            error = palette.error,
        )
    } else {
        lightColorScheme(
            primary = palette.cool,
            onPrimary = Color.White,
            secondary = palette.warm,
            background = palette.bg,
            surface = palette.surface,
            surfaceVariant = palette.surfaceElevated,
            onBackground = palette.textPrimary,
            onSurface = palette.textPrimary,
            onSurfaceVariant = palette.textSecondary,
            outline = palette.border,
            error = palette.error,
        )
    }

    CompositionLocalProvider(LocalRowletPalette provides palette) {
        MaterialTheme(
            colorScheme = colorScheme,
            typography = RowletTypography,
            content = content,
        )
    }
}
