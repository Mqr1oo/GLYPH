package com.mqr1oo.glyph.watch.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.Send
import androidx.compose.material.icons.filled.Place
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material.icons.filled.Warning
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.navigation.NavHostController
import androidx.wear.compose.material3.Button
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.LinearProgressIndicator
import androidx.wear.compose.material3.ListHeader
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.SurfaceTransformation
import androidx.wear.compose.material3.Text
import androidx.wear.compose.material3.lazy.transformedHeight
import com.mqr1oo.glyph.watch.Demo
import com.mqr1oo.glyph.watch.Glyph
import com.mqr1oo.glyph.watch.GlyphState
import com.mqr1oo.glyph.watch.Kind
import com.mqr1oo.glyph.watch.Link
import com.mqr1oo.glyph.watch.compassPoint
import com.mqr1oo.glyph.watch.formatDistance
import com.mqr1oo.glyph.watch.formatDuration

/**
 * The first screen: what matters on the trail, each thing once. The link
 * when it is not up, a teammate's SOS, the two things to do (write, SOS),
 * the last message, the team, the route; then the books and GLYPH itself.
 */
@Composable
fun HomeScreen(nav: NavHostController) {
    val s = glyphState()
    val online = s.link == Link.ONLINE

    GlyphList { spec ->
        item {
            ListHeader(
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
            ) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Box(Modifier.size(8.dp).clip(CircleShape).background(linkColor(s.link)))
                    Spacer(Modifier.width(6.dp))
                    Text(s.name.ifBlank { "GLYPH" }, maxLines = 1, overflow = TextOverflow.Ellipsis)
                    if (online && s.battery >= 0) {
                        Spacer(Modifier.width(8.dp))
                        BatteryIcon(s.battery, s.charging, Modifier.size(width = 18.dp, height = 10.dp))
                        Text(
                            " ${s.battery}%", style = MaterialTheme.typography.labelSmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant, maxLines = 1,
                        )
                    }
                }
            }
        }

        if (Glyph.demo && Demo.badge) item { Pill("DEMO", GlyphColors.Warn, Modifier.padding(bottom = 4.dp)) }

        if (!online) item { LinkCard(s.link, Modifier.padding(bottom = 6.dp)) }

        if (s.locked) {
            item {
                InfoCard(Modifier.padding(bottom = 6.dp)) {
                    Text("Update GLYPH", style = MaterialTheme.typography.titleSmall, color = GlyphColors.Warn)
                    Text(
                        "Install current firmware via USB.",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
            }
        }

        // A teammate in trouble comes before everything else.
        s.newSos?.let { sos ->
            item {
                val mate = s.mates.firstOrNull { it.name == sos.sender }
                Button(
                    onClick = { nav.navigate("sos-alert") },
                    modifier = Modifier.fillMaxWidth().padding(bottom = 6.dp).transformedHeight(this, spec),
                    transformation = SurfaceTransformation(spec),
                    colors = ButtonDefaults.buttonColors(
                        containerColor = GlyphColors.Danger, contentColor = Color.White,
                        secondaryContentColor = Color.White, iconColor = Color.White,
                    ),
                    icon = { Icon(Icons.Filled.Warning, contentDescription = null) },
                    secondaryLabel = {
                        Text(
                            "Needs help · " + if (mate?.located == true) formatDistance(mate.distM) else sos.time,
                            maxLines = 1, overflow = TextOverflow.Ellipsis,
                        )
                    },
                    label = { Text("${sos.sender.ifBlank { "Team" }} SOS", maxLines = 1, overflow = TextOverflow.Ellipsis) },
                )
            }
        }

        // The two things to do, side by side, at the top.
        item {
            TileRow {
                NavTile(
                    "Message", if (s.stealth) "Radio silent" else "To the team", GlyphColors.Teal,
                    onClick = { nav.navigate("reply") }, enabled = online && !s.stealth,
                ) { Icon(Icons.AutoMirrored.Filled.Send, contentDescription = null, tint = GlyphColors.Teal, modifier = it) }
                SosTile(s, onClick = { nav.navigate("sos") })
            }
        }

        item { LastMessageCard(s, Modifier.padding(top = 6.dp)) { nav.navigate("messages") } }

        item { TeamCard(s, Modifier.padding(top = 6.dp)) { nav.navigate("team") } }

        s.route?.let { r -> item { RouteCard(r.name, r.leftM, r.totalM, r.offM) } }

        if (s.recording) {
            item {
                InfoCard(Modifier.padding(top = 6.dp)) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        RecDot(Modifier.size(18.dp))
                        Spacer(Modifier.width(8.dp))
                        androidx.compose.foundation.layout.Column {
                            Text("Recording", style = MaterialTheme.typography.labelMedium, color = GlyphColors.Danger, maxLines = 1)
                            Text(
                                "${formatDistance(s.recM.toInt())} · ${formatDuration(s.recS)}",
                                style = MaterialTheme.typography.labelSmall,
                                maxLines = 1, overflow = TextOverflow.Ellipsis,
                            )
                        }
                    }
                }
            }
        }

        item {
            TileRow(Modifier.padding(top = 6.dp)) {
                NavTile("Books", "Read along", Color(0xFFBF5AF2), onClick = { nav.navigate("books") }) {
                    BookIcon(Color(0xFFBF5AF2), it)
                }
                NavTile("GLYPH", if (online) modeName(s.powerMode) else linkWords(s.link), GlyphColors.Label2, onClick = { nav.navigate("glyph") }) {
                    Icon(Icons.Filled.Settings, contentDescription = null, tint = GlyphColors.Label2, modifier = it)
                }
            }
        }
    }
}

/** SOS, in red: lit while GLYPH is sending it. */
@Composable
private fun androidx.compose.foundation.layout.RowScope.SosTile(s: GlyphState, onClick: () -> Unit) {
    val on = s.sos != 0
    NavTile(
        "SOS", if (on) "On · tap" else "Hold to send", GlyphColors.Danger,
        onClick = onClick, dot = on,
    ) {
        Text(
            "!", color = GlyphColors.Danger, style = MaterialTheme.typography.titleMedium.copy(fontWeight = FontWeight.Black),
            modifier = it.padding(0.dp),
        )
    }
}

/** The newest message, to read without opening anything; a tap opens the conversation. */
@Composable
private fun LastMessageCard(s: GlyphState, modifier: Modifier, onClick: () -> Unit) {
    val m = s.messages.lastOrNull()
    InfoCard(modifier, onClick = onClick) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(
                when {
                    m == null -> "Messages"
                    m.kind == Kind.OUT -> "You"
                    m.kind == Kind.SOS -> "SOS · " + m.sender.ifBlank { "teammate" }
                    m.kind == Kind.ERR -> "Not sent"
                    else -> m.sender.ifBlank { "Team" }
                },
                style = MaterialTheme.typography.labelMedium,
                color = if (m?.kind == Kind.SOS) GlyphColors.Danger else GlyphColors.Teal,
                maxLines = 1, overflow = TextOverflow.Ellipsis,
                modifier = Modifier.weight(1f),
            )
            if (s.unread > 0) {
                Text(
                    "${s.unread} new",
                    style = MaterialTheme.typography.labelSmall,
                    color = Color.Black,
                    maxLines = 1,
                    modifier = Modifier.clip(CircleShape).background(GlyphColors.Teal).padding(horizontal = 6.dp, vertical = 1.dp),
                )
            } else if (m != null) {
                Text(m.time, style = MaterialTheme.typography.bodyExtraSmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
            }
        }
        Text(
            when {
                m == null -> "None yet. What the team sends shows here."
                m.kind == Kind.ERR -> m.text.removePrefix("NOT SENT: ")
                else -> m.body
            },
            style = MaterialTheme.typography.bodySmall,
            color = if (m == null) MaterialTheme.colorScheme.onSurfaceVariant else Color.White,
            maxLines = 2, overflow = TextOverflow.Ellipsis,
        )
    }
}

/** The nearest teammate, which way and how far; a tap opens the radar. */
@Composable
private fun TeamCard(s: GlyphState, modifier: Modifier, onClick: () -> Unit) {
    val nearest = s.nearest
    InfoCard(modifier, onClick = onClick) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            if (nearest != null) {
                ArrowIcon(nearest.bearing.toFloat(), ageColor(nearest.ageS), Modifier.size(22.dp))
            } else {
                RadarIcon(GlyphColors.Accent, Modifier.size(20.dp))
            }
            Spacer(Modifier.width(8.dp))
            androidx.compose.foundation.layout.Column(Modifier.weight(1f)) {
                Text(
                    when {
                        nearest != null -> "${nearest.name} · ${formatDistance(nearest.distM)}"
                        s.mates.isNotEmpty() -> s.mates.first().name
                        else -> "Team"
                    },
                    style = MaterialTheme.typography.labelMedium,
                    maxLines = 1, overflow = TextOverflow.Ellipsis,
                )
                Text(
                    (if (nearest != null) compassPoint(nearest.bearing) + " · " else "") + when (s.mates.size) {
                        0 -> "No one heard yet · tap to ping"
                        1 -> "1 teammate"
                        else -> "${s.mates.size} teammates"
                    },
                    style = MaterialTheme.typography.bodyExtraSmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    maxLines = 1, overflow = TextOverflow.Ellipsis,
                )
            }
        }
    }
}

private val MODE_NAMES = arrayOf("Normal", "Eco", "Stealth")
fun modeName(mode: Int) = MODE_NAMES.getOrElse(mode) { "?" }

fun linkColor(link: Link): Color = when (link) {
    Link.ONLINE -> GlyphColors.Ok
    Link.CONNECTING, Link.PAIRING, Link.WAITING -> GlyphColors.Warn
    Link.OUTDATED, Link.FORGOTTEN, Link.PAIR_FAILED -> GlyphColors.Danger
    Link.OFF -> Color(0xFF8E8E93)
}

/** The route: what is left, as a bar, and a warning when off it. */
@Composable
fun RouteCard(name: String, leftM: Int, totalM: Int, offM: Int, onClick: (() -> Unit)? = null) {
    InfoCard(modifier = Modifier.padding(top = 6.dp), onClick = onClick) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Icon(
                Icons.Filled.Place, contentDescription = null, modifier = Modifier.size(14.dp),
                tint = if (offM >= 50) GlyphColors.Warn else GlyphColors.Accent,
            )
            Spacer(Modifier.width(5.dp))
            Text(name, style = MaterialTheme.typography.labelMedium, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
        LinearProgressIndicator(
            progress = { if (totalM > 0) (1f - leftM.toFloat() / totalM).coerceIn(0f, 1f) else 0f },
            modifier = Modifier.fillMaxWidth().padding(vertical = 6.dp),
        )
        Text(
            if (offM >= 50) "${formatDistance(offM)} off the route" else "${formatDistance(leftM)} left",
            style = MaterialTheme.typography.labelSmall.copy(fontWeight = FontWeight.SemiBold),
            color = if (offM >= 50) GlyphColors.Warn else MaterialTheme.colorScheme.onSurface,
            maxLines = 1, overflow = TextOverflow.Ellipsis,
        )
    }
}
