package com.kristel.bartender

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.PathEffect
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.clipPath
import com.kristel.bartender.ui.theme.Bar

/** One coloured band in the glass. [fill] 0..1 draws a band that is still pouring. */
data class GlassLayer(val color: Color, val ml: Float, val fill: Float = 1f)

/**
 * A tumbler drawn to scale: [capacityMl] is a full glass (with ice), bands stack from the bottom
 * in the order given. A dashed rim line marks full; [overfill] turns it red.
 * Used by the menu, the custom drink page and the pour screen.
 */
@Composable
fun Glass(
    layers: List<GlassLayer>,
    capacityMl: Float,
    modifier: Modifier = Modifier,
    overfill: Boolean = false,
    showIce: Boolean = true,
) {
    Canvas(modifier.aspectRatio(0.74f)) {
        val stroke = size.width * 0.035f
        val top = size.height * 0.04f
        val bottom = size.height - stroke
        val topHalf = size.width / 2f - stroke
        val bottomHalf = topHalf * 0.8f
        val cx = size.width / 2f
        // Leave headroom above the rim line so an overfilled custom drink still shows
        val rimY = top + (bottom - top) * 0.1f
        val innerH = bottom - rimY
        fun halfAt(y: Float) = bottomHalf + (topHalf - bottomHalf) * ((bottom - y) / (bottom - top))

        val inside = Path().apply {
            moveTo(cx - topHalf, top)
            lineTo(cx + topHalf, top)
            lineTo(cx + bottomHalf, bottom)
            lineTo(cx - bottomHalf, bottom)
            close()
        }

        // Glass body tint
        drawPath(inside, Bar.Surface)

        clipPath(inside) {
            // Liquid bands, bottom up
            var y = bottom
            layers.forEach { layer ->
                val h = (layer.ml * layer.fill.coerceIn(0f, 1f) / capacityMl) * innerH
                if (h <= 0.5f) return@forEach
                val y0 = (y - h).coerceAtLeast(top)
                drawRect(layer.color, topLeft = Offset(0f, y0), size = Size(size.width, y - y0))
                // Thin dark line between bands so pale tonic still shows on white
                drawLine(Bar.Ink.copy(alpha = 0.25f), Offset(0f, y0), Offset(size.width, y0), strokeWidth = stroke * 0.25f)
                y = y0
            }
            // A few ice cubes in the bottom half
            if (showIce) {
                val cube = size.width * 0.24f
                listOf(0.30f to 0.80f, 0.62f to 0.74f, 0.42f to 0.56f, 0.66f to 0.46f).forEach { (fx, fy) ->
                    val c = Offset(size.width * fx, rimY + innerH * fy)
                    drawRoundRect(
                        Color.White.copy(alpha = 0.45f),
                        topLeft = c - Offset(cube / 2, cube / 2),
                        size = Size(cube, cube),
                        cornerRadius = CornerRadius(cube * 0.18f),
                    )
                    drawRoundRect(
                        Bar.Ink.copy(alpha = 0.18f),
                        topLeft = c - Offset(cube / 2, cube / 2),
                        size = Size(cube, cube),
                        cornerRadius = CornerRadius(cube * 0.18f),
                        style = Stroke(width = stroke * 0.3f),
                    )
                }
            }
        }

        // Rim line = full glass
        val rimHalf = halfAt(rimY)
        drawLine(
            if (overfill) Bar.Danger else Bar.Muted,
            Offset(cx - rimHalf, rimY),
            Offset(cx + rimHalf, rimY),
            strokeWidth = stroke * (if (overfill) 0.7f else 0.45f),
            pathEffect = PathEffect.dashPathEffect(floatArrayOf(stroke * 1.6f, stroke * 1.1f)),
        )

        // Glass outline: open top
        val outline = Path().apply {
            moveTo(cx - topHalf, top)
            lineTo(cx - bottomHalf, bottom)
            lineTo(cx + bottomHalf, bottom)
            lineTo(cx + topHalf, top)
        }
        drawPath(outline, Bar.Ink, style = Stroke(width = stroke, cap = StrokeCap.Round))
    }
}

/** Glass bands for a list of steps, merged so two pulls of gin are one band. */
fun layersFor(steps: List<PourStep>): List<GlassLayer> =
    steps.fold(mutableListOf<GlassLayer>()) { acc, s ->
        val last = acc.lastOrNull()
        if (last != null && last.color == s.liquid.color) acc[acc.lastIndex] = last.copy(ml = last.ml + s.ml)
        else acc += GlassLayer(s.liquid.color, s.ml.toFloat())
        acc
    }
