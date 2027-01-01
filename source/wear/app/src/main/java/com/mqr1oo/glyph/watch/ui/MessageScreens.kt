package com.mqr1oo.glyph.watch.ui

import android.app.RemoteInput
import android.content.Intent
import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.Send
import androidx.compose.material.icons.filled.Check
import androidx.compose.material.icons.filled.Edit
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.navigation.NavHostController
import androidx.wear.compose.material3.Button
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.Card
import androidx.wear.compose.material3.CardDefaults
import androidx.wear.compose.material3.ConfirmationDialog
import androidx.wear.compose.material3.EdgeButton
import androidx.wear.compose.material3.EdgeButtonSize
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.ListHeader
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.SurfaceTransformation
import androidx.wear.compose.material3.Text
import androidx.wear.compose.material3.lazy.transformedHeight
import androidx.wear.input.RemoteInputIntentHelper
import com.mqr1oo.glyph.watch.Glyph
import com.mqr1oo.glyph.watch.Kind
import com.mqr1oo.glyph.watch.Link
import com.mqr1oo.glyph.watch.MAX_MESSAGE_CHARS
import com.mqr1oo.glyph.watch.Message

/** The conversation, newest at the bottom, where the list starts. */
@Composable
fun MessagesScreen(nav: NavHostController) {
    val s = glyphState()
    LaunchedEffect(s.messages.size) { Glyph.markRead() }
    val newestFirst = s.messages.asReversed()

    GlyphList(
        reverse = true,
        edgeButton = {
            EdgeButton(
                onClick = { nav.navigate("reply") },
                buttonSize = EdgeButtonSize.Medium,
                enabled = s.link == Link.ONLINE && !s.stealth,
            ) {
                Icon(Icons.AutoMirrored.Filled.Send, contentDescription = null, modifier = Modifier.size(18.dp))
                Spacer(Modifier.width(6.dp))
                Text("Reply")
            }
        },
    ) { spec ->
        if (newestFirst.isEmpty()) {
            item {
                Text(
                    "No messages yet. What your team sends over the radio shows here.",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    textAlign = TextAlign.Center,
                    modifier = Modifier.padding(horizontal = 16.dp).transformedHeight(this, spec),
                )
            }
        }
        items(newestFirst.size) { i ->
            val m = newestFirst[i]
            MessageCard(m, Modifier.fillMaxWidth().transformedHeight(this, spec), SurfaceTransformation(spec)) {
                if (m.kind == Kind.SOS) nav.navigate("sos-alert")
                else if (m.kind == Kind.IN && m.sender.isNotBlank() && s.mates.any { it.name == m.sender }) {
                    nav.navigate("find/" + Uri.encode(m.sender))
                }
            }
        }
        item {
            ListHeader(
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
            ) { Text("Messages") }
        }
    }
}

@Composable
private fun MessageCard(m: Message, modifier: Modifier, transformation: SurfaceTransformation, onClick: () -> Unit) {
    val scheme = MaterialTheme.colorScheme
    val (container, accent) = when (m.kind) {
        Kind.OUT -> scheme.primaryContainer to scheme.onPrimaryContainer
        Kind.SOS -> scheme.errorContainer to GlyphColors.Danger
        Kind.ERR -> scheme.surfaceContainerLow to GlyphColors.Warn
        Kind.IN -> scheme.surfaceContainer to scheme.secondary
    }
    Card(
        onClick = onClick,
        modifier = modifier,
        transformation = transformation,
        colors = CardDefaults.cardColors(containerColor = container),
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(
                when (m.kind) {
                    Kind.OUT -> "You"
                    Kind.SOS -> "SOS · " + m.sender.ifBlank { "teammate" }
                    Kind.ERR -> "Not sent"
                    Kind.IN -> m.sender.ifBlank { "Team" }
                },
                style = MaterialTheme.typography.labelMedium,
                color = accent,
                maxLines = 1, overflow = TextOverflow.Ellipsis,
                modifier = Modifier.weight(1f),
            )
            Text(m.time, style = MaterialTheme.typography.bodyExtraSmall, color = scheme.onSurfaceVariant)
        }
        Text(
            if (m.kind == Kind.ERR) m.text.removePrefix("NOT SENT: ") else m.body,
            style = MaterialTheme.typography.bodyMedium,
            color = Color.White,
        )
        if (m.kind == Kind.OUT && m.heardBy.isNotEmpty()) {
            Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.padding(top = 2.dp)) {
                Icon(Icons.Filled.Check, contentDescription = null, modifier = Modifier.size(12.dp), tint = GlyphColors.Ok)
                Spacer(Modifier.width(3.dp))
                Text(
                    m.heardBy.joinToString(", "),
                    style = MaterialTheme.typography.bodyExtraSmall, color = GlyphColors.Ok,
                    maxLines = 1, overflow = TextOverflow.Ellipsis,
                )
            }
        }
    }
}

// What a hiker says most, short enough for GLYPH's 30 characters.
private val QUICK_REPLIES = listOf(
    "OK", "On my way", "Wait for me", "Where are you?", "All good here",
    "Taking a break", "Turning back", "Need help", "At the meeting point",
)

/** Pick a short reply, or type one; it goes out over GLYPH's radio. */
@Composable
fun ReplyScreen(nav: NavHostController) {
    val s = glyphState()
    var sent by remember { mutableStateOf<String?>(null) }
    val keyboard = rememberLauncherForActivityResult(ActivityResultContracts.StartActivityForResult()) { result ->
        val text = result.data?.let { RemoteInput.getResultsFromIntent(it)?.getCharSequence(KEY_TEXT) }?.toString()
        if (!text.isNullOrBlank() && Glyph.sendMessage(text)) sent = text.take(MAX_MESSAGE_CHARS)
    }
    val online = s.link == Link.ONLINE && !s.stealth

    GlyphList { spec ->
        item {
            ListHeader(
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
            ) { Text("Send to team") }
        }
        if (!online) {
            item {
                Text(
                    if (s.stealth) "STEALTH mode: GLYPH's radio is silent." else "GLYPH is not linked.",
                    style = MaterialTheme.typography.bodySmall,
                    color = GlyphColors.Warn,
                    textAlign = TextAlign.Center,
                    modifier = Modifier.padding(horizontal = 16.dp).transformedHeight(this, spec),
                )
            }
        }
        item {
            Button(
                onClick = {
                    val intent: Intent = RemoteInputIntentHelper.createActionRemoteInputIntent()
                    val input = RemoteInput.Builder(KEY_TEXT).setLabel("Message, $MAX_MESSAGE_CHARS characters").build()
                    RemoteInputIntentHelper.putRemoteInputsExtra(intent, listOf(input))
                    keyboard.launch(intent)
                },
                enabled = online,
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
                icon = { Icon(Icons.Filled.Edit, contentDescription = null) },
                label = { Text("Type or say…") },
            )
        }
        items(QUICK_REPLIES.size) { i ->
            val text = QUICK_REPLIES[i]
            Button(
                onClick = { if (Glyph.sendMessage(text)) sent = text },
                enabled = online,
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
                colors = ButtonDefaults.filledTonalButtonColors(),
                label = { Text(text) },
            )
        }
    }

    ConfirmationDialog(
        visible = sent != null,
        onDismissRequest = { sent = null; nav.popBackStack() },
        text = { Text("Sent") },
    ) {
        Icon(Icons.AutoMirrored.Filled.Send, contentDescription = null)
    }
}

private const val KEY_TEXT = "text"
