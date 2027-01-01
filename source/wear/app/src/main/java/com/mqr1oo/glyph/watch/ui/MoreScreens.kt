package com.mqr1oo.glyph.watch.ui

import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Close
import androidx.compose.material.icons.filled.Delete
import androidx.compose.material.icons.filled.LocationOn
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.navigation.NavHostController
import androidx.wear.compose.material3.AlertDialog
import androidx.wear.compose.material3.AlertDialogDefaults
import androidx.wear.compose.material3.Button
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.ListHeader
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.SurfaceTransformation
import androidx.wear.compose.material3.Text
import androidx.wear.compose.material3.lazy.transformedHeight
import com.mqr1oo.glyph.watch.Demo
import com.mqr1oo.glyph.watch.Glyph
import com.mqr1oo.glyph.watch.Link
import com.mqr1oo.glyph.watch.formatDuration
import java.util.Locale

/**
 * GLYPH itself, in one place: its readings, what can be changed on it, the
 * device, and the link. (Status and Controls used to be two screens that
 * showed half of the same things twice.)
 */
@Composable
fun GlyphScreen(nav: NavHostController) {
    val s = glyphState()
    val context = LocalContext.current
    var confirmForget by remember { mutableStateOf(false) }
    val appVersion = remember { context.packageManager.getPackageInfo(context.packageName, 0).versionName }
    val online = s.link == Link.ONLINE
    val canChange = online && s.ready && !s.locked

    GlyphList { spec ->
        item {
            ListHeader(
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
            ) { Text(s.name.ifBlank { "GLYPH" }, maxLines = 1, overflow = TextOverflow.Ellipsis) }
        }
        if (Glyph.demo && Demo.badge) item { Pill("DEMO", GlyphColors.Warn, Modifier.padding(bottom = 4.dp)) }
        if (!online) item { LinkCard(s.link, Modifier.padding(bottom = 6.dp)) }
        if (online && s.locked) {
            item {
                Text(
                    "Update GLYPH firmware via USB.",
                    style = MaterialTheme.typography.bodySmall,
                    color = GlyphColors.Warn,
                    textAlign = TextAlign.Center,
                    modifier = Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 4.dp),
                )
            }
        }

        // The readings, big
        item {
            TileRow {
                StatTile(if (s.battery >= 0) "${s.battery}%" else "–", if (s.charging) "Charging" else "Battery", GlyphColors.Ok) {
                    BatteryIcon(s.battery, s.charging, it.size(width = 22.dp, height = 12.dp))
                }
                StatTile(if (s.fix) "${s.sats}" else "–", if (s.fix) "Satellites" else "No fix", if (s.fix) GlyphColors.Ok else GlyphColors.Warn) {
                    Icon(Icons.Filled.LocationOn, contentDescription = null, tint = if (s.fix) GlyphColors.Ok else GlyphColors.Warn, modifier = it)
                }
            }
        }
        s.env?.let { e ->
            item {
                TileRow(Modifier.padding(top = 6.dp)) {
                    StatTile(String.format(Locale.US, "%.1f°", e.tempC), "Temp", GlyphColors.Warn) { ThermoIcon(GlyphColors.Warn, it) }
                    StatTile("${e.humidity}%", "Humidity", GlyphColors.Teal) { DropIcon(GlyphColors.Teal, it) }
                }
            }
        }

        controlItems(s, spec, canChange)

        // The device
        item {
            InfoCard(Modifier.padding(top = 6.dp)) {
                if (s.fix) {
                    InfoRow("Position", String.format(Locale.US, "%.5f, %.5f", s.lat, s.lon), stacked = true)
                }
                s.env?.let { e ->
                    InfoRow("Health", if (e.health == "OK") "All good" else e.health, if (e.health == "OK") GlyphColors.Label2 else GlyphColors.Warn)
                    InfoRow("Card", if (e.sd) "In" else "None")
                    InfoRow("Running", formatDuration(e.uptimeS))
                }
                if (s.version.isNotBlank()) InfoRow("Firmware", s.version)
                InfoRow("Link", linkWords(s.link), linkColor(s.link))
            }
        }

        if (Glyph.demo) {
            item {
                Button(
                    onClick = {
                        Demo.stop()
                        nav.navigate("connect") { popUpTo(0) }
                    },
                    modifier = Modifier.fillMaxWidth().padding(top = 6.dp).transformedHeight(this, spec),
                    transformation = SurfaceTransformation(spec),
                    colors = ButtonDefaults.filledTonalButtonColors(),
                    icon = { Icon(Icons.Filled.Close, contentDescription = null) },
                    label = { Text("Leave the demo", maxLines = 1) },
                )
            }
        } else {
            item {
                Button(
                    onClick = { Glyph.retry(context) },
                    modifier = Modifier.fillMaxWidth().padding(top = 6.dp).transformedHeight(this, spec),
                    transformation = SurfaceTransformation(spec),
                    colors = ButtonDefaults.filledTonalButtonColors(),
                    icon = { Icon(Icons.Filled.Refresh, contentDescription = null) },
                    label = { Text("Link again", maxLines = 1) },
                )
            }
            item {
                Button(
                    onClick = { confirmForget = true },
                    modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                    transformation = SurfaceTransformation(spec),
                    colors = ButtonDefaults.outlinedButtonColors(),
                    border = ButtonDefaults.outlinedButtonBorder(enabled = true),
                    icon = { Icon(Icons.Filled.Delete, contentDescription = null, tint = GlyphColors.Danger) },
                    label = { Text("Forget GLYPH", maxLines = 1) },
                )
            }
        }
        item {
            Text(
                "GLYPH Watch $appVersion",
                style = MaterialTheme.typography.bodyExtraSmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                modifier = Modifier.padding(top = 6.dp),
            )
        }
    }

    AlertDialog(
        visible = confirmForget,
        onDismissRequest = { confirmForget = false },
        title = { Text("Forget GLYPH?") },
        text = { Text("The watch stops linking to it. Link it again from the first screen.") },
        confirmButton = {
            AlertDialogDefaults.ConfirmButton(onClick = {
                confirmForget = false
                Glyph.forget(context)
                nav.navigate("connect") { popUpTo(0) }
            })
        },
        dismissButton = {
            AlertDialogDefaults.DismissButton(onClick = { confirmForget = false }) {
                Icon(Icons.Filled.Close, contentDescription = "Cancel")
            }
        },
    )
}
