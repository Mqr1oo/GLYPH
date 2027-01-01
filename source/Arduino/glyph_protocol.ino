//file name:glyph_protocol.ino
// What a team packet holds, before sealing and after opening (glyph_mt.ino).
// Pure functions, no hardware, so the PC test suite covers them.
//
//   [0]     message type; the top bit says a position follows
//   [1..4]  counter, little-endian
//   [5..12] latitude and longitude, 1e-7 degrees (only with that bit)
//   rest    "name: text", UTF-8

RTC_DATA_ATTR uint32_t txCounter = 0;

static const uint8_t TEAM_HAS_POSITION = 0x80;

String extractSender(const String &body) {
    int colonIdx = body.indexOf(':');
    if (colonIdx <= 0) return "";
    String name = body.substring(0, colonIdx);
    name.trim();
    return name;
}

// Returns the length, 0 when there is nothing to send. A text too long for
// cap is cut between two letters. Position 0,0 means there is none.
size_t buildTeamPlain(uint8_t *out, size_t cap, uint8_t type, uint32_t counter,
                      const String &body, double lat, double lon) {
    const bool pos = lat != 0.0 || lon != 0.0;
    const size_t head = pos ? 13 : 5;
    if (body.length() == 0 || cap <= head) return 0;
    out[0] = type | (pos ? TEAM_HAS_POSITION : 0);
    mtPut32(out + 1, counter);
    if (pos) {
        mtPut32(out + 5, (uint32_t)(int32_t)lround(lat * 1e7));
        mtPut32(out + 9, (uint32_t)(int32_t)lround(lon * 1e7));
    }
    const size_t n = mtUtf8Cut(body.c_str(), body.length(), cap - head);
    memcpy(out + head, body.c_str(), n);
    return head + n;
}

// Reports what a packet is and decides nothing. The replay check is separate
// because it needs sender state.
GlyphMessage parseTeamPlain(const uint8_t *in, size_t len) {
    GlyphMessage m;
    if (len < 6) return m;
    m.type = in[0] & ~TEAM_HAS_POSITION;
    m.counter = mtGet32(in + 1);
    size_t head = 5;
    if (in[0] & TEAM_HAS_POSITION) {
        if (len < 14) return m;
        head = 13;
        m.lat = (int32_t)mtGet32(in + 5) / 1e7;
        m.lon = (int32_t)mtGet32(in + 9) / 1e7;
        m.hasCoords = m.lat >= -90.0 && m.lat <= 90.0 && m.lon >= -180.0 && m.lon <= 180.0;
    }
    char text[256];
    size_t n = len - head;
    if (n > sizeof(text) - 1) n = sizeof(text) - 1;
    for (size_t i = 0; i < n; i++) text[i] = in[head + i] < 0x20 ? ' ' : (char)in[head + i];
    text[n] = 0;
    m.body = text;
    m.sender = extractSender(m.body);
    m.valid = m.body.length() > 0;
    return m;
}

// The counter lives inside the sealed part: the seal proves a message was not
// altered, not that it is new, so without it a recorded packet replays
// cleanly. Relays and retries change the order packets arrive in, so the
// last 32 counters of each sender are remembered one by one: each is taken
// once, in any order, and anything older is refused. A sender's counter never
// starts over (nextTxCounter).
struct SenderWindow { String name; uint32_t last; uint32_t seen; };
static const int SENDER_WINDOWS = 12;
static SenderWindow senderWindows[SENDER_WINDOWS];
static int senderWindowNext = 0;

// True the first time a sender's counter is seen.
bool takeCounter(const String &sender, uint32_t counter) {
    for (SenderWindow &w : senderWindows) {
        if (w.name.length() == 0 || w.name != sender) continue;
        if (counter > w.last) {
            const uint32_t step = counter - w.last;
            w.seen = step < 32 ? (w.seen << step) | 1u : 1u;
            w.last = counter;
            return true;
        }
        const uint32_t back = w.last - counter;
        if (back >= 32 || (w.seen >> back) & 1u) return false;
        w.seen |= 1u << back;
        return true;
    }
    if (sender.length() == 0) return true;      // nothing to compare against
    SenderWindow &w = senderWindows[senderWindowNext];
    senderWindowNext = (senderWindowNext + 1) % SENDER_WINDOWS;
    w.name = sender;
    w.last = counter;
    w.seen = 1;
    return true;
}

// A line of the messenger page (loraHistory) as the watch reads it,
// "kind|time|text":
//   ">> [12:05] ANA: on my way"    sent         out
//   "!! [12:05] NOT SENT: hello"   not sent     err
//   "[12:05] SOS LEO SOS! LAT:.."  an SOS       sos
//   "[12:05] LEO: ok"              received     in
String watchHistoryLine(const String &entry) {
    String kind = "in";
    String s = entry;
    if (s.startsWith(">> "))      { kind = "out"; s = s.substring(3); }
    else if (s.startsWith("!! ")) { kind = "err"; s = s.substring(3); }
    String time = "";
    if (s.startsWith("[")) {
        int close = s.indexOf("] ");
        if (close > 0) {
            time = s.substring(1, close);
            s = s.substring(close + 2);
        }
    }
    if (kind == "in" && s.startsWith("SOS ")) { kind = "sos"; s = s.substring(4); }
    return kind + "|" + time + "|" + s;
}
