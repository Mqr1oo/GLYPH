package com.mqr1oo.glyph.watch.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.wear.compose.foundation.lazy.TransformingLazyColumnScope
import androidx.wear.compose.material3.ListHeader
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.SurfaceTransformation
import androidx.wear.compose.material3.SwitchButton
import androidx.wear.compose.material3.Text
import androidx.wear.compose.material3.TextButton
import androidx.wear.compose.material3.TextButtonDefaults
import androidx.wear.compose.material3.lazy.TransformationSpec
import androidx.wear.compose.material3.lazy.transformedHeight
import com.mqr1oo.glyph.watch.Glyph
import com.mqr1oo.glyph.watch.GlyphState
import com.mqr1oo.glyph.watch.formatDistance
import kotlinx.coroutines.delay

private val MODES = listOf(
    "Normal" to "All on",
    "Eco" to "Saver",
    "Stealth" to "Silent",
)

/**
 * What the phone app can change on GLYPH, from the wrist, as part of the
 * GLYPH screen: encryption, the mode, the track, and its three buttons.
 * Every GLYPH relays the team's messages in Normal and Eco: there is no
 * relay mode to pick.
 */
fun TransformingLazyColumnScope.controlItems(s: GlyphState, spec: TransformationSpec, enabled: Boolean) {
    item {
        ListHeader(
            modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
            transformation = SurfaceTransformation(spec),
        ) { Text("Radio", style = MaterialTheme.typography.titleSmall) }
    }
    item {
        SwitchButton(
            checked = s.secure,
            onCheckedChange = { Glyph.setSecure(it) },
            enabled = enabled,
            modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
            transformation = SurfaceTransformation(spec),
            secondaryLabel = {
                Text(
                    if (s.secure) "${s.team.ifBlank { "Team" }} only" else "Public",
                    maxLines = 1, overflow = TextOverflow.Ellipsis,
                )
            },
            label = { Text("Encryption") },
        )
    }
    // Two to a row: three side by side cut the names on a round screen.
    for (row in MODES.indices.chunked(2)) {
        item {
            TileRow(Modifier.padding(top = if (row.first() == 0) 2.dp else 6.dp, bottom = 2.dp)) {
                for (i in row) {
                    val (name, what) = MODES[i]
                    ChoiceTile(name, what, selected = s.powerMode == i, enabled = enabled) {
                        if (s.powerMode != i) Glyph.setPower(i)
                    }
                }
            }
        }
    }
    item {
        RecordSwitch(s, enabled, Modifier.fillMaxWidth().transformedHeight(this, spec), SurfaceTransformation(spec))
    }

    item {
        ListHeader(
            modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
            transformation = SurfaceTransformation(spec),
        ) { Text("GLYPH's buttons", style = MaterialTheme.typography.titleSmall) }
    }
    item {
        Row(
            Modifier.fillMaxWidth().transformedHeight(this, spec),
            horizontalArrangement = Arrangement.spacedBy(8.dp, Alignment.CenterHorizontally),
        ) {
            for (key in listOf("A", "B", "C")) {
                TextButton(
                    onClick = { Glyph.press(key) },
                    onLongClick = { Glyph.press(key + "L") },
                    onLongClickLabel = "Hold $key",
                    enabled = enabled,
                    colors = TextButtonDefaults.filledTonalTextButtonColors(),
                ) { Text(key, style = MaterialTheme.typography.titleMedium) }
            }
        }
    }
    item {
        Text(
            "Tap to press, hold to hold.",
            style = MaterialTheme.typography.bodyExtraSmall,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
            textAlign = TextAlign.Center,
            modifier = Modifier.fillMaxWidth().padding(top = 2.dp),
        )
    }
}

/**
 * Recording only shows on the next status tick; until then the switch shows
 * what was asked, and gives up after a while if GLYPH did not follow.
 */
@Composable
private fun RecordSwitch(s: GlyphState, enabled: Boolean, modifier: Modifier, transformation: SurfaceTransformation) {
    var asked by remember { mutableStateOf<Boolean?>(null) }
    LaunchedEffect(s.recording) { asked = null }
    LaunchedEffect(asked) {
        if (asked != null) {
            delay(12_000)
            asked = null
        }
    }
    val rec = asked ?: s.recording
    SwitchButton(
        checked = rec,
        onCheckedChange = {
            asked = it
            Glyph.setRecording(it)
        },
        enabled = enabled,
        modifier = modifier,
        transformation = transformation,
        secondaryLabel = {
            Text(
                when {
                    s.recording -> formatDistance(s.recM.toInt())
                    rec -> "Starting…"
                    else -> "To the card"
                },
                maxLines = 1, overflow = TextOverflow.Ellipsis,
            )
        },
        label = { Text("Record track") },
    )
}
