package com.kristel.bartender.ui.theme

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable

// Always light: the robot runs outdoors, so no dark mode and no wallpaper colours.
private val BarColors = lightColorScheme(
    primary = Bar.Accent,
    onPrimary = Bar.OnAccent,
    secondary = Bar.Accent,
    onSecondary = Bar.OnAccent,
    background = Bar.Bg,
    onBackground = Bar.Ink,
    surface = Bar.Bg,
    onSurface = Bar.Ink,
    surfaceVariant = Bar.Surface,
    onSurfaceVariant = Bar.Muted,
    outline = Bar.Line,
    error = Bar.Danger,
)

@Composable
fun BartenderTheme(content: @Composable () -> Unit) {
    MaterialTheme(colorScheme = BarColors, typography = Typography, content = content)
}
