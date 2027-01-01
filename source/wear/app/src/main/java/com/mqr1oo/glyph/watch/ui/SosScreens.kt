package com.mqr1oo.glyph.watch.ui

import android.net.Uri
import android.os.VibrationEffect
import android.os.VibratorManager
import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.Send
import androidx.compose.material.icons.filled.Warning
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.scale
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.navigation.NavHostController
import androidx.wear.compose.material3.Button
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.ListHeader
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.ScreenScaffold
import androidx.wear.compose.material3.SurfaceTransformation
import androidx.wear.compose.material3.Text
import androidx.wear.compose.material3.lazy.transformedHeight
import com.mqr1oo.glyph.watch.Glyph
import com.mqr1oo.glyph.watch.Kind
import com.mqr1oo.glyph.watch.Link
import com.mqr1oo.glyph.watch.compassPoint
import com.mqr1oo.glyph.watch.formatAge
import com.mqr1oo.glyph.watch.formatDistance
import kotlinx.coroutines.launch

/**
 * Your SOS. Held for three seconds to start, so it never goes out from a
 * brush of the sleeve; held for two to stop. GLYPH keeps sending it, with
 * the position of the moment, until it is stopped (here, on the phone or on
 * GLYPH itself).
 */
@Composable
fun SosScreen() {
    val s = glyphState()
    val on = s.sos != 0
    val online = s.link == Link.ONLINE
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val hold = remember { Animatable(0f) }
    val holdMs = if (on) 2000 else 3000
    // A finished hold changes [on], which restarts the gesture before its
    // release is seen: the ring empties here instead.
    LaunchedEffect(on) { hold.snapTo(0f) }

    val pulse = rememberInfiniteTransition(label = "sos")
    val beat = pulse.animateFloat(
        initialValue = 1f, targetValue = if (on) 1.08f else 1f,
        animationSpec = infiniteRepeatable(tween(700, easing = LinearEasing), RepeatMode.Reverse), label = "beat",
    )

    fun buzz(effect: VibrationEffect) {
        context.getSystemService(VibratorManager::class.java)?.defaultVibrator?.vibrate(effect)
    }

    ScreenScaffold {
        Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
            val track = MaterialTheme.colorScheme.outlineVariant
            Canvas(Modifier.fillMaxSize().padding(5.dp)) {
                val stroke = 7.dp.toPx()
                drawArc(track, 0f, 360f, false, style = Stroke(stroke))
                if (hold.value > 0f) {
                    drawArc(
                        if (on) Color.White else GlyphColors.Danger, -90f, 360f * hold.value, false,
                        style = Stroke(stroke, cap = StrokeCap.Round),
                    )
                }
            }
            Column(
                Modifier.fillMaxSize().padding(start = 26.dp, end = 26.dp, top = 42.dp, bottom = 30.dp),
                horizontalAlignment = Alignment.CenterHorizontally,
                verticalArrangement = Arrangement.SpaceBetween,
            ) {
                Text(
                    when {
                        s.stealth -> "STEALTH: radio silent"
                        !online -> "GLYPH not linked"
                        s.sos == 1 -> "Sending · round ${s.sosInfo}"
                        s.sos == 2 -> "Next round in ${s.sosInfo} s"
                        else -> "Your position, to the team"
                    },
                    style = MaterialTheme.typography.labelSmall,
                    color = if (on) GlyphColors.Danger else MaterialTheme.colorScheme.onSurfaceVariant,
                    textAlign = TextAlign.Center,
                )
                Box(
                    Modifier
                        .size(96.dp)
                        .scale(beat.value)
                        .clip(CircleShape)
                        .background(if (on) GlyphColors.Danger else MaterialTheme.colorScheme.errorContainer)
                        .pointerInput(on, online, s.stealth) {
                            if (!online || s.stealth) return@pointerInput
                            detectTapGestures(onPress = {
                                val job = scope.launch {
                                    hold.snapTo(0f)
                                    hold.animateTo(1f, tween(holdMs, easing = LinearEasing))
                                    buzz(VibrationEffect.createWaveform(longArrayOf(0, 300, 120, 300), -1))
                                    if (on) Glyph.stopSos() else Glyph.startSos()
                                }
                                tryAwaitRelease()
                                job.cancel()
                                scope.launch { hold.animateTo(0f, tween(250)) }
                            })
                        },
                    contentAlignment = Alignment.Center,
                ) {
                    Text(
                        "SOS",
                        style = MaterialTheme.typography.displaySmall,
                        fontWeight = FontWeight.Bold,
                        color = if (on) Color.White else GlyphColors.Danger,
                    )
                }
                Text(
                    if (on) "Hold 2 s to stop" else "Hold 3 s to send",
                    style = MaterialTheme.typography.labelMedium,
                    color = Color.White,
                )
            }
        }
    }
}

/** The last SOS a teammate sent: who, where, and the way there. */
@Composable
fun SosAlertScreen(nav: NavHostController) {
    val s = glyphState()
    val sos = s.messages.lastOrNull { it.kind == Kind.SOS }
    val who = sos?.sender?.ifBlank { null }
    val mate = s.mates.firstOrNull { it.name == who }
    LaunchedEffect(sos) { sos?.let { Glyph.markSosSeen(it) } }

    GlyphList { spec ->
        item {
            ListHeader(
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
                contentColor = GlyphColors.Danger,
            ) {
                Icon(Icons.Filled.Warning, contentDescription = null, modifier = Modifier.size(16.dp))
                Text(" ${who ?: "SOS"}")
            }
        }
        item {
            Column(
                Modifier.fillMaxWidth().padding(horizontal = 14.dp).transformedHeight(this, spec),
                horizontalAlignment = Alignment.CenterHorizontally,
            ) {
                Text(
                    if (sos == null) "No SOS heard." else "${who ?: "A teammate"} needs help",
                    style = MaterialTheme.typography.titleMedium,
                    textAlign = TextAlign.Center,
                )
                if (sos != null) {
                    Text(
                        sos.body,
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                        textAlign = TextAlign.Center,
                    )
                    Text(
                        "Heard at ${sos.time}" + (mate?.let { " · position " + formatAge(it.ageS) } ?: ""),
                        style = MaterialTheme.typography.bodyExtraSmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
            }
        }
        if (mate != null && mate.located) {
            item {
                Button(
                    onClick = { nav.navigate("find/" + Uri.encode(mate.name)) },
                    modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                    transformation = SurfaceTransformation(spec),
                    colors = ButtonDefaults.buttonColors(containerColor = GlyphColors.Danger, contentColor = Color.White,
                        secondaryContentColor = Color.White, iconColor = Color.White),
                    icon = { ArrowIcon(0f, Color.White, Modifier.size(20.dp)) },
                    secondaryLabel = { Text("${formatDistance(mate.distM)} ${compassPoint(mate.bearing)}") },
                    label = { Text("Find ${mate.name}") },
                )
            }
        }
        if (sos != null) {
            item {
                Button(
                    onClick = { nav.navigate("reply") },
                    enabled = s.link == Link.ONLINE && !s.stealth,
                    modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                    transformation = SurfaceTransformation(spec),
                    colors = ButtonDefaults.filledTonalButtonColors(),
                    icon = { Icon(Icons.AutoMirrored.Filled.Send, contentDescription = null) },
                    label = { Text("Answer") },
                )
            }
        }
    }
}
