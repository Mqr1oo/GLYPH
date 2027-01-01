package com.mqr1oo.glyph.watch.ui

import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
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
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.wear.compose.foundation.lazy.TransformingLazyColumn
import androidx.wear.compose.foundation.lazy.TransformingLazyColumnScope
import androidx.wear.compose.foundation.lazy.TransformingLazyColumnState
import androidx.wear.compose.foundation.lazy.rememberTransformingLazyColumnState
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.ScreenScaffold
import androidx.wear.compose.material3.Text
import androidx.wear.compose.material3.lazy.TransformationSpec
import androidx.wear.compose.material3.lazy.rememberTransformationSpec
import com.mqr1oo.glyph.watch.Glyph
import com.mqr1oo.glyph.watch.GlyphEvent
import com.mqr1oo.glyph.watch.GlyphState
import kotlinx.coroutines.delay

@Composable
fun glyphState(): GlyphState {
    val s by Glyph.state.collectAsStateWithLifecycle()
    return s
}

/** A scrolling screen: the list morphs at the round edges, an edge button if given. */
@Composable
fun GlyphList(
    state: TransformingLazyColumnState = rememberTransformingLazyColumnState(),
    reverse: Boolean = false,
    edgeButton: (@Composable BoxScope.() -> Unit)? = null,
    content: TransformingLazyColumnScope.(TransformationSpec) -> Unit,
) {
    val spec = rememberTransformationSpec()
    if (edgeButton != null) {
        ScreenScaffold(scrollState = state, edgeButton = edgeButton) { padding ->
            TransformingLazyColumn(state = state, contentPadding = padding, reverseLayout = reverse) { content(spec) }
        }
    } else {
        ScreenScaffold(scrollState = state) { padding ->
            TransformingLazyColumn(state = state, contentPadding = padding, reverseLayout = reverse) { content(spec) }
        }
    }
}

/**
 * GLYPH's short answers to what the watch asked ("STEALTH mode...",
 * "Ana heard you"), as a pill near the bottom for a few seconds.
 */
@Composable
fun NoticeHost() {
    var text by remember { mutableStateOf<String?>(null) }
    var serial by remember { mutableStateOf(0) }
    LaunchedEffect(Unit) {
        Glyph.events.collect { e ->
            val t = when (e) {
                is GlyphEvent.Info -> e.text
                is GlyphEvent.Heard -> "${e.name} heard you"
                else -> null
            }
            if (t != null) { text = t; serial++ }
        }
    }
    LaunchedEffect(serial) {
        if (text != null) {
            delay(3500)
            text = null
        }
    }
    Box(Modifier.fillMaxSize(), contentAlignment = Alignment.BottomCenter) {
        AnimatedVisibility(visible = text != null, enter = fadeIn(), exit = fadeOut()) {
            Text(
                text ?: "",
                modifier = Modifier
                    .padding(start = 28.dp, end = 28.dp, bottom = 22.dp)
                    .background(Color(0xEE2C2C2E), RoundedCornerShape(50))
                    .padding(horizontal = 12.dp, vertical = 6.dp),
                style = MaterialTheme.typography.labelSmall,
                textAlign = TextAlign.Center,
                color = Color.White,
                maxLines = 3,
            )
        }
    }
}
