//file name:glyph_watch.ino
// GLYPH Watch: the Wear OS app (wear/ in the repo), on a Bluetooth link of
// its own next to the phone's (ble_phone.ino keeps the two apart). It shows
// the team, the messages and SOS, and it can send a message, start or stop
// SOS and ask who hears GLYPH. One line per notification, fields split by
// '|', free text always last so it may contain one.
//
// From GLYPH:
//   W_HI:<proto>|<name>|<team>|<version>|<secure 0/1>|<power mode>
//   W_ST:<batt>|<charging>|<sats>|<fix>|<lat>|<lon>|<time>|<sos>|<sos n>|<rec>|<rec m>|<rec s>
//        sos: 0 off, 1 sending (n = round), 2 waiting for the next round (n = seconds)
//   W_MATE:<i>|<count>|<dist m>|<bearing>|<age s>|<name>    count 0: no teammates;
//        dist and bearing -1 without a position
//   W_ROUTE:<name>|<total m>|<left m>|<off m>               empty: no route
//   W_LOG:<kind>|<time>|<text>   the messages from before the watch connected
//   W_MSG:<kind>|<time>|<text>   a message now; kind: in, out, sos, err
//   W_ACK:<name>                 a teammate heard the last message sent
//   W_PONG:<name>|<rssi>|<snr>   an answer to W_PING
//   W_SOS:<sos>|<n>              SOS changed, as in W_ST
//   W_INFO:<text>                what GLYPH said about a command from the watch
//   W_END                        the answer to W_STATE is complete
//   W_ENV:<temp>|<hum>|<health>|<sd 0/1>|<uptime s>   with every W_ST
//   W_BOOK:<i>|<count>|<title>   the books on the card (count 0: none)
//   W_PAGE:<percent>|<title>, W_TXT:<text>..., W_PEND
//                                the page on GLYPH's reader, while the watch reads along
//
// From the watch:
//   W_STATE        everything above, once
//   W_RATE:<s>     how often W_ST and the team come (3-120 s; screen on/off)
//   W_SEND:<text>  a message to the team
//   W_SOS:1 / W_SOS:0, W_PING
//   W_KEY:<A|B|C|AL|BL|CL>   GLYPH's buttons, pressed or held
//   W_GO:<1-7>     a page on GLYPH (map, messenger, clock, team, power, language, books)
//   W_PWR:<0-2>    power mode;  W_SEC:<0|1> team encryption;  W_REC:<0|1> track recording
//   W_BOOKS        the list of books;  W_OPEN:<i> opens one on GLYPH
//   W_READ:<0|1>   send the reader's page to the watch at every turn

static const int WATCH_PROTO = 1;
static unsigned long watchRateMs = 15000;
static unsigned long watchLastTick = 0;
static unsigned long watchCmdAt = 0;      // the last command, to route GLYPH's answer
static bool watchWasReady = false;
static bool watchRouteSent = false;
static bool watchReading = false;         // the watch shows the reader's pages

void notifyWatch(const String &line) {
    if (!watchLinkReady() || !pWatchTx) return;
    pWatchTx->setValue(line.c_str());
    pWatchTx->notify();
}

// A burst of lines needs the gaps the phone's telemetry has: the stack's
// queue is small.
static void watchSend(const String &line) {
    notifyWatch(line);
    delay(BLE_NOTIFY_GAP_MS);
}

// Names travel as fields: a '|' in one would split it.
static String watchField(String s) {
    s.replace("|", "/");
    return s;
}

static int watchSosState() {
    return sosActive() ? 1 : (sosArmed() ? 2 : 0);
}

static long watchSosInfo() {
    return sosActive() ? sosRounds() : sosSecondsToNext();
}

static void sendWatchMates(double myLat, double myLon, bool fix) {
    int idx[MAX_TEAMMATES];
    int count = 0;
    for (int i = 0; i < teammateCount && i < MAX_TEAMMATES; i++) {
        if (teammates[i].name.length() > 0) idx[count++] = i;
    }
    if (count == 0) { watchSend("W_MATE:0|0"); return; }
    for (int k = 0; k < count; k++) {
        const Teammate &t = teammates[idx[k]];
        long dist = -1, brg = -1;
        if (fix) {
            dist = lround(calculateDistance(myLat, myLon, t.lat, t.lon) * 1000.0);
            brg = lround(calculateBearing(myLat, myLon, t.lat, t.lon)) % 360;
        }
        unsigned long age = (millis() - t.lastSeen) / 1000UL;
        char buf[48];
        snprintf(buf, sizeof(buf), "W_MATE:%d|%d|%ld|%ld|%lu|", k, count, dist, brg, age);
        watchSend(String(buf) + watchField(t.name));
    }
}

// Position, battery, SOS and the recording; then the team and the route.
static void sendWatchTick() {
    bool fix = hasGpsFix || simActive;
    double lat = 0, lon = 0;
    if (fix) getGpsPosition(lat, lon);
    unsigned long recM = 0, recS = 0;
    if (isRecording) {
        recM = (unsigned long)lround(sessionTotalDistance * 1000.0);
        recS = (recStartedMs ? millis() - recStartedMs : millis()) / 1000UL;
    }
    String clock = gpsTimeValid ? formatLocalTime() : String("");
    char buf[160];
    snprintf(buf, sizeof(buf), "W_ST:%d|%d|%u|%d|%.5f|%.5f|%s|%d|%ld|%d|%lu|%lu",
             batteryShownPercent(), batteryCharging() ? 1 : 0, (unsigned)lastSIV, fix ? 1 : 0,
             lat, lon, clock.c_str(), watchSosState(), watchSosInfo(),
             isRecording ? 1 : 0, recM, recS);
    watchSend(buf);
    String bad = healthBadge();
    snprintf(buf, sizeof(buf), "W_ENV:%.1f|%.0f|%s|%d|%lu", currentTemp, currentHum,
             bad.length() ? bad.c_str() : "OK", sdDetected ? 1 : 0, (unsigned long)(millis() / 1000UL));
    watchSend(buf);
    sendWatchMates(lat, lon, fix);

    char route[80];
    if (routeStatus(route, sizeof(route))) {
        watchSend(String("W_ROUTE:") + route);
        watchRouteSent = true;
    } else if (watchRouteSent && currentKmlOverlay.length() == 0) {
        watchSend("W_ROUTE:");
        watchRouteSent = false;
    }
}

static void sendWatchHello() {
    watchSend("W_HI:" + String(WATCH_PROTO) + "|" + watchField(myName) + "|" + watchField(myTeam)
              + "|" + OS_VERSION + "|" + (secureMode ? "1" : "0") + "|" + String((int)currentPowerMode));
}

static void sendWatchState() {
    sendWatchHello();
    watchRouteSent = true;          // a watch that knew a route hears that it ended
    sendWatchTick();
    for (int i = loraMsgCount - 1; i >= 0; i--) {
        if (loraHistory[i].length() > 0) watchSend("W_LOG:" + watchHistoryLine(loraHistory[i]));
    }
    watchSend("W_END");
    watchLastTick = millis();
}

static void watchSendMessage(String text) {
    text.replace("\r", " ");
    text.replace("\n", " ");
    text.trim();
    if (text.length() == 0) return;
    text = fitMessage(text);
    if (currentPowerMode == STEALTH_MODE) { watchSend("W_INFO:STEALTH mode: the radio is silent"); return; }
    // The phone's path: the message goes out as if typed on GLYPH, and
    // its [TX] line (or the failure) reaches the watch through watchHears().
    String draft = msgDraft;
    msgDraft = text;
    executeSendMsg();
    msgDraft = draft;
}

// The books on the card, by title, in GLYPH's own order.
static void sendWatchBooks() {
    scanBooks();
    int count = bookFileCount - 1;           // slot 0 is "back to the menu"
    if (count <= 0) { watchSend("W_BOOK:0|0"); return; }
    for (int i = 0; i < count; i++) {
        watchSend("W_BOOK:" + String(i) + "|" + String(count) + "|" + watchField(bookDisplayName(bookFiles[i + 1])));
    }
}

// The page on GLYPH's reader, in pieces that fit a notification. A cut
// never falls inside a UTF-8 character.
static void sendWatchPage() {
    String title, text;
    int pct = 0;
    if (!readerPageText(title, pct, text)) return;
    watchSend("W_PAGE:" + String(pct) + "|" + watchField(title));
    const int CHUNK = 180;
    unsigned int at = 0;
    while (at < text.length()) {
        unsigned int end = at + CHUNK;
        if (end >= text.length()) end = text.length();
        else while (end > at + 1 && ((uint8_t)text[end] & 0xC0) == 0x80) end--;
        watchSend("W_TXT:" + text.substring(at, end));
        at = end;
    }
    watchSend("W_PEND");
}

// From renderReader(): a page was drawn.
void watchReaderPage() {
    if (watchReading && watchLinkReady()) sendWatchPage();
}

// What the phone app's own commands do, asked by the watch.
static void watchControl(const String &line) {
    if (line.startsWith("W_KEY:")) {
        String k = line.substring(6);
        if (k == "A" || k == "B" || k == "C" || k == "AL" || k == "BL" || k == "CL") {
            processVirtualCommand(k + "@");
        }
    } else if (line.startsWith("W_GO:")) {
        long page = line.substring(5).toInt();
        if (page >= 1 && page <= 7) processVirtualCommand(String(page) + "@");
    } else if (line.startsWith("W_PWR:")) {
        processVirtualCommand("CMD_PWR:" + String(line.substring(6).toInt()));
        sendWatchHello();
    } else if (line.startsWith("W_SEC:")) {
        processVirtualCommand(line.substring(6) == "1" ? "CMD_SEC:ON" : "CMD_SEC:OFF");
        sendWatchHello();
    } else if (line.startsWith("W_REC:")) {
        bool want = line.substring(6) == "1";
        if (want != isRecording) virt_comboAB = true;   // the A+B hold, as on GLYPH
    }
}

static void handleWatchLine(String line) {
    line.trim();
    if (line.length() == 0) return;
    if (line.startsWith("W_RATE:")) {
        long s = line.substring(7).toInt();
        if (s < 3) s = 3;
        if (s > 120) s = 120;
        watchRateMs = (unsigned long)s * 1000UL;
        return;
    }
    watchCmdAt = millis();
    pingActivity();
    if (line == "W_STATE")             sendWatchState();
    else if (line.startsWith("W_SEND:")) watchSendMessage(line.substring(7));
    else if (line == "W_SOS:1")        startSosBroadcast();
    else if (line == "W_SOS:0")        stopSosCompletely();
    else if (line == "W_PING")         sendRangePing();
    else if (line == "W_BOOKS")        sendWatchBooks();
    else if (line.startsWith("W_OPEN:")) { watchReading = true; openBookFromWatch(line.substring(7).toInt()); }
    else if (line.startsWith("W_READ:")) {
        watchReading = line.substring(7) == "1";
        if (watchReading && currentState == PAGE_READER) sendWatchPage();
    }
    else if (line.startsWith("W_KEY:") || line.startsWith("W_GO:") || line.startsWith("W_PWR:")
             || line.startsWith("W_SEC:") || line.startsWith("W_REC:")) watchControl(line);
    else                               watchSend("W_INFO:Update GLYPH to use this");
}

// From checkBLEInput(), in loop() and while locked.
void serviceWatch() {
    char line[WATCH_RX_BUF];
    bool ready = watchLinkReady();
    while (takeWatchLine(line, sizeof(line))) {
        if (ready) handleWatchLine(String(line));
    }
    if (!ready) { watchWasReady = false; watchReading = false; return; }
    if (!watchWasReady) {
        watchWasReady = true;
        watchRateMs = 15000;
        watchLastTick = millis();
    }
    if (millis() - watchLastTick >= watchRateMs) {
        watchLastTick = millis();
        sendWatchTick();
    }
}

// A message heard over LoRa (the receive path in GLYPH_.ino).
void watchHeard(bool sos, const String &body) {
    if (!watchLinkReady()) return;
    notifyWatch(String("W_MSG:") + (sos ? "sos" : "in") + "|" + formatLocalTime() + "|" + body);
}

// Every line for the phone passes here (notifyPhone): the few the watch
// wants too are turned into its own.
void watchHears(const String &msg) {
    if (!watchLinkReady()) return;
    if (msg.startsWith("SYS_SOS:")) {
        notifyWatch("W_SOS:" + msg.substring(8));
    } else if (msg.startsWith("[TX]: ")) {
        notifyWatch("W_MSG:out|" + formatLocalTime() + "|" + msg.substring(6));
    } else if (msg.startsWith("SYS_ACK:")) {
        // "SYS_ACK:<who heard>|<who heard>: <counter>><whose message>"
        int bar = msg.indexOf('|');
        int gt = msg.lastIndexOf('>');
        if (bar > 8 && gt > bar && msg.substring(gt + 1) == myName) {
            notifyWatch("W_ACK:" + msg.substring(8, bar));
        }
    } else if (msg.startsWith("SYS_RANGE:")) {
        // "SYS_RANGE:<name>|<rssi>|<snr>|<their text>": the first three
        int a = msg.indexOf('|');
        int b = a > 0 ? msg.indexOf('|', a + 1) : -1;
        int c = b > 0 ? msg.indexOf('|', b + 1) : -1;
        notifyWatch("W_PONG:" + (c > 0 ? msg.substring(10, c) : msg.substring(10)));
    } else if (msg.startsWith("[SYS] ")) {
        // An answer to what the watch just asked, or a battery warning.
        if (millis() - watchCmdAt < 5000UL || msg.indexOf("Battery") >= 0) {
            notifyWatch("W_INFO:" + msg.substring(6));
        }
    }
}
