package com.mqr1oo.glyph.watch.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.size
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.rotate
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.drawText
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.mqr1oo.glyph.watch.Mate
import com.mqr1oo.glyph.watch.formatDistance
import kotlin.math.cos
import kotlin.math.min
import kotlin.math.sin

/** Fresh, a while ago, long ago: how much to trust a teammate's dot. */
fun ageColor(ageS: Long): Color = when {
    ageS < 300 -> GlyphColors.Accent
    ageS < 1800 -> GlyphColors.Warn
    else -> Color(0xFF8E8E93)
}

private val SCALES = intArrayOf(100, 200, 500, 1000, 2000, 5000, 10_000, 20_000, 50_000, 100_000)

/** The outer ring's distance: the first round number past the farthest teammate. */
fun radarScale(farthestM: Int): Int = SCALES.firstOrNull { it >= farthestM * 1.1 } ?: SCALES.last()

/**
 * The team around you: you in the middle, the top of the watch is where you
 * face (north when there is no compass), each teammate where they are. The
 * distance runs on a square-root scale, so a teammate 300 m away does not sit
 * on top of you when another is 3 km out; the inner rings are a ninth and
 * four ninths of the outer one.
 */
@Composable
fun Radar(mates: List<Mate>, heading: Float?, modifier: Modifier = Modifier) {
    val measurer = rememberTextMeasurer()
    val label = TextStyle(color = Color.White, fontSize = 11.sp, fontWeight = FontWeight.Medium)
    val dim = TextStyle(color = GlyphColors.Label2, fontSize = 9.sp)
    val north = TextStyle(color = GlyphColors.Danger, fontSize = 11.sp, fontWeight = FontWeight.Bold)
    Canvas(modifier) {
        val r = min(size.width, size.height) / 2f
        val c = center
        val located = mates.filter { it.located }
        val scale = radarScale(located.maxOfOrNull { it.distM } ?: 0)
        val face = heading ?: 0f

        drawCircle(Color(0xFF0A0A0C), r, c)
        for (i in 1..3) {
            drawCircle(GlyphColors.Line, r * i / 3f - 1f, c, style = Stroke(1.dp.toPx()))
        }
        // Ticks every 30 degrees, turning with the watch.
        rotate(-face, c) {
            for (k in 0 until 12) {
                val a = Math.toRadians(k * 30.0)
                val outer = r - 2.dp.toPx()
                val inner = r - (if (k % 3 == 0) 9 else 5).dp.toPx()
                drawLine(
                    if (k == 0) GlyphColors.Danger else GlyphColors.Label2.copy(alpha = 0.6f),
                    Offset(c.x + sin(a).toFloat() * inner, c.y - cos(a).toFloat() * inner),
                    Offset(c.x + sin(a).toFloat() * outer, c.y - cos(a).toFloat() * outer),
                    strokeWidth = (if (k == 0) 2.5f else 1.5f).dp.toPx(), cap = StrokeCap.Round,
                )
            }
        }
        // N, kept upright.
        val na = Math.toRadians(-face.toDouble())
        val nr = r - 18.dp.toPx()
        val nText = measurer.measure("N", north)
        drawText(nText, topLeft = Offset(
            c.x + sin(na).toFloat() * nr - nText.size.width / 2f,
            c.y - cos(na).toFloat() * nr - nText.size.height / 2f,
        ))

        // You: a dot and the way you face.
        val fov = Path().apply {
            moveTo(c.x, c.y)
            lineTo(c.x - r * 0.28f, c.y - r * 0.62f)
            lineTo(c.x + r * 0.28f, c.y - r * 0.62f)
            close()
        }
        if (heading != null) drawPath(fov, GlyphColors.Accent.copy(alpha = 0.10f))
        drawCircle(Color.White, 4.5.dp.toPx(), c)
        drawCircle(GlyphColors.Accent, 3.dp.toPx(), c)

        // The scale, on the outer ring.
        val sText = measurer.measure(formatDistance(scale), dim)
        drawText(sText, topLeft = Offset(c.x - sText.size.width / 2f, c.y + r - 3.dp.toPx() - sText.size.height - 10.dp.toPx()))

        // Teammates.
        val reach = r - 14.dp.toPx()
        for (m in located) {
            val a = Math.toRadians((m.bearing - face).toDouble())
            val d = kotlin.math.sqrt(min(1.0, m.distM.toDouble() / scale)) * reach
            val p = Offset(c.x + (sin(a) * d).toFloat(), c.y - (cos(a) * d).toFloat())
            val col = ageColor(m.ageS)
            drawCircle(col.copy(alpha = 0.25f), 9.dp.toPx(), p)
            drawCircle(col, 5.dp.toPx(), p)
            val t = measurer.measure(m.name.take(8), label)
            val below = p.y + 8.dp.toPx() + t.size.height < size.height
            drawText(t, topLeft = Offset(
                (p.x - t.size.width / 2f).coerceIn(0f, size.width - t.size.width),
                if (below) p.y + 8.dp.toPx() else p.y - 8.dp.toPx() - t.size.height,
            ))
        }
    }
}

/** A big arrow turned by [angle] degrees (0 = straight up, ahead). */
fun DrawScope.arrow(angle: Float, color: Color, length: Float, c: Offset = center) {
    rotate(angle, c) {
        val h = length / 2f
        val w = length * 0.34f
        val path = Path().apply {
            moveTo(c.x, c.y - h)
            lineTo(c.x + w, c.y + h * 0.78f)
            lineTo(c.x, c.y + h * 0.42f)
            lineTo(c.x - w, c.y + h * 0.78f)
            close()
        }
        drawPath(path, color)
    }
}

@Composable
fun ArrowIcon(angle: Float, color: Color, modifier: Modifier = Modifier) {
    Canvas(modifier) { arrow(angle, color, size.minDimension * 0.9f) }
}

/** A small battery, filled to [percent]. */
@Composable
fun BatteryIcon(percent: Int, charging: Boolean, modifier: Modifier = Modifier) {
    Canvas(modifier) {
        val w = size.width
        val h = size.height
        val body = Size(w * 0.86f, h * 0.62f)
        val top = Offset(0f, (h - body.height) / 2f)
        val stroke = 1.4.dp.toPx()
        val col = when {
            charging -> GlyphColors.Ok
            percent in 0..15 -> GlyphColors.Danger
            else -> Color.White
        }
        drawRoundRect(col, top, body, CornerRadius(2.dp.toPx()), style = Stroke(stroke))
        drawRoundRect(col, Offset(body.width + 1.dp.toPx(), h / 2f - h * 0.12f), Size(w * 0.08f, h * 0.24f), CornerRadius(1.dp.toPx()))
        val inset = stroke * 1.6f
        val fill = (body.width - inset * 2) * (percent.coerceIn(0, 100) / 100f)
        if (fill > 0) drawRoundRect(col, top + Offset(inset, inset), Size(fill, body.height - inset * 2), CornerRadius(1.dp.toPx()))
    }
}

/** Three arcs: a ping going out. */
@Composable
fun PingIcon(color: Color, modifier: Modifier = Modifier) {
    Canvas(modifier) {
        val c = Offset(size.width * 0.5f, size.height * 0.62f)
        drawCircle(color, size.minDimension * 0.08f, c)
        for (i in 1..3) {
            val rr = size.minDimension * (0.16f + i * 0.13f)
            drawArc(
                color.copy(alpha = 1f - i * 0.2f), startAngle = -135f, sweepAngle = 90f, useCenter = false,
                topLeft = Offset(c.x - rr, c.y - rr), size = Size(rr * 2, rr * 2),
                style = Stroke(size.minDimension * 0.07f, cap = StrokeCap.Round),
            )
        }
    }
}

/** Concentric rings and a dot: the team radar. */
@Composable
fun RadarIcon(color: Color, modifier: Modifier = Modifier) {
    Canvas(modifier) {
        val r = size.minDimension / 2f
        drawCircle(color, r * 0.9f, center, style = Stroke(r * 0.12f))
        drawCircle(color, r * 0.5f, center, style = Stroke(r * 0.12f))
        drawCircle(color, r * 0.16f, center)
        drawCircle(color, r * 0.16f, center + Offset(r * 0.45f, -r * 0.55f))
    }
}

/** An open book. */
@Composable
fun BookIcon(color: Color, modifier: Modifier = Modifier) {
    Canvas(modifier) {
        val w = size.width
        val h = size.height
        val stroke = Stroke(size.minDimension * 0.08f, cap = StrokeCap.Round)
        val page = Path().apply {
            moveTo(w * 0.5f, h * 0.3f)
            quadraticTo(w * 0.3f, h * 0.18f, w * 0.08f, h * 0.24f)
            lineTo(w * 0.08f, h * 0.8f)
            quadraticTo(w * 0.3f, h * 0.74f, w * 0.5f, h * 0.86f)
            quadraticTo(w * 0.7f, h * 0.74f, w * 0.92f, h * 0.8f)
            lineTo(w * 0.92f, h * 0.24f)
            quadraticTo(w * 0.7f, h * 0.18f, w * 0.5f, h * 0.3f)
            close()
        }
        drawPath(page, color, style = stroke)
        drawLine(color, Offset(w * 0.5f, h * 0.3f), Offset(w * 0.5f, h * 0.86f), stroke.width)
    }
}

/** GLYPH's three buttons, side by side. */
@Composable
fun KeysIcon(color: Color, modifier: Modifier = Modifier) {
    Canvas(modifier) {
        val r = size.minDimension * 0.13f
        for (i in 0..2) {
            val c = Offset(size.width * (0.2f + i * 0.3f), size.height * 0.5f)
            if (i == 1) drawCircle(color, r, c) else drawCircle(color, r, c, style = Stroke(r * 0.55f))
        }
    }
}

/** A thermometer. */
@Composable
fun ThermoIcon(color: Color, modifier: Modifier = Modifier) {
    Canvas(modifier) {
        val w = size.width
        val h = size.height
        val stroke = Stroke(size.minDimension * 0.11f, cap = StrokeCap.Round)
        drawLine(color, Offset(w * 0.5f, h * 0.12f), Offset(w * 0.5f, h * 0.62f), stroke.width * 2.2f, StrokeCap.Round)
        drawLine(Color.Black, Offset(w * 0.5f, h * 0.12f), Offset(w * 0.5f, h * 0.62f), stroke.width, StrokeCap.Round)
        drawCircle(color, size.minDimension * 0.2f, Offset(w * 0.5f, h * 0.74f))
        drawLine(color, Offset(w * 0.5f, h * 0.4f), Offset(w * 0.5f, h * 0.74f), stroke.width, StrokeCap.Round)
    }
}

/** A drop of water. */
@Composable
fun DropIcon(color: Color, modifier: Modifier = Modifier) {
    Canvas(modifier) {
        val w = size.width
        val h = size.height
        val drop = Path().apply {
            moveTo(w * 0.5f, h * 0.08f)
            cubicTo(w * 0.5f, h * 0.08f, w * 0.16f, h * 0.48f, w * 0.16f, h * 0.64f)
            cubicTo(w * 0.16f, h * 0.84f, w * 0.32f, h * 0.94f, w * 0.5f, h * 0.94f)
            cubicTo(w * 0.68f, h * 0.94f, w * 0.84f, h * 0.84f, w * 0.84f, h * 0.64f)
            cubicTo(w * 0.84f, h * 0.48f, w * 0.5f, h * 0.08f, w * 0.5f, h * 0.08f)
            close()
        }
        drawPath(drop, color)
    }
}

/** The recording dot, with a ring. */
@Composable
fun RecDot(modifier: Modifier = Modifier.size(22.dp)) {
    Canvas(modifier) {
        drawCircle(GlyphColors.Danger.copy(alpha = 0.25f), size.minDimension / 2f)
        drawCircle(GlyphColors.Danger, size.minDimension * 0.27f)
    }
}
