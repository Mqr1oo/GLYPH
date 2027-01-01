package com.mqr1oo.glyph.watch.ui

import android.net.Uri
import android.os.VibrationEffect
import android.os.VibratorManager
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.rotate
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.navigation.NavHostController
import androidx.wear.compose.foundation.lazy.items
import androidx.wear.compose.material3.Button
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.ListHeader
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.ScreenScaffold
import androidx.wear.compose.material3.SurfaceTransformation
import androidx.wear.compose.material3.Text
import androidx.wear.compose.material3.lazy.transformedHeight
import com.mqr1oo.glyph.watch.Mate
import com.mqr1oo.glyph.watch.compassPoint
import com.mqr1oo.glyph.watch.formatAge
import com.mqr1oo.glyph.watch.formatDistance
import kotlin.math.abs
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.ui.text.style.TextOverflow
import androidx.wear.compose.material3.CircularProgressIndicator
import com.mqr1oo.glyph.watch.Glyph
import com.mqr1oo.glyph.watch.Link
import com.mqr1oo.glyph.watch.signalWords
import kotlinx.coroutines.delay
import java.util.Locale

@Composable
fun TeamScreen(nav: NavHostController) {
    val s = glyphState()
    val heading by rememberHeading(s.lat, s.lon, s.fix)
    // An answer can take a while: twenty seconds of listening after a ping.
    var now by remember { mutableLongStateOf(System.currentTimeMillis()) }
    LaunchedEffect(s.pingAt) {
        while (true) {
            now = System.currentTimeMillis()
            delay(1000)
        }
    }
    val waiting = s.pingAt > 0 && now - s.pingAt < 20_000
    val canPing = s.link == Link.ONLINE && !s.stealth

    GlyphList { spec ->
        item {
            ListHeader(
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
            ) { Text(if (s.team.isNotBlank()) "Team ${s.team}" else "Team") }
        }
        item {
            Box(Modifier.fillMaxWidth(0.86f).aspectRatio(1f).transformedHeight(this, spec)) {
                Radar(s.mates, heading, Modifier.fillMaxSize())
            }
        }
        if (!s.fix && s.mates.isNotEmpty()) {
            item {
                Text(
                    "GLYPH has no GPS fix: distances come back with it.",
                    style = MaterialTheme.typography.bodySmall,
                    color = GlyphColors.Warn,
                    textAlign = TextAlign.Center,
                    modifier = Modifier.padding(horizontal = 12.dp).transformedHeight(this, spec),
                )
            }
        }
        if (s.mates.isEmpty()) {
            item {
                Text(
                    "No teammates heard yet. They appear when their GLYPH sends a message or answers a ping.",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    textAlign = TextAlign.Center,
                    modifier = Modifier.padding(horizontal = 12.dp).transformedHeight(this, spec),
                )
            }
        }
        items(s.mates, key = { it.name }) { m ->
            MateButton(
                m, heading,
                Modifier.fillMaxWidth().transformedHeight(this, spec), SurfaceTransformation(spec),
            ) { nav.navigate("find/" + Uri.encode(m.name)) }
        }

        // Who hears me: a range ping, here with the team it is about.
        item {
            ListHeader(
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
            ) { Text("Who hears me?", style = MaterialTheme.typography.titleSmall) }
        }
        item {
            Button(
                onClick = { Glyph.ping() },
                enabled = canPing && !waiting,
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
                colors = ButtonDefaults.filledTonalButtonColors(),
                icon = {
                    if (waiting) CircularProgressIndicator(Modifier.size(22.dp))
                    else PingIcon(MaterialTheme.colorScheme.secondary, Modifier.size(22.dp))
                },
                secondaryLabel = {
                    Text(
                        when {
                            s.stealth -> "STEALTH: radio silent"
                            waiting -> "Listening…"
                            s.pingAt > 0 && s.pongs.isEmpty() -> "Nobody answered"
                            s.pingAt > 0 -> "${s.pongs.size} answered"
                            else -> "Signal of each one"
                        },
                        maxLines = 1, overflow = TextOverflow.Ellipsis,
                    )
                },
                label = { Text(if (s.pingAt == 0L) "Ping the team" else "Ping again") },
            )
        }
        items(s.pongs.size) { i ->
            val p = s.pongs[i]
            val mate = s.mates.firstOrNull { it.name == p.name }
            Button(
                onClick = { if (mate?.located == true) nav.navigate("find/" + Uri.encode(p.name)) },
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
                colors = ButtonDefaults.outlinedButtonColors(),
                border = ButtonDefaults.outlinedButtonBorder(enabled = true),
                icon = { PingIcon(signalColor(p.snr), Modifier.size(22.dp)) },
                secondaryLabel = {
                    Text(
                        "${p.rssi} dBm · ${String.format(Locale.US, "%.0f", p.snr)} dB" +
                            (mate?.takeIf { it.located }?.let { " · " + formatDistance(it.distM) } ?: ""),
                        maxLines = 1, overflow = TextOverflow.Ellipsis,
                    )
                },
                label = { Text("${p.name} · ${signalWords(p.rssi, p.snr)}", maxLines = 1, overflow = TextOverflow.Ellipsis) },
            )
        }
    }
}

private fun signalColor(snr: Float) = when {
    snr >= 5f -> GlyphColors.Ok
    snr >= -5f -> GlyphColors.Teal
    snr >= -12f -> GlyphColors.Warn
    else -> GlyphColors.Danger
}

@Composable
private fun MateButton(m: Mate, heading: Float?, modifier: Modifier, transformation: SurfaceTransformation, onClick: () -> Unit) {
    Button(
        onClick = onClick,
        modifier = modifier,
        transformation = transformation,
        enabled = true,
        colors = ButtonDefaults.filledTonalButtonColors(),
        icon = {
            if (m.located) {
                ArrowIcon(
                    if (heading != null) turnTo(m.bearing.toFloat(), heading) else m.bearing.toFloat(),
                    ageColor(m.ageS), Modifier.size(22.dp),
                )
            } else {
                RadarIcon(MaterialTheme.colorScheme.onSurfaceVariant, Modifier.size(20.dp))
            }
        },
        secondaryLabel = {
            Text(
                (if (m.located) "${formatDistance(m.distM)} ${compassPoint(m.bearing)} · " else "") + formatAge(m.ageS),
                maxLines = 1, overflow = TextOverflow.Ellipsis,
            )
        },
        label = { Text(m.name, maxLines = 1, overflow = TextOverflow.Ellipsis) },
    )
}

/**
 * One teammate, full screen: an arrow to walk along and how far. A short
 * tick on the wrist when the arrow points straight ahead.
 */
@Composable
fun FindScreen(name: String) {
    val s = glyphState()
    val mate = s.mates.firstOrNull { it.name == name }
    val heading by rememberHeading(s.lat, s.lon, s.fix)
    val context = LocalContext.current
    var aligned by remember { mutableStateOf(false) }

    val angle: Float? = mate?.takeIf { it.located }?.let { m ->
        if (heading != null) turnTo(m.bearing.toFloat(), heading!!) else m.bearing.toFloat()
    }
    val nowAligned = heading != null && angle != null && abs(angle) < 10f
    LaunchedEffect(nowAligned) {
        if (nowAligned && !aligned) {
            context.getSystemService(VibratorManager::class.java)?.defaultVibrator
                ?.vibrate(VibrationEffect.createPredefined(VibrationEffect.EFFECT_TICK))
        }
        aligned = nowAligned
    }

    ScreenScaffold {
        val ring = MaterialTheme.colorScheme.outlineVariant
        val color = when {
            mate == null -> MaterialTheme.colorScheme.onSurfaceVariant
            nowAligned -> GlyphColors.Ok
            else -> ageColor(mate.ageS)
        }
        Box(Modifier.fillMaxSize()) {
            // The rim, with north on it while the compass works.
            Canvas(Modifier.fillMaxSize().padding(4.dp)) {
                val r = size.minDimension / 2f
                drawCircle(ring, r, style = Stroke(2.dp.toPx()))
                heading?.let { h ->
                    rotate(-h, center) {
                        drawLine(
                            GlyphColors.Danger, Offset(center.x, center.y - r + 1.dp.toPx()),
                            Offset(center.x, center.y - r + 10.dp.toPx()), strokeWidth = 3.dp.toPx(),
                        )
                    }
                }
            }
            Column(
                Modifier.fillMaxSize().padding(top = 26.dp, bottom = 24.dp),
                horizontalAlignment = Alignment.CenterHorizontally,
            ) {
                Text(
                    name, style = MaterialTheme.typography.titleMedium, maxLines = 1,
                    overflow = TextOverflow.Ellipsis, modifier = Modifier.padding(horizontal = 40.dp),
                )
                Canvas(Modifier.fillMaxWidth().weight(1f).padding(vertical = 4.dp)) {
                    if (angle != null) arrow(angle, color, size.minDimension * 0.92f)
                }
                when {
                    mate == null -> Text("Not heard", style = MaterialTheme.typography.titleSmall)
                    !mate.located -> Text("No position", style = MaterialTheme.typography.titleSmall)
                    else -> Text(formatDistance(mate.distM), style = MaterialTheme.typography.numeralSmall, color = Color.White)
                }
                Text(
                    when {
                        mate == null -> ""
                        heading == null && mate.located -> "${compassPoint(mate.bearing)} · no compass, N is up"
                        else -> "seen " + formatAge(mate.ageS)
                    },
                    style = MaterialTheme.typography.bodyExtraSmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
        }
    }
}
