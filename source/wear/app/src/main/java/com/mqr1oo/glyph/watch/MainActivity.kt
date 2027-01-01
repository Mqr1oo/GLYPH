package com.mqr1oo.glyph.watch

import android.content.Intent
import android.net.Uri
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.platform.LocalContext
import androidx.core.splashscreen.SplashScreen.Companion.installSplashScreen
import androidx.wear.compose.material3.AppScaffold
import androidx.wear.compose.navigation.SwipeDismissableNavHost
import androidx.wear.compose.navigation.composable
import androidx.wear.compose.navigation.rememberSwipeDismissableNavController
import com.mqr1oo.glyph.watch.ui.BooksScreen
import com.mqr1oo.glyph.watch.ui.ConnectScreen
import com.mqr1oo.glyph.watch.ui.FindScreen
import com.mqr1oo.glyph.watch.ui.GlyphScreen
import com.mqr1oo.glyph.watch.ui.GlyphTheme
import com.mqr1oo.glyph.watch.ui.HomeScreen
import com.mqr1oo.glyph.watch.ui.MessagesScreen
import com.mqr1oo.glyph.watch.ui.NoticeHost
import com.mqr1oo.glyph.watch.ui.ReaderScreen
import com.mqr1oo.glyph.watch.ui.ReplyScreen
import com.mqr1oo.glyph.watch.ui.SosAlertScreen
import com.mqr1oo.glyph.watch.ui.SosScreen
import com.mqr1oo.glyph.watch.ui.TeamScreen
import com.mqr1oo.glyph.watch.ui.hasLinkPermissions

class MainActivity : ComponentActivity() {
    /** A screen a notification asked for ("messages", "sos-alert"). */
    private var requested by mutableStateOf<String?>(null)

    override fun onCreate(savedInstanceState: Bundle?) {
        installSplashScreen()
        super.onCreate(savedInstanceState)
        requested = intent?.getStringExtra(EXTRA_SCREEN)
        setContent { GlyphApp(requested) { requested = null } }
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        intent.getStringExtra(EXTRA_SCREEN)?.let { requested = it }
    }

    override fun onResume() {
        super.onResume()
        Glyph.setVisible(true)
        // Opening the app links now: GLYPH is tried at once, never only waited for.
        if (hasLinkPermissions(this)) Glyph.start(this)
    }

    override fun onPause() {
        Glyph.setVisible(false)
        super.onPause()
    }

    companion object {
        const val EXTRA_SCREEN = "screen"
    }
}

@Composable
fun GlyphApp(requested: String?, onShown: () -> Unit) {
    GlyphTheme {
        AppScaffold {
            val nav = rememberSwipeDismissableNavController()
            val context = LocalContext.current
            val start = remember { if (Glyph.savedAddress(context) == null && !Glyph.demo) "connect" else "home" }

            SwipeDismissableNavHost(navController = nav, startDestination = start) {
                composable("connect") {
                    ConnectScreen(onLinked = {
                        nav.navigate("home") { popUpTo("connect") { inclusive = true } }
                    })
                }
                composable("home") { HomeScreen(nav) }
                composable("team") { TeamScreen(nav) }
                composable("find/{name}") { entry ->
                    FindScreen(Uri.decode(entry.arguments?.getString("name") ?: ""))
                }
                composable("messages") { MessagesScreen(nav) }
                composable("reply") { ReplyScreen(nav) }
                composable("sos") { SosScreen() }
                composable("sos-alert") { SosAlertScreen(nav) }
                composable("glyph") { GlyphScreen(nav) }
                composable("books") { BooksScreen(nav) }
                composable("reader") { ReaderScreen() }
            }
            NoticeHost()

            // A teammate's SOS while the app is open: straight to it.
            LaunchedEffect(Unit) {
                Glyph.events.collect { e ->
                    if (e is GlyphEvent.Incoming && e.message.kind == Kind.SOS) {
                        nav.navigate("sos-alert") { launchSingleTop = true }
                    }
                }
            }

            LaunchedEffect(requested) {
                if (requested != null && (Glyph.savedAddress(context) != null || Glyph.demo)) {
                    // Older names: the ping is on Team now, the controls on GLYPH.
                    val screen = when (requested) {
                        "ping" -> "team"
                        "controls" -> "glyph"
                        else -> requested
                    }
                    nav.navigate(screen) { launchSingleTop = true }
                    onShown()
                }
            }
        }
    }
}
