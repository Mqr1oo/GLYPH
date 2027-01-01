package com.mqr1oo.glyph.watch

import android.content.Context
import android.content.Intent
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.SharedFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asSharedFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/**
 * The one place the screens read from and act through. LinkService owns the
 * Bluetooth link and feeds every line in here; the screens collect [state]
 * and call the actions below.
 */
object Glyph {
    private val _state = MutableStateFlow(GlyphState())
    val state: StateFlow<GlyphState> = _state.asStateFlow()

    private val _events = MutableSharedFlow<GlyphEvent>(extraBufferCapacity = 16)
    val events: SharedFlow<GlyphEvent> = _events.asSharedFlow()

    private var parser = GlyphParser()
    private val clockFormat = SimpleDateFormat("HH:mm", Locale.getDefault())
    internal var link: GlyphLink? = null

    /** Demo mode (Demo.kt): lines go to a made-up GLYPH instead of the link. */
    internal var demoSend: ((String) -> Boolean)? = null
    val demo: Boolean get() = demoSend != null

    /** Leaves demo mode with nothing of it kept. */
    internal fun endDemo() {
        demoSend = null
        parser = GlyphParser()
        _state.value = GlyphState()
    }

    /** A screen of the app is showing: GLYPH reports more often, and nothing is notified. */
    @Volatile var visible = false
        private set

    // ------------------------------------------------------------ from the link

    internal fun onLine(line: String) {
        val now = System.currentTimeMillis()
        val (next, event) = parser.apply(_state.value, line, now, clockFormat.format(Date(now)))
        _state.value = next
        event?.let { _events.tryEmit(it) }
    }

    internal fun onLink(link: Link) {
        _state.update { it.copy(link = link, ready = if (link == Link.ONLINE) it.ready else false) }
        if (link == Link.ONLINE) {
            send("W_RATE:" + if (visible) 5 else 30)
            send("W_STATE")
        }
    }

    // ------------------------------------------------------------ actions

    fun send(line: String): Boolean = demoSend?.invoke(line) ?: link?.send(line) ?: false

    fun sendMessage(text: String): Boolean {
        val clean = text.replace('\n', ' ').replace('|', '/').trim().take(MAX_MESSAGE_CHARS)
        return clean.isNotEmpty() && send("W_SEND:$clean")
    }

    fun startSos() = send("W_SOS:1")
    fun stopSos() = send("W_SOS:0")

    fun ping(): Boolean {
        if (!send("W_PING")) return false
        _state.update { it.copy(pongs = emptyList(), pingAt = System.currentTimeMillis()) }
        return true
    }

    fun markRead() = _state.update { it.copy(unread = 0) }

    // GLYPH's own controls, as the phone app has them.
    fun press(key: String) = send("W_KEY:$key")
    fun setPower(mode: Int) = send("W_PWR:$mode")
    fun setSecure(on: Boolean) = send("W_SEC:" + if (on) 1 else 0)
    fun setRecording(on: Boolean) = send("W_REC:" + if (on) 1 else 0)

    // Books on GLYPH's card, read along on the watch.
    fun loadBooks() = send("W_BOOKS")
    fun openBook(index: Int): Boolean {
        _state.update { it.copy(page = null) }
        return send("W_OPEN:$index")
    }
    fun readAlong(on: Boolean) = send("W_READ:" + if (on) 1 else 0)

    /** The home screen stops showing this SOS once it was opened. */
    fun markSosSeen(m: Message) = _state.update { it.copy(sosSeen = m.time + m.text) }

    fun setVisible(on: Boolean) {
        if (visible == on) return
        visible = on
        send("W_RATE:" + if (on) 5 else 30)
    }

    /** Start the link over from nothing; with no link yet, start it. */
    fun retry(context: Context) {
        val l = link
        if (l != null) l.retry() else start(context)
    }

    // ------------------------------------------------------------ the chosen GLYPH

    fun savedAddress(context: Context): String? = prefs(context).getString(KEY_ADDRESS, null)

    /** Remember [address] and link to it; the service keeps the link from now on. */
    fun choose(context: Context, address: String, pairFirst: Boolean) {
        prefs(context).edit().putString(KEY_ADDRESS, address).putBoolean(KEY_PAIR, pairFirst).apply()
        start(context)
    }

    /**
     * Keeps the link running; also each time the app is opened, when the
     * service tries GLYPH at once instead of waiting for it (LinkService).
     */
    fun start(context: Context) {
        if (demo || savedAddress(context) == null) return
        context.startForegroundService(Intent(context, LinkService::class.java))
    }

    fun pairFirst(context: Context): Boolean = prefs(context).getBoolean(KEY_PAIR, true)

    /** Unlink and forget this GLYPH on the watch (GLYPH keeps its own pairing until told). */
    fun forget(context: Context) {
        prefs(context).edit().clear().apply()
        context.stopService(Intent(context, LinkService::class.java))
        _state.value = GlyphState()
    }

    private fun prefs(context: Context) =
        context.applicationContext.getSharedPreferences("glyph", Context.MODE_PRIVATE)

    private const val KEY_ADDRESS = "address"
    private const val KEY_PAIR = "pair"
}
