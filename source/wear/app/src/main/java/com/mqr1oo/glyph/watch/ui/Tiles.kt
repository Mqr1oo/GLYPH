package com.mqr1oo.glyph.watch.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.IntrinsicSize
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text

// The building blocks of the screens: tiles in a two-column grid, big
// readings, and cards of labelled rows. Everything sits on a surface, so
// nothing is loose text on black.

private val TileShape = RoundedCornerShape(24.dp)
private val CardShape = RoundedCornerShape(26.dp)

/** Two tiles side by side, the same height. */
@Composable
fun TileRow(modifier: Modifier = Modifier, content: @Composable RowScope.() -> Unit) {
    Row(
        modifier.fillMaxWidth().height(IntrinsicSize.Min).padding(horizontal = 2.dp),
        horizontalArrangement = Arrangement.spacedBy(5.dp),
        content = content,
    )
}

/** An icon in a tinted circle; [dot] marks something new. */
@Composable
fun IconDisc(tint: Color, size: Int = 30, dot: Boolean = false, icon: @Composable (Modifier) -> Unit) {
    Box(Modifier.size(size.dp)) {
        Box(
            Modifier.fillMaxWidth().fillMaxHeight().clip(CircleShape).background(tint.copy(alpha = 0.18f)),
            contentAlignment = Alignment.Center,
        ) { icon(Modifier.size((size * 0.6f).dp)) }
        if (dot) {
            Box(
                Modifier.align(Alignment.TopEnd).size(9.dp).clip(CircleShape)
                    .background(GlyphColors.Danger).border(1.5.dp, Color.Black, CircleShape),
            )
        }
    }
}

/** A place to go: icon, name and one short value, in half the width. */
@Composable
fun RowScope.NavTile(
    label: String,
    value: String?,
    tint: Color,
    onClick: () -> Unit,
    dot: Boolean = false,
    enabled: Boolean = true,
    icon: @Composable (Modifier) -> Unit,
) {
    Column(
        Modifier.weight(1f).fillMaxHeight().clip(TileShape)
            .background(MaterialTheme.colorScheme.surfaceContainer)
            .clickable(enabled = enabled, onClick = onClick)
            .padding(horizontal = 4.dp, vertical = 9.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.Center,
    ) {
        IconDisc(if (enabled) tint else GlyphColors.Label2, dot = dot, icon = icon)
        Spacer(Modifier.height(4.dp))
        Text(
            label, style = tileName(), maxLines = 1, overflow = TextOverflow.Ellipsis,
            color = if (enabled) MaterialTheme.colorScheme.onSurface else MaterialTheme.colorScheme.onSurfaceVariant,
        )
        if (value != null) {
            Text(
                value, style = MaterialTheme.typography.bodyExtraSmall, color = MaterialTheme.colorScheme.onSurfaceVariant,
                maxLines = 1, overflow = TextOverflow.Ellipsis, textAlign = TextAlign.Center,
            )
        }
    }
}

@Composable
private fun tileName() = MaterialTheme.typography.labelSmall.copy(fontWeight = FontWeight.SemiBold)

/** A reading: an icon, the value big, and what it is. */
@Composable
fun RowScope.StatTile(value: String, label: String, tint: Color, icon: @Composable (Modifier) -> Unit) {
    Column(
        Modifier.weight(1f).fillMaxHeight().clip(TileShape)
            .background(MaterialTheme.colorScheme.surfaceContainer)
            .padding(horizontal = 4.dp, vertical = 8.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        icon(Modifier.size(15.dp))
        Text(
            value, style = MaterialTheme.typography.titleMedium.copy(fontWeight = FontWeight.SemiBold),
            maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.padding(top = 2.dp),
        )
        Text(label, style = MaterialTheme.typography.bodyExtraSmall, color = tint, maxLines = 1, overflow = TextOverflow.Ellipsis)
    }
}

/** A choice among a few: lit when it is the current one. */
@Composable
fun RowScope.ChoiceTile(label: String, value: String, selected: Boolean, enabled: Boolean, onClick: () -> Unit) {
    Column(
        Modifier.weight(1f).fillMaxHeight().clip(TileShape)
            .background(if (selected) MaterialTheme.colorScheme.primaryContainer else MaterialTheme.colorScheme.surfaceContainer)
            .then(if (selected) Modifier.border(1.5.dp, GlyphColors.Accent, TileShape) else Modifier)
            .clickable(enabled = enabled, onClick = onClick)
            .padding(horizontal = 4.dp, vertical = 9.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.Center,
    ) {
        Text(
            label, style = tileName(), maxLines = 1, overflow = TextOverflow.Ellipsis,
            color = if (selected) MaterialTheme.colorScheme.onPrimaryContainer else MaterialTheme.colorScheme.onSurface,
        )
        Text(
            value, style = MaterialTheme.typography.bodyExtraSmall, maxLines = 1, overflow = TextOverflow.Ellipsis,
            color = if (selected) MaterialTheme.colorScheme.onPrimaryContainer else MaterialTheme.colorScheme.onSurfaceVariant,
        )
    }
}

/** A surface for a few related rows or a short story. */
@Composable
fun InfoCard(
    modifier: Modifier = Modifier,
    onClick: (() -> Unit)? = null,
    color: Color = Color.Unspecified,
    content: @Composable ColumnScope.() -> Unit,
) {
    Column(
        modifier.fillMaxWidth().padding(horizontal = 4.dp).clip(CardShape)
            .background(if (color == Color.Unspecified) MaterialTheme.colorScheme.surfaceContainer else color)
            .then(if (onClick != null) Modifier.clickable(onClick = onClick) else Modifier)
            .padding(horizontal = 12.dp, vertical = 10.dp),
        content = content,
    )
}

/**
 * One labelled line in an [InfoCard]: the name, and the value on the right,
 * or under the name when [stacked] (values too long for one line).
 */
@Composable
fun InfoRow(label: String, value: String, tint: Color = GlyphColors.Label2, stacked: Boolean = false) {
    val valueStyle = MaterialTheme.typography.labelSmall.copy(fontWeight = FontWeight.SemiBold)
    if (stacked) {
        Column(Modifier.fillMaxWidth().padding(vertical = 3.dp)) {
            Text(label, style = MaterialTheme.typography.bodyExtraSmall, color = tint, maxLines = 1)
            Text(value, style = valueStyle, maxLines = 2)
        }
        return
    }
    Row(Modifier.fillMaxWidth().padding(vertical = 3.dp), verticalAlignment = Alignment.CenterVertically) {
        Text(label, style = MaterialTheme.typography.bodyExtraSmall, color = tint, maxLines = 1)
        Spacer(Modifier.weight(1f).width(6.dp))
        Text(
            value, style = valueStyle, maxLines = 1, overflow = TextOverflow.Ellipsis,
            textAlign = TextAlign.End, modifier = Modifier.padding(start = 6.dp),
        )
    }
}

/** A short pill of text, e.g. DEMO. */
@Composable
fun Pill(text: String, color: Color, modifier: Modifier = Modifier) {
    Box(modifier.fillMaxWidth(), contentAlignment = Alignment.Center) {
        Text(
            text,
            style = MaterialTheme.typography.labelSmall,
            color = color,
            maxLines = 1,
            modifier = Modifier.clip(CircleShape).background(color.copy(alpha = 0.16f)).padding(horizontal = 10.dp, vertical = 3.dp),
        )
    }
}
