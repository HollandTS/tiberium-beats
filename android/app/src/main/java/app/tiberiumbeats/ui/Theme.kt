// Tiberium Beats - colors and theme.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.ui

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color

object TbColors {
    val Tiberium = Color(0xFF3DFF7A)
    val TiberiumDim = Color(0xFF1E7A3C)
    val Amber = Color(0xFFFFB020)
    val Background = Color(0xFF0A0E0B)
    val Surface = Color(0xFF141B16)
    val SurfaceHigh = Color(0xFF1E2721)
    val StepOff = Color(0xFF232C26)
    val StepOffAlt = Color(0xFF2C3730)
    val Text = Color(0xFFE6F2E9)
    val TextDim = Color(0xFF8DA393)
    val Danger = Color(0xFFFF5A4E)
}

@Composable
fun TiberiumTheme(content: @Composable () -> Unit) {
    MaterialTheme(
        colorScheme = darkColorScheme(
            primary = TbColors.Tiberium,
            onPrimary = Color.Black,
            secondary = TbColors.Amber,
            onSecondary = Color.Black,
            background = TbColors.Background,
            onBackground = TbColors.Text,
            surface = TbColors.Surface,
            onSurface = TbColors.Text,
            surfaceVariant = TbColors.SurfaceHigh,
            onSurfaceVariant = TbColors.TextDim,
            surfaceContainer = TbColors.Surface,
            surfaceContainerHigh = TbColors.SurfaceHigh,
            surfaceContainerLow = TbColors.Surface,
            error = TbColors.Danger,
        ),
        content = content
    )
}
