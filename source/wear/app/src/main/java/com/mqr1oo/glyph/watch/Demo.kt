package com.mqr1oo.glyph.watch

import android.os.Handler
import android.os.Looper

/**
 * The app without a GLYPH: a made-up team, and answers like GLYPH would give,
 * so every screen can be tried (and reviewed) before a GLYPH is linked.
 * Nothing is sent anywhere; leaving it brings back the connect screen.
 */
object Demo {
    private val main = Handler(Looper.getMainLooper())
    private var power = 0
    private var secure = true
    private var page = 0

    /** Home and Status say DEMO; screenshots for the store turn it off. */
    var badge = true

    fun start() {
        if (Glyph.demo) return
        power = 0
        secure = true
        page = 0
        Glyph.demoSend = { line -> answer(line); true }
        Glyph.onLink(Link.ONLINE)
        SAMPLE.forEach(Glyph::onLine)
    }

    fun stop() {
        main.removeCallbacksAndMessages(null)
        Glyph.endDemo()
    }

    private fun later(ms: Long, block: () -> Unit) {
        main.postDelayed({ if (Glyph.demo) block() }, ms)
    }

    private fun answer(line: String) {
        when {
            line.startsWith("W_SEND:") -> {
                later(400) { Glyph.onLine("W_MSG:out|--:--|ANA: " + line.substring(7)) }
                later(2500) { Glyph.onLine("W_ACK:LEO") }
            }
            line == "W_SOS:1" -> later(300) { Glyph.onLine("W_SOS:1|1") }
            line == "W_SOS:0" -> later(300) { Glyph.onLine("W_SOS:0|1") }
            line == "W_PING" -> {
                later(1800) { Glyph.onLine("W_PONG:LEO|-96|6.5") }
                later(3200) { Glyph.onLine("W_PONG:MIRA|-118|-9.0") }
            }
            line.startsWith("W_PWR:") -> {
                power = line.substring(6).toIntOrNull() ?: 0
                later(300) { Glyph.onLine(hello()) }
            }
            line.startsWith("W_SEC:") -> {
                secure = line.endsWith("1")
                later(300) { Glyph.onLine(hello()) }
            }
            line.startsWith("W_REC:") -> {
                val rec = if (line.endsWith("1")) "1|0|0" else "0|0|0"
                later(1500) { Glyph.onLine("W_ST:78|0|11|1|46.61250|12.29580|14:06|0|0|$rec") }
            }
            line == "W_BOOKS" -> later(600) {
                BOOKS.forEachIndexed { i, b -> Glyph.onLine("W_BOOK:$i|${BOOKS.size}|$b") }
            }
            line.startsWith("W_OPEN:") -> {
                page = 0
                later(700) { sendPage() }
            }
            line == "W_KEY:C" && page < PAGES.size - 1 -> { page++; later(400) { sendPage() } }
            line == "W_KEY:A" && page > 0 -> { page--; later(400) { sendPage() } }
        }
    }

    private fun hello() = "W_HI:1|ANA|ALPHA|05.10.26|${if (secure) 1 else 0}|$power"

    private fun sendPage() {
        Glyph.onLine("W_PAGE:${page * 100 / PAGES.size}|${BOOKS[0]}")
        PAGES[page].chunked(180).forEach { Glyph.onLine("W_TXT:$it") }
        Glyph.onLine("W_PEND")
    }

    private val BOOKS = listOf("Field Notes", "Knots and Hitches", "Night Sky Guide")
    private val PAGES = listOf(
        "Day one. The path climbs through larch and stone, and the valley falls away behind us.\n" +
            "By noon the hut is a red speck above the scree. We stop at the stream, fill the bottles " +
            "and check the map: two more hours if the weather holds.",
        "The clouds came in from the west after lunch. We counted five minutes between the flash " +
            "and the thunder, then three, and turned back to the last saddle.\n" +
            "Nobody spoke much on the way down. The hut stove was warm.",
    )

    private val SAMPLE = listOf(
        "W_HI:1|ANA|ALPHA|05.10.26|1|0",
        "W_ST:78|0|11|1|46.61250|12.29580|14:05|0|0|1|6420|7260",
        "W_MATE:0|3|760|48|45|LEO",
        "W_MATE:1|3|1450|205|540|MIRA",
        "W_MATE:2|3|2900|300|2400|TOM",
        "W_ROUTE:Tre Cime loop|9800|3600|20",
        "W_LOG:sos|13:12|TOM SOS! LAT:46.60110 LON:12.27830 BAT:41%",
        "W_LOG:in|13:41|LEO: at the hut, coffee?",
        "W_LOG:out|13:43|ANA: on my way",
        "W_LOG:in|13:58|MIRA: taking a break",
        "W_ENV:14.5|62|OK|1|7260",
        "W_END",
    )
}
