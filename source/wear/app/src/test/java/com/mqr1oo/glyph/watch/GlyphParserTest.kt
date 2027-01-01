package com.mqr1oo.glyph.watch

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/** The lines Arduino/glyph_watch.ino sends, read back into the watch's state. */
class GlyphParserTest {
    private val parser = GlyphParser()
    private var s = GlyphState()
    private val events = mutableListOf<GlyphEvent>()

    private fun feed(vararg lines: String) {
        for (l in lines) {
            val (next, e) = parser.apply(s, l, 1000L, "10:00")
            s = next
            e?.let { events += it }
        }
    }

    @Test fun fullStateAnswer() {
        feed(
            "W_HI:1|ANA|ALPHA|05.10.26|1|0",
            "W_ST:82|0|9|1|45.12345|25.54321|14:05|0|0|1|1530|3600",
            "W_MATE:0|2|1200|90|30|LEO",
            "W_MATE:1|2|320|270|600|MIRA",
            "W_ROUTE:Ridge loop|12000|4200|35",
            "W_LOG:in|13:50|LEO: on the ridge",
            "W_LOG:out|13:52|ANA: ok",
            "W_END",
        )
        assertEquals("ANA", s.name)
        assertEquals("ALPHA", s.team)
        assertTrue(s.secure)
        assertEquals(82, s.battery)
        assertEquals(9, s.sats)
        assertTrue(s.fix)
        assertEquals(45.12345, s.lat, 1e-9)
        assertTrue(s.recording)
        assertEquals(1530L, s.recM)
        // Nearest first.
        assertEquals(listOf("MIRA", "LEO"), s.mates.map { it.name })
        assertEquals(Route("Ridge loop", 12000, 4200, 35), s.route)
        assertEquals(2, s.messages.size)
        assertEquals("LEO", s.messages[0].sender)
        assertEquals("on the ridge", s.messages[0].body)
        assertTrue(s.ready)
        assertEquals(0, s.unread)   // a first link shows history, not news
    }

    @Test fun liveMessagesAckAndUnread() {
        feed("W_MSG:out|14:00|ANA: wait for me", "W_ACK:LEO", "W_ACK:LEO", "W_MSG:in|14:01|LEO: ok")
        assertEquals(listOf("LEO"), s.messages[0].heardBy)
        assertEquals(1, s.unread)
        assertTrue(events.any { it is GlyphEvent.Heard })
        assertTrue(events.last() is GlyphEvent.Incoming)
    }

    @Test fun sosFromTeammate() {
        feed("W_MSG:sos|--:--|LEO SOS! LAT:45.10000 LON:25.50000 BAT:40%")
        val m = s.messages.single()
        assertEquals(Kind.SOS, m.kind)
        assertEquals("LEO", m.sender)
        assertEquals("LAT:45.10000 LON:25.50000 BAT:40%", m.body)
        assertEquals("10:00", m.time)   // no clock on GLYPH: the watch's
    }

    @Test fun teammatesWithoutPositionAndEmptyTeam() {
        feed("W_MATE:0|1|-1|-1|5|LEO")
        assertFalse(s.mates.single().located)
        feed("W_MATE:0|0")
        assertTrue(s.mates.isEmpty())
    }

    @Test fun nameWithBarStaysWhole() {
        feed("W_MATE:0|1|50|10|1|A/B|C")
        assertEquals("A/B|C", s.mates.single().name)
    }

    @Test fun reconnectMergesWithoutDuplicates() {
        feed("W_MSG:in|13:00|LEO: one")
        s = s.copy(unread = 0)
        feed("W_HI:1|ANA|ALPHA|v|1|0", "W_LOG:in|13:00|LEO: one", "W_LOG:in|13:05|LEO: two", "W_END")
        assertEquals(listOf("LEO: one", "LEO: two"), s.messages.map { it.text })
        assertEquals(1, s.unread)   // "two" arrived while the watch was away
    }

    @Test fun sosStateAndRouteEnd() {
        feed("W_SOS:1|1")
        assertEquals(1, s.sos)
        assertTrue(events.last() is GlyphEvent.SosChanged)
        feed("W_SOS:2|60")
        assertEquals(60L, s.sosInfo)
        feed("W_ROUTE:Ridge|1000|500|0", "W_ROUTE:")
        assertNull(s.route)
    }

    @Test fun lockedAndPongs() {
        feed("W_LOCK")
        assertTrue(s.locked)
        feed("W_PONG:LEO|-97|4.5", "W_PONG:LEO|-90|6.0")
        assertEquals(1, s.pongs.size)
        assertEquals(-90, s.pongs.single().rssi)
    }

    @Test fun sensors() {
        feed("W_ENV:21.5|48|LOW BAT|0|3725")
        val e = s.env!!
        assertEquals(21.5f, e.tempC, 0.01f)
        assertEquals(48, e.humidity)
        assertEquals("LOW BAT", e.health)
        assertFalse(e.sd)
        assertEquals(3725L, e.uptimeS)
        feed("W_ENV:broken")
        assertEquals(e, s.env)
    }

    @Test fun bookList() {
        assertNull(s.books)
        feed("W_BOOK:0|3|Field Notes", "W_BOOK:1|3|Knots")
        assertNull(s.books)                       // not complete yet
        feed("W_BOOK:2|3|Stars | Planets")
        assertEquals(listOf("Field Notes", "Knots", "Stars | Planets"), s.books)
        feed("W_BOOK:0|0")
        assertEquals(emptyList<String>(), s.books)
    }

    @Test fun readerPage() {
        feed("W_PAGE:42|Field Notes", "W_TXT:Day one. The path ", "W_TXT:climbs.\nBy noon", "W_PEND")
        assertEquals(BookPage("Field Notes", 42, "Day one. The path climbs.\nBy noon"), s.page)
        feed("W_TXT:stray", "W_PEND")             // no W_PAGE first: ignored
        assertEquals(42, s.page!!.percent)
    }

    @Test fun formatting() {
        assertEquals("320 m", formatDistance(320))
        assertEquals("1.2 km", formatDistance(1200))
        assertEquals("12 km", formatDistance(12_400))
        assertEquals("N", compassPoint(0))
        assertEquals("NE", compassPoint(44))
        assertEquals("W", compassPoint(-90))
        assertEquals("now", formatAge(30))
        assertEquals("2 min ago", formatAge(150))
    }
}
