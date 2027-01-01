//file name:glyph_safety.ino
//
// The safety timer: "I am back in 2 hours". When the time is up GLYPH asks
// "are you OK?" on its screen and on the phone; with no answer in 3 minutes
// it sends an SOS by itself. It runs in standby and with the phone away.
// Shutting GLYPH down stops it, and says so.
//
// From the phone:
//   CMD_SAFE:<minutes>   start it, 0 stops it
//   CMD_SAFEOK           "I am fine": stops it while it asks
//   CMD_SAFE?            answers SYS_SAFE:<phase 0..3>|<seconds left>

static const uint32_t SAFETY_MAGIC = 0x5AFE0001;
RTC_NOINIT_ATTR SafetyTimer safety;             // survives a restart
static uint32_t safetyLookedAt = 0;
static int      safetyPick = 2;                 // index into the choices below
static const uint16_t SAFETY_CHOICES[] = { 30, 60, 120, 180, 240, 360, 480, 720 };
static const int SAFETY_CHOICE_COUNT = 8;
static bool     safetyBatteryTold = false;

void safetyBegin() {
    if (safety.magic != SAFETY_MAGIC || safety.phase > SAFE_ALARM || safety.leftMs > SAFETY_MAX_MIN * 60000UL) safety.stop();
    safety.magic = SAFETY_MAGIC;
    safetyLookedAt = millis();
}

bool safetyOn() { return safety.on(); }

static void safetyReport() {
    notifyPhone("SYS_SAFE:" + String((int)safety.phase) + "|" + String(safety.leftMs / 1000UL));
}

static void safetyRedraw() { requestUIUpdate = true; fullRefreshNeeded = false; }

void safetyStart(uint32_t minutes) {
    safety.start(minutes);
    safetyLookedAt = millis();
    safetyBatteryTold = false;
    safetyReport();
    safetyRedraw();
}

// Any answer while it asks.
void safetyAnswer() {
    if (safety.phase != SAFE_ASKING) return;
    safety.stop();
    safetyReport();
    currentState = PAGE_SAFETY;
    safetyRedraw();
}

// From loop() and standby. True while GLYPH has to be awake for it.
bool serviceSafety() {
    const uint32_t now = millis();
    const bool changed = safety.pass(now - safetyLookedAt);
    safetyLookedAt = now;
    if (changed) {
        safetyReport();
        if (safety.phase == SAFE_ASKING) {
            pushLoraHistory("!! [" + formatLocalTime() + "] ARE YOU OK? NO ANSWER: SOS");
        } else if (safety.phase == SAFE_ALARM) {
            // STEALTH cannot send. Someone who does not answer needs help more.
            if (currentPowerMode == STEALTH_MODE) {
                currentPowerMode = NORMAL_MODE;
                applyPowerMode(NORMAL_MODE);
            }
            safety.stop();
            startSosBroadcast();
        }
    }
    if (safety.phase != SAFE_ASKING) return false;
    sessionActivityTime = now;
    if (currentState != PAGE_SAFETY && currentState != STANDBY_MODE && !inSetupPage()) {
        currentState = PAGE_SAFETY;
        safetyRedraw();
    }
    static uint32_t drawnAt = 0;
    if (now - drawnAt > 20000) { drawnAt = now; safetyRedraw(); }
    return true;
}

// The battery is about to end the watch: the team should know why it went quiet.
void safetyBatteryLow() {
    if (!safety.on() || safetyBatteryTold) return;
    safetyBatteryTold = true;
    mtQueueTeam(MSG_TEXT, myName + ": my GLYPH battery is empty. My safety timer was on, check on me", true, MT_HOPS);
}

// True when the line was one.
bool handleSafetyCommand(const String &cmd) {
    if (cmd == "CMD_SAFE?") { safetyReport(); return true; }
    if (cmd == "CMD_SAFEOK") { safetyAnswer(); return true; }
    if (!cmd.startsWith("CMD_SAFE:")) return false;
    const long m = cmd.substring(9).toInt();
    safetyStart(m < 0 ? 0 : (uint32_t)m);
    return true;
}

static String safetySpan(uint32_t minutes) {
    char b[12];
    if (minutes < 60) snprintf(b, sizeof(b), "%lu min", (unsigned long)minutes);
    else if (minutes % 60) snprintf(b, sizeof(b), "%luh %02lum", (unsigned long)(minutes / 60), (unsigned long)(minutes % 60));
    else snprintf(b, sizeof(b), "%lu h", (unsigned long)(minutes / 60));
    return String(b);
}

String safetyMenuState() { return safety.on() ? safetySpan(safety.leftMs / 60000UL + 1) : String("OFF"); }

static void safetyCenter(const char *s, int contentW, int y) {
    u8g2Fonts.setCursor((contentW - u8g2Fonts.getUTF8Width(s)) / 2, y);
    u8g2Fonts.print(s);
}

void renderSafety() {
    const int w = display.width();
    const bool ro = currentLang == 0;
    if (safety.phase == SAFE_ASKING) {
        display.fillScreen(GxEPD_BLACK);
        u8g2Fonts.setForegroundColor(GxEPD_WHITE);
        u8g2Fonts.setBackgroundColor(GxEPD_BLACK);
        u8g2Fonts.setFont(u8g2_font_helvB18_tf);
        safetyCenter(ro ? "ESTI BINE?" : "ARE YOU OK?", w, 40);
        u8g2Fonts.setFont(u8g2_font_helvB10_tf);
        safetyCenter(ro ? "Apasa orice buton" : "Press any button", w, 66);
        char b[32];
        const uint32_t s = safety.leftMs / 1000UL;
        snprintf(b, sizeof(b), ro ? "SOS in %lu:%02lu" : "SOS in %lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60));
        display.fillRoundRect((w - 120) / 2, 80, 120, 26, 8, GxEPD_WHITE);
        u8g2Fonts.setForegroundColor(GxEPD_BLACK);
        u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
        safetyCenter(b, w, 98);
        return;
    }
    drawHeader(tr_safe[currentLang], false);
    const int contentW = w - 30, cx = contentW + 15;
    display.drawLine(contentW, 20, contentW, GLASS_H, GxEPD_BLACK);
    const bool on = safety.on();
    drawSidebarBtn(cx, 40, "A", "EXT");
    drawSidebarBtn(cx, 75, "C", on ? "+30" : "TIME");
    drawSidebarBtn(cx, 110, "B", on ? "STOP" : "START");
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    u8g2Fonts.setFont(u8g2_font_helvB24_tf);
    safetyCenter(safetySpan(on ? safety.leftMs / 60000UL + 1 : SAFETY_CHOICES[safetyPick]).c_str(), contentW, 64);
    u8g2Fonts.setFont(u8g2_font_6x10_tf);
    if (on) {
        safetyCenter(ro ? "pana te intreb daca esti bine" : "until I ask if you are OK", contentW, 84);
        safetyCenter(ro ? "B cand te-ai intors" : "B when you are back", contentW, 98);
    } else {
        safetyCenter(ro ? "Cand te intorci?" : "When are you back?", contentW, 84);
        safetyCenter(ro ? "Fara raspuns, trimit SOS." : "No answer then: I send SOS.", contentW, 98);
    }
}

void handleSafetyButtons(bool pA, bool pB, bool pC) {
    if (safety.phase == SAFE_ASKING) { safetyAnswer(); return; }
    if (pA) currentState = PAGE_MENU_MAIN;
    else if (pB) safetyStart(safety.on() ? 0 : SAFETY_CHOICES[safetyPick]);
    else if (pC && safety.on()) safetyStart(safety.leftMs / 60000UL + 31);
    else if (pC) safetyPick = (safetyPick + 1) % SAFETY_CHOICE_COUNT;
    safetyRedraw();
}
