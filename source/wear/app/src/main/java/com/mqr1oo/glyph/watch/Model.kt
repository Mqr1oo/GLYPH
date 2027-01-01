package com.mqr1oo.glyph.watch

// What the watch knows about GLYPH, built from the lines GLYPH sends
// (Arduino/glyph_watch.ino has the protocol). Pure Kotlin: the parser is
// tested on the JVM (src/test).

enum class Link {
    OFF,        // no GLYPH chosen, or the link was stopped
    PAIRING,    // waiting for the code shown on GLYPH
    CONNECTING, // linked, setting up
    ONLINE,     // talking to GLYPH
    WAITING,    // GLYPH out of reach or asleep: the watch reconnects by itself
    OUTDATED,   // GLYPH answers, but its firmware has no watch link yet
    FORGOTTEN,  // GLYPH no longer knows this watch: pair again
    PAIR_FAILED,
}

data class Mate(val name: String, val distM: Int, val bearing: Int, val ageS: Long) {
    val located: Boolean get() = distM >= 0 && bearing >= 0
}

enum class Kind { IN, OUT, SOS, ERR }

data class Message(
    val kind: Kind,
    val time: String,
    val text: String,
    val heardBy: List<String> = emptyList(),
) {
    // "ANA: on my way" -> ANA / on my way. An SOS reads "LEO SOS! LAT:..".
    val sender: String
        get() = when {
            kind == Kind.SOS -> text.substringBefore(" SOS").trim()
            text.contains(": ") -> text.substringBefore(": ").trim()
            else -> ""
        }
    val body: String
        get() = when {
            kind == Kind.SOS -> text.substringAfter("SOS!", text).trim()
            text.contains(": ") -> text.substringAfter(": ").trim()
            else -> text
        }

    fun sameAs(o: Message) = kind == o.kind && time == o.time && text == o.text
}

data class Route(val name: String, val totalM: Int, val leftM: Int, val offM: Int)

data class Pong(val name: String, val rssi: Int, val snr: Float)

/** GLYPH's sensors and card, from W_ENV. */
data class Env(val tempC: Float, val humidity: Int, val health: String, val sd: Boolean, val uptimeS: Long)

/** The page open on GLYPH's reader, as the watch reads along. */
data class BookPage(val title: String, val percent: Int, val text: String)

data class GlyphState(
    val link: Link = Link.OFF,
    val ready: Boolean = false,          // the answer to W_STATE is complete
    val locked: Boolean = false,         // legacy firmware
    val name: String = "",
    val team: String = "",
    val version: String = "",
    val secure: Boolean = true,
    val powerMode: Int = 0,
    val battery: Int = -1,
    val charging: Boolean = false,
    val sats: Int = 0,
    val fix: Boolean = false,
    val lat: Double = 0.0,
    val lon: Double = 0.0,
    val clock: String = "",
    val sos: Int = 0,                    // 0 off, 1 sending, 2 waiting for the next round
    val sosInfo: Long = 0,               // the round, or seconds to the next one
    val recording: Boolean = false,
    val recM: Long = 0,
    val recS: Long = 0,
    val mates: List<Mate> = emptyList(),
    val route: Route? = null,
    val messages: List<Message> = emptyList(),
    val unread: Int = 0,
    val pongs: List<Pong> = emptyList(),
    val pingAt: Long = 0,
    val seenAt: Long = 0,                // when GLYPH last said anything
    val sosSeen: String = "",            // the teammate SOS already opened on the watch
    val env: Env? = null,
    val books: List<String>? = null,     // null until GLYPH sent its list
    val page: BookPage? = null,
) {
    val stealth: Boolean get() = powerMode == POWER_STEALTH
    val nearest: Mate? get() = mates.filter { it.located }.minByOrNull { it.distM }
    /** A teammate's SOS not opened yet on the watch. */
    val newSos: Message? get() = messages.lastOrNull { it.kind == Kind.SOS }?.takeIf { it.time + it.text != sosSeen }

    companion object {
        const val POWER_STEALTH = 2
    }
}

sealed interface GlyphEvent {
    data class Incoming(val message: Message) : GlyphEvent
    data class Info(val text: String) : GlyphEvent
    data class Heard(val name: String) : GlyphEvent
    data class Answer(val pong: Pong) : GlyphEvent
    data class SosChanged(val sos: Int) : GlyphEvent
}

const val MAX_MESSAGE_CHARS = 30
private const val MAX_MESSAGES = 60

class GlyphParser {
    private val mates = ArrayList<Mate>()
    private var log: MutableList<Message>? = null
    private val books = ArrayList<String>()
    private var pageHead: Pair<Int, String>? = null
    private val pageText = StringBuilder()

    /** The state after [line], and what the line means for the user, if anything. */
    fun apply(s: GlyphState, line: String, now: Long, clock: String): Pair<GlyphState, GlyphEvent?> {
        val colon = line.indexOf(':')
        val tag = if (colon < 0) line.trim() else line.substring(0, colon)
        val body = if (colon < 0) "" else line.substring(colon + 1)
        val seen = s.copy(seenAt = now)
        return when (tag) {
            "W_HI" -> {
                val f = body.split('|', limit = 6)
                log = ArrayList()
                seen.copy(
                    locked = false,
                    name = f.getOrElse(1) { "" },
                    team = f.getOrElse(2) { "" },
                    version = f.getOrElse(3) { "" },
                    secure = f.getOrNull(4) == "1",
                    powerMode = f.getOrNull(5)?.toIntOrNull() ?: 0,
                ) to null
            }
            "W_ST" -> {
                val f = body.split('|')
                if (f.size < 12) return seen to null
                val sos = f[7].toIntOrNull() ?: 0
                val next = seen.copy(
                    battery = f[0].toIntOrNull() ?: -1,
                    charging = f[1] == "1",
                    sats = f[2].toIntOrNull() ?: 0,
                    fix = f[3] == "1",
                    lat = f[4].toDoubleOrNull() ?: 0.0,
                    lon = f[5].toDoubleOrNull() ?: 0.0,
                    clock = f[6],
                    sos = sos,
                    sosInfo = f[8].toLongOrNull() ?: 0,
                    recording = f[9] == "1",
                    recM = f[10].toLongOrNull() ?: 0,
                    recS = f[11].toLongOrNull() ?: 0,
                )
                next to (if (sos != s.sos) GlyphEvent.SosChanged(sos) else null)
            }
            "W_MATE" -> {
                val f = body.split('|', limit = 6)
                val i = f.getOrNull(0)?.toIntOrNull() ?: return seen to null
                val count = f.getOrNull(1)?.toIntOrNull() ?: return seen to null
                if (count == 0) {
                    mates.clear()
                    return seen.copy(mates = emptyList()) to null
                }
                if (i == 0) mates.clear()
                if (f.size == 6) {
                    mates.add(Mate(f[5], f[2].toIntOrNull() ?: -1, f[3].toIntOrNull() ?: -1, f[4].toLongOrNull() ?: 0))
                }
                if (i == count - 1) {
                    val all = mates.sortedWith(compareBy({ !it.located }, { it.distM }))
                    mates.clear()
                    seen.copy(mates = all) to null
                } else seen to null
            }
            "W_ROUTE" -> {
                if (body.isBlank()) return seen.copy(route = null) to null
                val f = body.split('|')
                val total = f.getOrNull(1)?.toIntOrNull() ?: 0
                seen.copy(
                    route = if (total > 0) Route(
                        f[0].ifBlank { "Route" }, total,
                        f.getOrNull(2)?.toIntOrNull() ?: 0, f.getOrNull(3)?.toIntOrNull() ?: 0,
                    ) else null,
                ) to null
            }
            "W_LOG" -> {
                parseMessage(body, clock)?.let { m -> log?.add(m) }
                seen to null
            }
            "W_END" -> {
                val fromGlyph = log ?: emptyList()
                log = null
                val merged = merge(s.messages, fromGlyph)
                // New to the watch while it was away: unread, unless the watch
                // had no conversation yet (a first link shows history, not news).
                val missed = if (s.messages.isEmpty()) 0 else fromGlyph.count { l ->
                    (l.kind == Kind.IN || l.kind == Kind.SOS) && s.messages.none { it.sameAs(l) }
                }
                seen.copy(ready = true, locked = false, messages = merged, unread = s.unread + missed) to null
            }
            "W_MSG" -> {
                val m = parseMessage(body, clock) ?: return seen to null
                val incoming = m.kind == Kind.IN || m.kind == Kind.SOS
                seen.copy(
                    messages = (s.messages + m).takeLast(MAX_MESSAGES),
                    unread = if (incoming) s.unread + 1 else s.unread,
                ) to (if (incoming) GlyphEvent.Incoming(m) else null)
            }
            "W_ACK" -> {
                val who = body.trim()
                if (who.isEmpty()) return seen to null
                val idx = s.messages.indexOfLast { it.kind == Kind.OUT }
                if (idx < 0) return seen to GlyphEvent.Heard(who)
                val m = s.messages[idx]
                val updated = if (who in m.heardBy) m else m.copy(heardBy = m.heardBy + who)
                seen.copy(messages = s.messages.toMutableList().also { it[idx] = updated }) to GlyphEvent.Heard(who)
            }
            "W_PONG" -> {
                val f = body.split('|')
                val p = Pong(f.getOrElse(0) { "?" }, f.getOrNull(1)?.toIntOrNull() ?: 0, f.getOrNull(2)?.toFloatOrNull() ?: 0f)
                seen.copy(pongs = s.pongs.filter { it.name != p.name } + p) to GlyphEvent.Answer(p)
            }
            "W_SOS" -> {
                val f = body.split('|')
                val sos = f.getOrNull(0)?.toIntOrNull() ?: 0
                seen.copy(sos = sos, sosInfo = f.getOrNull(1)?.toLongOrNull() ?: 0) to
                    (if (sos != s.sos) GlyphEvent.SosChanged(sos) else null)
            }
            "W_ENV" -> {
                val f = body.split('|')
                if (f.size < 5) return seen to null
                seen.copy(
                    env = Env(
                        f[0].toFloatOrNull() ?: 0f, f[1].toFloatOrNull()?.toInt() ?: 0, f[2],
                        f[3] == "1", f[4].toLongOrNull() ?: 0,
                    ),
                ) to null
            }
            "W_BOOK" -> {
                val f = body.split('|', limit = 3)
                val i = f.getOrNull(0)?.toIntOrNull() ?: return seen to null
                val count = f.getOrNull(1)?.toIntOrNull() ?: return seen to null
                if (count == 0) {
                    books.clear()
                    return seen.copy(books = emptyList()) to null
                }
                if (i == 0) books.clear()
                f.getOrNull(2)?.let { books.add(it) }
                if (i == count - 1) {
                    val all = books.toList()
                    books.clear()
                    seen.copy(books = all) to null
                } else seen to null
            }
            "W_PAGE" -> {
                val f = body.split('|', limit = 2)
                pageHead = (f.getOrNull(0)?.toIntOrNull() ?: 0) to f.getOrElse(1) { "" }
                pageText.setLength(0)
                seen to null
            }
            "W_TXT" -> {
                if (pageHead != null) pageText.append(body)
                seen to null
            }
            "W_PEND" -> {
                val head = pageHead ?: return seen to null
                pageHead = null
                seen.copy(page = BookPage(head.second, head.first, pageText.toString().trim())) to null
            }
            "W_INFO" -> seen to GlyphEvent.Info(body.trim())
            "W_LOCK" -> seen.copy(locked = true, ready = true) to null
            else -> seen to null
        }
    }

    companion object {
        /** "kind|time|text" -> a message; GLYPH's clock when it has one, else the watch's. */
        fun parseMessage(body: String, clock: String): Message? {
            val f = body.split('|', limit = 3)
            if (f.size < 3 || f[2].isBlank()) return null
            val kind = when (f[0]) {
                "out" -> Kind.OUT
                "sos" -> Kind.SOS
                "err" -> Kind.ERR
                else -> Kind.IN
            }
            val time = f[1].takeIf { it.isNotBlank() && it.any(Char::isDigit) } ?: clock
            return Message(kind, time, f[2])
        }

        /** The watch's own older messages, then GLYPH's last few, each once. */
        fun merge(mine: List<Message>, glyph: List<Message>): List<Message> {
            if (glyph.isEmpty()) return mine
            val older = mine.filter { m -> glyph.none { it.sameAs(m) } }
            val recent = glyph.map { g -> mine.firstOrNull { it.sameAs(g) } ?: g }
            return (older + recent).takeLast(MAX_MESSAGES)
        }
    }
}

// ---------------------------------------------------------------- formatting

fun formatDistance(m: Int): String = when {
    m < 0 -> "?"
    m < 1000 -> "$m m"
    m < 10_000 -> String.format(java.util.Locale.US, "%.1f km", m / 1000.0)
    else -> "${m / 1000} km"
}

fun formatAge(s: Long): String = when {
    s < 60 -> "now"
    s < 3600 -> "${s / 60} min ago"
    else -> "${s / 3600} h ago"
}

fun formatDuration(s: Long): String = when {
    s < 3600 -> "${s / 60} min"
    else -> "${s / 3600} h ${(s % 3600) / 60} min"
}

fun compassPoint(deg: Int): String {
    val points = arrayOf("N", "NE", "E", "SE", "S", "SW", "W", "NW")
    return points[(((deg % 360) + 360) % 360 + 22) / 45 % 8]
}

/** How well a range-ping answer was heard, in words. */
fun signalWords(rssi: Int, snr: Float): String = when {
    snr >= 5f && rssi > -100 -> "Strong"
    snr >= -5f -> "Good"
    snr >= -12f -> "Weak"
    else -> "At the edge"
}
