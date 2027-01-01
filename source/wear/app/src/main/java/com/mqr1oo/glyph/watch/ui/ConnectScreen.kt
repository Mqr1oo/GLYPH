package com.mqr1oo.glyph.watch.ui

import android.Manifest
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothManager
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.provider.Settings
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Image
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material.icons.filled.Search
import androidx.compose.material.icons.filled.Settings
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.core.content.ContextCompat
import androidx.wear.compose.material3.Button
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.CircularProgressIndicator
import androidx.wear.compose.material3.CompactButton
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.SurfaceTransformation
import androidx.wear.compose.material3.Text
import androidx.wear.compose.material3.lazy.transformedHeight
import com.mqr1oo.glyph.watch.Demo
import com.mqr1oo.glyph.watch.Found
import com.mqr1oo.glyph.watch.Glyph
import com.mqr1oo.glyph.watch.Link
import com.mqr1oo.glyph.watch.R
import com.mqr1oo.glyph.watch.Scanner
import kotlinx.coroutines.delay

val NEEDED_PERMISSIONS = arrayOf(
    Manifest.permission.BLUETOOTH_SCAN,
    Manifest.permission.BLUETOOTH_CONNECT,
    Manifest.permission.POST_NOTIFICATIONS,
)

fun hasLinkPermissions(context: Context) = arrayOf(
    Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT,
).all { ContextCompat.checkSelfPermission(context, it) == PackageManager.PERMISSION_GRANTED }

/**
 * First run, in one step: the watch looks for GLYPH as soon as it opens,
 * links to it by itself when it is the only one near, and asks for the code
 * GLYPH shows. Only with several GLYPHs around is there a choice to make.
 */
@Composable
fun ConnectScreen(onLinked: () -> Unit) {
    val context = LocalContext.current
    val s = glyphState()
    val scanner = remember { Scanner(context) }
    val found = remember { mutableStateListOf<Found>() }
    var scanning by remember { mutableStateOf(false) }
    var searched by remember { mutableStateOf(false) }
    var chosen by remember { mutableStateOf<String?>(null) }
    var denied by remember { mutableStateOf(false) }
    val adapter = remember { context.getSystemService(BluetoothManager::class.java).adapter }
    var btOn by remember { mutableStateOf(adapter?.isEnabled == true) }

    fun scan() {
        chosen = null
        found.clear()
        searched = true
        scanning = true
    }

    val enableBt = rememberLauncherForActivityResult(ActivityResultContracts.StartActivityForResult()) {
        btOn = adapter?.isEnabled == true
        if (btOn) scan()
    }
    val ask = rememberLauncherForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) {
        denied = !hasLinkPermissions(context)
        if (!denied) {
            if (adapter?.isEnabled == true) scan()
            else enableBt.launch(Intent(BluetoothAdapter.ACTION_REQUEST_ENABLE))
        }
    }

    fun search() {
        when {
            !hasLinkPermissions(context) -> ask.launch(NEEDED_PERMISSIONS)
            adapter?.isEnabled != true -> enableBt.launch(Intent(BluetoothAdapter.ACTION_REQUEST_ENABLE))
            else -> scan()
        }
    }

    fun choose(f: Found) {
        scanning = false
        chosen = f.address
        Glyph.choose(context, f.address, f.pairing)
    }

    // Opening the screen is asking to link: look at once.
    LaunchedEffect(Unit) { search() }

    // Twenty seconds of looking, then the list stays as found.
    DisposableEffect(scanning) {
        if (scanning) {
            scanner.start { f ->
                val i = found.indexOfFirst { it.address == f.address }
                if (i >= 0) found[i] = f else found.add(f)
            }
        }
        onDispose { scanner.stop() }
    }
    LaunchedEffect(scanning) {
        if (scanning) { delay(20_000); scanning = false }
    }
    // The only GLYPH near: no list to pick from, it is the one.
    LaunchedEffect(found.isNotEmpty()) {
        if (found.isNotEmpty() && chosen == null) {
            delay(2500)
            if (chosen == null && found.size == 1) choose(found[0])
        }
    }
    LaunchedEffect(s.link, chosen) {
        if (chosen != null && s.link == Link.ONLINE) onLinked()
    }

    GlyphList { spec ->
        item {
            Row(
                Modifier.fillMaxWidth().padding(top = 4.dp),
                horizontalArrangement = Arrangement.Center,
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Image(painterResource(R.mipmap.ic_launcher_foreground), contentDescription = null, modifier = Modifier.size(30.dp))
                Spacer(Modifier.width(6.dp))
                Text("GLYPH Watch", style = MaterialTheme.typography.titleMedium, maxLines = 1)
            }
        }

        when {
            chosen != null -> item { LinkCard(s.link, Modifier.padding(top = 4.dp)) }

            denied -> item {
                Hint("The watch needs Bluetooth permission to find GLYPH.", warn = true)
            }

            !btOn && !scanning -> item { Hint("Bluetooth is off.", warn = true) }

            scanning && found.isEmpty() -> {
                item { CircularProgressIndicator(Modifier.size(30.dp).transformedHeight(this, spec)) }
                item { Hint("Looking for GLYPH… Turn it on and keep it close.") }
            }

            found.size == 1 -> {
                item { CircularProgressIndicator(Modifier.size(30.dp).transformedHeight(this, spec)) }
                item { Hint("Found GLYPH. Linking…") }
            }

            found.size > 1 -> item { Hint("Several GLYPHs near. Pick yours: the closest is first.") }

            searched && found.isEmpty() -> item {
                Hint("No GLYPH found. Turn it on, keep it close, and search again.", warn = true)
            }
        }

        // Several GLYPHs: yours is the one you hold, so the closest is first.
        if (chosen == null && found.size > 1) {
            val byDistance = found.sortedByDescending { it.rssi }
            items(byDistance.size) { i ->
                val f = byDistance[i]
                Button(
                    onClick = { choose(f) },
                    modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                    transformation = SurfaceTransformation(spec),
                    colors = ButtonDefaults.filledTonalButtonColors(),
                    icon = { RadarIcon(MaterialTheme.colorScheme.primary, Modifier.size(20.dp)) },
                    secondaryLabel = {
                        Text(
                            (if (f.rssi > -60) "Right here" else if (f.rssi > -80) "Close" else "Far") +
                                " · ${f.address.takeLast(5)}",
                            maxLines = 1,
                        )
                    },
                    label = { Text("GLYPH") },
                )
            }
        }

        // Search again, and another GLYPH when this one did not work out.
        if (!scanning && (chosen == null || s.link in setOf(Link.PAIR_FAILED, Link.OUTDATED, Link.FORGOTTEN))) {
            item {
                Button(
                    onClick = {
                        if (chosen != null) Glyph.forget(context)
                        search()
                    },
                    modifier = Modifier.fillMaxWidth().padding(top = 4.dp).transformedHeight(this, spec),
                    transformation = SurfaceTransformation(spec),
                    colors = if (chosen == null) ButtonDefaults.buttonColors() else ButtonDefaults.filledTonalButtonColors(),
                    icon = { Icon(Icons.Filled.Search, contentDescription = null) },
                    label = {
                        Text(
                            when {
                                chosen != null -> "Another GLYPH"
                                denied -> "Allow"
                                !btOn -> "Turn Bluetooth on"
                                else -> "Search again"
                            },
                            maxLines = 1,
                        )
                    },
                )
            }
        }

        // A small, single-line way in without a GLYPH, under the rest.
        if (chosen == null) {
            item {
                Box(Modifier.fillMaxWidth().padding(top = 6.dp, bottom = 4.dp), contentAlignment = Alignment.Center) {
                    CompactButton(
                        onClick = {
                            scanning = false
                            Demo.start()
                            onLinked()
                        },
                        colors = ButtonDefaults.outlinedButtonColors(),
                        border = ButtonDefaults.outlinedButtonBorder(enabled = true),
                        label = { Text("Try the demo", maxLines = 1) },
                    )
                }
            }
        }
    }
}

@Composable
private fun Hint(text: String, warn: Boolean = false) {
    Text(
        text,
        style = MaterialTheme.typography.bodySmall,
        color = if (warn) GlyphColors.Warn else MaterialTheme.colorScheme.onSurfaceVariant,
        textAlign = TextAlign.Center,
        modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 4.dp),
    )
}

/** What the link is doing, in words. */
fun linkWords(link: Link) = when (link) {
    Link.ONLINE -> "Linked"
    Link.WAITING -> "Waiting"
    Link.CONNECTING -> "Linking…"
    Link.PAIRING -> "Pairing"
    Link.OUTDATED -> "Update GLYPH"
    Link.FORGOTTEN -> "Pair again"
    Link.PAIR_FAILED -> "Pairing failed"
    Link.OFF -> "Not linked"
}

/**
 * The link when it is not simply up: what is happening, and the one thing
 * that helps, as a button. Used on the first screen and on Home.
 */
@Composable
fun LinkCard(link: Link, modifier: Modifier = Modifier) {
    val context = LocalContext.current
    val text = when (link) {
        Link.PAIRING -> "Type the 6-digit code GLYPH shows."
        Link.CONNECTING -> "Keep GLYPH close."
        Link.WAITING -> "Out of reach or asleep. The watch links again by itself."
        Link.OUTDATED -> "Its firmware has no watch link. Update it from the GLYPH phone app."
        Link.FORGOTTEN -> "GLYPH forgot this watch. Remove GLYPH in the watch's Bluetooth settings, then come back."
        Link.PAIR_FAILED -> "Wrong code, or it took too long."
        Link.OFF -> "Not linked to GLYPH yet."
        Link.ONLINE -> ""
    }
    val busy = link == Link.CONNECTING || link == Link.PAIRING
    InfoCard(modifier) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            if (busy) {
                CircularProgressIndicator(Modifier.size(16.dp))
                Spacer(Modifier.width(6.dp))
            }
            Text(linkWords(link), style = MaterialTheme.typography.titleSmall, color = linkColor(link))
        }
        Text(text, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
        when (link) {
            Link.FORGOTTEN -> LinkAction("Bluetooth settings", Icons.Filled.Settings) {
                runCatching {
                    context.startActivity(Intent(Settings.ACTION_BLUETOOTH_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
                }
            }
            Link.WAITING -> LinkAction("Try now", Icons.Filled.Refresh) { Glyph.retry(context) }
            Link.PAIR_FAILED, Link.OUTDATED, Link.OFF -> LinkAction("Try again", Icons.Filled.Refresh) { Glyph.retry(context) }
            else -> Unit
        }
    }
}

@Composable
private fun LinkAction(label: String, icon: androidx.compose.ui.graphics.vector.ImageVector, onClick: () -> Unit) {
    Button(
        onClick = onClick,
        modifier = Modifier.fillMaxWidth().padding(top = 6.dp),
        colors = ButtonDefaults.filledTonalButtonColors(),
        icon = { Icon(icon, contentDescription = null) },
        label = { Text(label, maxLines = 1) },
    )
}
