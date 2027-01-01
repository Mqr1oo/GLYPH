//file name:glyph_setup.ino
//
// Setting GLYPH up from the phone, its settings afterwards, and its clock.
//
// The wizard on the screen (language, radio band, name, UTC offset) still
// works with the buttons and the old typed answers. The app does it in one
// go: CMD_SETUP applies everything and finishes the wizard. Each setting can
// be changed later on its own (CMD_NAME / CMD_LANG / CMD_FREQ / CMD_UTC);
// every change is answered with SYS_CFG, the current settings.
//
// The clock: GPS gives UTC, and sets the system clock, which keeps running
// through deep sleep. Without GPS time (indoors, STEALTH, a cold start) the
// system clock stands in, and the phone sets it on every link (CMD_TIME).

// Which wizard page the device is on, as the app names it.
const char *setupStage() {
    switch (currentState) {
        case PAGE_INIT_LANG: return "lang";
        case PAGE_INIT_FREQ: return "freq";
        case PAGE_INIT_NAME: return "name";
        case PAGE_INIT_TIME: return "utc";
        default:             return "done";
    }
}

int utcMinutes() { return timeOffset * 60 + timeOffsetMin; }

// -720..840 in steps of 15 (Nepal is +5:45, Newfoundland -3:30).
void setUtcMinutes(int m) {
    timeOffset = m / 60;            // both parts carry the sign
    timeOffsetMin = m % 60;
    tempTimeSelection = timeOffset;
    prefs.putInt("utcm", m);
    prefs.putInt("gmt", timeOffset);   // whole hours, for an older firmware after a downgrade
}

static bool validUtc(long m) { return m >= -720 && m <= 840 && m % 15 == 0; }

// The same rule the app applies: 1-16 characters, letters A-Z, digits,
// space and . _ - . The name travels inside LoRa packets as "name: text"
// and in "|"-separated lines, so ':' and '|' must never get in.
static bool cleanName(String &name) {
    name.trim();
    if (name.length() < 1 || name.length() > MAX_NAME_LEN) return false;
    for (unsigned int i = 0; i < name.length(); i++) {
        char c = name[i];
        bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')
               || c == ' ' || c == '.' || c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

// A whole number with nothing else around it ("12", "-330"); toInt() would
// read "abc" as 0, which is a valid language and a valid offset.
static bool parseWhole(String s, long &out) {
    s.trim();
    if (s.length() == 0 || s.length() > 6) return false;
    unsigned int i = (s[0] == '-' || s[0] == '+') ? 1 : 0;
    if (i == s.length()) return false;
    for (unsigned int k = i; k < s.length(); k++) if (s[k] < '0' || s[k] > '9') return false;
    out = s.toInt();
    return true;
}

void sendCfg() {
    char buf[64];
    snprintf(buf, sizeof(buf), "SYS_CFG:%d|%d|%d|%s", currentLang, (int)lroundf(currentFreq),
             utcMinutes(), myName.c_str());
    notifyPhone(buf);
}

void sendSetupStage() {
    notifyPhone(String("SYS_SETUP:") + setupStage());
}

// A short message over the page that is showing (e.g. "WELCOME, ANA").
void showNotice(const String &text, unsigned long ms) {
    uiNoticeText = text;
    uiNoticeUntil = millis() + ms;
    requestUIUpdate = true;
    fullRefreshNeeded = false;
}

static void applyLang(int lang) {
    currentLang = lang;
    tempLangSelection = lang;
    prefs.putInt("lang", lang);
}

// The radio band. The radio is started again on it and, unless in
// STEALTH, listens again.
static void applyFreq(int mhz) {
    currentFreq = (float)mhz;
    prefs.putFloat("freq", currentFreq);
    loraListening = false;
    beginRadio(currentFreq);
    radioListen();
}

static void applyName(const String &name) {
    myName = name;
    prefs.putString("name", myName);
}

// Setup and settings lines from the phone. True when the line was one.
bool handleSetupCommand(const String &cmd) {
    if (cmd.startsWith("CMD_SETUP:")) {
        // lang|freq|utcMin|name, all checked before anything changes.
        String a = cmd.substring(10);
        int p1 = a.indexOf('|'), p2 = a.indexOf('|', p1 + 1), p3 = a.indexOf('|', p2 + 1);
        if (p1 < 0 || p2 < 0 || p3 < 0) { notifyPhone("SYS_CFG_ERR:BAD ARGS"); return true; }
        long lang, freq, utc;
        String name = a.substring(p3 + 1);
        if (!parseWhole(a.substring(0, p1), lang) || lang < 0 || lang >= LANG_COUNT) { notifyPhone("SYS_CFG_ERR:BAD LANG"); return true; }
        if (!parseWhole(a.substring(p1 + 1, p2), freq) || (freq != 868 && freq != 915)) { notifyPhone("SYS_CFG_ERR:BAD FREQ"); return true; }
        if (!parseWhole(a.substring(p2 + 1, p3), utc) || !validUtc(utc)) { notifyPhone("SYS_CFG_ERR:BAD UTC"); return true; }
        if (!cleanName(name)) { notifyPhone("SYS_CFG_ERR:BAD NAME"); return true; }

        // Exactly what finishing every wizard page by hand saves.
        applyLang((int)lang);
        applyName(name);
        setUtcMinutes((int)utc);
        prefs.putString("version", OS_VERSION);
        applyFreq((int)freq);
        currentState = PAGE_MENU_MAIN;
        applyPowerMode(currentPowerMode);
        fullRefreshNeeded = true;
        showNotice(String(tr_welcome[currentLang]) + ", " + myName, 3000);
        notifyPhone("SYS_SETUP:done"); delay(BLE_NOTIFY_GAP_MS);
        sendCfg();
        return true;
    }
    if (cmd.startsWith("CMD_NAME:")) {
        String name = cmd.substring(9);
        if (!cleanName(name)) { notifyPhone("SYS_CFG_ERR:BAD NAME"); return true; }
        applyName(name);
        if (currentState == PAGE_INIT_NAME) currentState = PAGE_INIT_TIME;   // the wizard moves on
        requestUIUpdate = true; fullRefreshNeeded = false;
        sendCfg();
        return true;
    }
    if (cmd.startsWith("CMD_LANG:")) {
        long lang;
        if (!parseWhole(cmd.substring(9), lang) || lang < 0 || lang >= LANG_COUNT) { notifyPhone("SYS_CFG_ERR:BAD LANG"); return true; }
        applyLang((int)lang);
        if (currentState == PAGE_INIT_LANG) currentState = PAGE_INIT_FREQ;
        requestUIUpdate = true; fullRefreshNeeded = false;
        sendCfg();
        return true;
    }
    if (cmd.startsWith("CMD_FREQ:")) {
        long freq;
        if (!parseWhole(cmd.substring(9), freq) || (freq != 868 && freq != 915)) { notifyPhone("SYS_CFG_ERR:BAD FREQ"); return true; }
        applyFreq((int)freq);
        if (currentState == PAGE_INIT_FREQ) {
            prefs.putString("version", OS_VERSION);
            currentState = PAGE_INIT_NAME;
        }
        requestUIUpdate = true; fullRefreshNeeded = false;
        sendCfg();
        return true;
    }
    if (cmd.startsWith("CMD_UTC:")) {
        long utc;
        if (!parseWhole(cmd.substring(8), utc) || !validUtc(utc)) { notifyPhone("SYS_CFG_ERR:BAD UTC"); return true; }
        setUtcMinutes((int)utc);
        if (currentState == PAGE_INIT_TIME) { currentState = PAGE_MENU_MAIN; applyPowerMode(currentPowerMode); fullRefreshNeeded = true; }
        else fullRefreshNeeded = false;
        requestUIUpdate = true;
        sendCfg();
        return true;
    }
    if (cmd.startsWith("CMD_TIME:")) {
        long long t = atoll(cmd.substring(9).c_str());
        if (t > 1700000000LL && t < 4102444800LL) setSystemClock(t);   // 2023..2100
        return true;
    }
    return false;
}

// Called from checkBLEInput(): the wizard page goes to the phone when it
// changes, and when a link becomes usable while the wizard is open. Also
// takes the notice off the screen when its time is up.
void serviceSetup(bool linkUsable) {
    static const char *lastStage = nullptr;
    if (uiNoticeUntil && (long)(millis() - uiNoticeUntil) > 0) {
        uiNoticeUntil = 0;
        requestUIUpdate = true;
        fullRefreshNeeded = false;
    }
    if (!linkUsable) { lastStage = nullptr; return; }
    const char *st = setupStage();
    if (lastStage == nullptr) {
        lastStage = st;
        if (strcmp(st, "done") != 0) sendSetupStage();
    } else if (strcmp(st, lastStage) != 0) {
        lastStage = st;
        sendSetupStage();
    }
}

// ---------------------------------------------------------------- clock
void setSystemClock(long long epoch) {
    struct timeval tv;
    tv.tv_sec = (time_t)epoch;
    tv.tv_usec = 0;
    settimeofday(&tv, nullptr);
}

// From sensorTask, once a second. gpsGaveTime: a fresh PVT with valid time.
void serviceClock(bool gpsGaveTime) {
    static unsigned long lastGpsTime = 0, lastSync = 0;
    if (gpsGaveTime) {
        lastGpsTime = millis();
        // The system clock follows GPS, checked once a minute.
        if (lastSync == 0 || millis() - lastSync > 60000UL) {
            lastSync = millis();
            long long e = epochFromUtc(gpsYear, gpsMonth, gpsDay, gpsHour, gpsMinute, gpsSecond);
            long long now = (long long)time(nullptr);
            if (e - now > 1 || now - e > 1) setSystemClock(e);
        }
        return;
    }
    // A PVT arrives about once a second: give it a moment before standing in.
    if (lastGpsTime != 0 && millis() - lastGpsTime < 3000UL) return;
    time_t now = time(nullptr);
    if (now < 1700000000) return;          // never set since power-up
    struct tm t;
    gmtime_r(&now, &t);
    gpsYear = t.tm_year + 1900;
    gpsMonth = t.tm_mon + 1;
    gpsDay = t.tm_mday;
    gpsHour = t.tm_hour;
    gpsMinute = t.tm_min;
    gpsSecond = t.tm_sec;
    gpsTimeValid = true;
}
