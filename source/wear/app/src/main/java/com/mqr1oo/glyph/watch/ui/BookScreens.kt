package com.mqr1oo.glyph.watch.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.automirrored.filled.ArrowForward
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.navigation.NavHostController
import androidx.wear.compose.material3.Button
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.CircularProgressIndicator
import androidx.wear.compose.material3.FilledTonalIconButton
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.ListHeader
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.SurfaceTransformation
import androidx.wear.compose.material3.Text
import androidx.wear.compose.foundation.lazy.rememberTransformingLazyColumnState
import androidx.wear.compose.material3.lazy.transformedHeight
import com.mqr1oo.glyph.watch.Glyph
import com.mqr1oo.glyph.watch.Link

/** The books on GLYPH's card. One opens on GLYPH and on the watch together. */
@Composable
fun BooksScreen(nav: NavHostController) {
    val s = glyphState()
    val online = s.link == Link.ONLINE
    LaunchedEffect(online) { if (online) Glyph.loadBooks() }

    GlyphList { spec ->
        item {
            ListHeader(
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
            ) { Text("Books") }
        }
        val books = s.books
        when {
            !online -> item {
                Text(
                    "GLYPH is not linked.", style = MaterialTheme.typography.bodySmall, color = GlyphColors.Warn,
                    modifier = Modifier.transformedHeight(this, spec),
                )
            }
            books == null -> item { CircularProgressIndicator(Modifier.size(28.dp).transformedHeight(this, spec)) }
            books.isEmpty() -> item {
                Text(
                    if (s.env?.sd == false) "No card in GLYPH." else "No books on the card. Send some from the phone app.",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    textAlign = TextAlign.Center,
                    modifier = Modifier.padding(horizontal = 16.dp).transformedHeight(this, spec),
                )
            }
        }
        val list = books.orEmpty()
        items(list.size) { i ->
            Button(
                onClick = { if (Glyph.openBook(i)) nav.navigate("reader") },
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
                colors = ButtonDefaults.filledTonalButtonColors(),
                label = { Text(list[i], maxLines = 2, overflow = TextOverflow.Ellipsis) },
            )
        }
        if (books != null) {
            item {
                Button(
                    onClick = { Glyph.loadBooks() },
                    enabled = online,
                    modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                    transformation = SurfaceTransformation(spec),
                    colors = ButtonDefaults.outlinedButtonColors(),
                    border = ButtonDefaults.outlinedButtonBorder(enabled = online),
                    icon = { Icon(Icons.Filled.Refresh, contentDescription = null) },
                    label = { Text("Look again") },
                )
            }
        }
    }
}

/**
 * The page open on GLYPH, on the watch too. Turning here turns GLYPH's page
 * (its A and C buttons), so the bookmark stays on GLYPH.
 */
@Composable
fun ReaderScreen() {
    val s = glyphState()
    DisposableEffect(Unit) {
        Glyph.readAlong(true)
        onDispose { Glyph.readAlong(false) }
    }
    val page = s.page
    // A new page starts at its top, as on GLYPH.
    val list = rememberTransformingLazyColumnState()
    LaunchedEffect(page) { if (page != null) list.scrollToItem(0) }

    GlyphList(state = list) { spec ->
        item {
            ListHeader(
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
            ) {
                Text(page?.title ?: "Opening…", maxLines = 1, overflow = TextOverflow.Ellipsis)
            }
        }
        if (page == null) {
            item { CircularProgressIndicator(Modifier.size(28.dp).transformedHeight(this, spec)) }
        } else {
            item {
                Text(
                    "${page.percent}%",
                    style = MaterialTheme.typography.labelSmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    modifier = Modifier.transformedHeight(this, spec),
                )
            }
            // A paragraph per item. Their height stays put at the edges: text
            // squeezed by the list's morphing would run into the next one.
            val paragraphs = page.text.split('\n').map { it.trim() }.filter { it.isNotEmpty() }
            items(paragraphs.size) { i ->
                Text(
                    paragraphs[i],
                    style = MaterialTheme.typography.bodyMedium,
                    modifier = Modifier.fillMaxWidth().padding(horizontal = 28.dp, vertical = 3.dp),
                )
            }
        }
        item {
            Row(
                Modifier.fillMaxWidth().padding(top = 6.dp).transformedHeight(this, spec),
                horizontalArrangement = Arrangement.Center,
                verticalAlignment = Alignment.CenterVertically,
            ) {
                FilledTonalIconButton(onClick = { Glyph.press("A") }, enabled = s.link == Link.ONLINE) {
                    Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Previous page")
                }
                Spacer(Modifier.width(20.dp))
                FilledTonalIconButton(onClick = { Glyph.press("C") }, enabled = s.link == Link.ONLINE) {
                    Icon(Icons.AutoMirrored.Filled.ArrowForward, contentDescription = "Next page")
                }
            }
        }
    }
}
