package com.mqr1oo.glyph.watch.ui

import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color
import androidx.wear.compose.material3.ColorScheme
import androidx.wear.compose.material3.MaterialTheme

// The phone app's palette (dashboard/glyph.css): black, iOS blue, green for
// good, amber for stale, red for SOS.
object GlyphColors {
    val Accent = Color(0xFF0A84FF)
    val Teal = Color(0xFF64D2FF)
    val Ok = Color(0xFF30D158)
    val Warn = Color(0xFFFF9F0A)
    val Danger = Color(0xFFFF453A)
    val Surface = Color(0xFF1C1C1E)
    val SurfaceHigh = Color(0xFF2C2C2E)
    val Label2 = Color(0xFFAEAEB2)
    val Line = Color(0xFF3A3A3C)
}

private val scheme = ColorScheme(
    primary = GlyphColors.Accent,
    primaryDim = Color(0xFF0060C0),
    primaryContainer = Color(0xFF0B2B4A),
    onPrimary = Color.White,
    onPrimaryContainer = Color(0xFFB3D7FF),
    secondary = GlyphColors.Teal,
    secondaryDim = Color(0xFF3A9CC4),
    secondaryContainer = Color(0xFF12313D),
    onSecondary = Color.Black,
    onSecondaryContainer = Color(0xFFC9EEFF),
    tertiary = GlyphColors.Ok,
    tertiaryDim = Color(0xFF22A044),
    tertiaryContainer = Color(0xFF0E3A1A),
    onTertiary = Color.Black,
    onTertiaryContainer = Color(0xFFB6F2C5),
    surfaceContainerLow = Color(0xFF121214),
    surfaceContainer = GlyphColors.Surface,
    surfaceContainerHigh = GlyphColors.SurfaceHigh,
    onSurface = Color.White,
    onSurfaceVariant = GlyphColors.Label2,
    outline = Color(0xFF636366),
    outlineVariant = GlyphColors.Line,
    background = Color.Black,
    onBackground = Color.White,
    error = GlyphColors.Danger,
    errorDim = Color(0xFFC4302A),
    errorContainer = Color(0xFF5C1712),
    onError = Color.White,
    onErrorContainer = Color(0xFFFFDAD6),
)

@Composable
fun GlyphTheme(content: @Composable () -> Unit) {
    MaterialTheme(colorScheme = scheme, content = content)
}
