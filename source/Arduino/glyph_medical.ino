//file name:glyph_medical.ino
//
// The medical card: name, blood type, allergies, conditions and medicines,
// and whom to call. When the battery runs out GLYPH draws it as its last act,
// and the e-paper keeps it with no power at all. It is written in the app,
// stays in this GLYPH's flash, and never goes out by radio.
//
// From the phone (paired link only):
//   CMD_MED:<field>:<text>   set one field (0..4), empty text clears it
//   CMD_MED?                 answers SYS_MED:<field>:<text>, then SYS_MED_END
//   CMD_MEDSHOW              shows the card now

static const char *const MED_KEYS[MED_FIELDS] = { "med0", "med1", "med2", "med3", "med4" };

static String medField(int f) { return prefs.getString(MED_KEYS[f], ""); }

bool medicalFilled() {
    for (int f = MED_NAME; f < MED_FIELDS; f++) if (medField(f).length()) return true;
    return false;
}

static void sendIdleMode() {
    notifyPhone(String("SYS_MEDIDLE:")+(standbyMedical?"1":"0"));
    delay(BLE_NOTIFY_GAP_MS);
    notifyPhone(String("SYS_MEDGPS:")+(standbyGps?"1":"0"));
}

static void sendMedical() {
    for (int f = 0; f < MED_FIELDS; f++) {
        notifyPhone("SYS_MED:" + String(f) + ":" + medField(f));
        delay(BLE_NOTIFY_GAP_MS);
    }
    sendIdleMode();
    delay(BLE_NOTIFY_GAP_MS);
    notifyPhone("SYS_MED_END");
}

// True when the line was one.
bool handleMedicalCommand(const String &cmd) {
    if (cmd=="CMD_MEDIDLE:2" || cmd=="CMD_MEDIDLE:1" || cmd=="CMD_MEDIDLE:0") {
        uint8_t mode=cmd.endsWith(":2") ? 2 : cmd.endsWith(":1") ? 1 : 0;
        if(prefs.putUChar("medMode",mode)) {
            standbyMedical=mode!=0;
            standbyGps=mode==2;
            if(!showLastFix && !standbyGps) fieldFix[0]=0;
        }
        sendIdleMode();
        return true;
    }
    if (cmd == "CMD_MED?") { sendMedical(); return true; }
    if (cmd == "CMD_MEDSHOW") {
        if (inSetupPage()) return true;
        medicalPrompt=false;
        currentState = PAGE_MEDICAL;
        fullRefreshNeeded = true;
        requestUIUpdate = true;
        pingActivity();
        return true;
    }
    if (!cmd.startsWith("CMD_MED:")) return false;
    const int f = cmd.length() > 9 && cmd[9] == ':' ? cmd[8] - '0' : -1;
    if (f < 0 || f >= MED_FIELDS) { notifyPhone("SYS_MED_ERR:BAD FIELD"); return true; }
    char text[96];
    mtFoldText(cmd.substring(10).c_str(), text, sizeof(text));   // what the font has
    text[MED_MAX[f]] = 0;
    String clean(text);
    clean.trim();
    if (clean.length()) prefs.putString(MED_KEYS[f], clean);
    else prefs.remove(MED_KEYS[f]);
    notifyPhone("SYS_MED:" + String(f) + ":" + clean);
    return true;
}

static int medBlock(const char *label, const String &value, int y, int maxLines) {
    if (!value.length()) return y;
    const int w = display.width();
    u8g2Fonts.setFont(u8g2_font_5x7_tf);
    u8g2Fonts.setCursor(4, y + 9);
    u8g2Fonts.print(label);
    u8g2Fonts.setFont(u8g2_font_6x12_tf);
    const int left = 52;
    const char *s = value.c_str();
    for (int i = 0; i < maxLines && *s; i++) {
        size_t next;
        const size_t n = medLineLength(s, (w - left - 2) / 6, next);
        u8g2Fonts.setCursor(left, y + 10);
        u8g2Fonts.print(String(s).substring(0, n));
        s += next;
        y += 12;
    }
    return y + 2;
}

// Two 38-character rows fit each full 76-character field, including long words.
static void rescueRows(const char *label, const String &value, int y) {
    u8g2Fonts.setFont(u8g2_font_5x7_tf);
    u8g2Fonts.setCursor(3,y);
    u8g2Fonts.print(label);
    u8g2Fonts.setCursor(55,y);
    u8g2Fonts.print(value.length()?value.substring(0,38):String("--"));
    if(value.length()>38) {
        u8g2Fonts.setCursor(55,y+9);
        u8g2Fonts.print(value.substring(38));
    }
}

static void renderRescueCard() {
    display.fillRect(0,0,display.width(),17,GxEPD_BLACK);
    u8g2Fonts.setForegroundColor(GxEPD_WHITE);
    u8g2Fonts.setBackgroundColor(GxEPD_BLACK);
    u8g2Fonts.setFont(u8g2_font_6x12_tf);
    u8g2Fonts.setCursor(4,12);
    u8g2Fonts.print("+ MEDICAL ID");
    u8g2Fonts.setCursor(153,12);
    u8g2Fonts.print(batteryTrustedVoltage()>0.5f ? String("STANDBY  ")+getBatteryPercent()+"%" : String("STANDBY"));
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    u8g2Fonts.setCursor(4,29);
    u8g2Fonts.print(medField(MED_NAME));
    String blood=medField(MED_BLOOD);
    if(blood.length()){
        u8g2Fonts.setCursor(155,29);
        u8g2Fonts.print(String("BLOOD ")+blood);
    }
    String contact=medField(MED_CONTACT);
    u8g2Fonts.setCursor(4,43);
    u8g2Fonts.print(String("CALL   ")+(contact.length()?contact:String("--")));
    display.drawFastHLine(3,47,244,GxEPD_BLACK);
    rescueRows("ALLERGY",medField(MED_ALLERGY),56);
    rescueRows("MEDS/DX",medField(MED_CONDITION),75);
    display.drawFastHLine(3,88,244,GxEPD_BLACK);
    u8g2Fonts.setFont(u8g2_font_6x12_tf);
    u8g2Fonts.setCursor(4,102);
    String fix(fieldFix);
    int split=fix.indexOf(' ',5);
    if(split<=5) {
        u8g2Fonts.print("LAST GPS   NO VALID FIX");
        return;
    }
    u8g2Fonts.print(String("LAST GPS   ")+fix.substring(5,split));
    u8g2Fonts.setFont(u8g2_font_5x7_tf);
    u8g2Fonts.setCursor(4,116);
    u8g2Fonts.print(fix.substring(split+1)+" UTC  "+fixInfo);
}

// English labels on purpose: whoever finds it may not read the owner's language.
void renderMedical() {
    const int w = display.width();
    display.fillScreen(GxEPD_WHITE);
    if(currentState==STANDBY_MODE && standbyMedical && standbyGps && !battEmptyOnScreen) {
        renderRescueCard();
        return;
    }
    if(currentState==PAGE_MEDICAL && medicalPrompt && !battEmptyOnScreen) {
        u8g2Fonts.setForegroundColor(GxEPD_BLACK);
        u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
        u8g2Fonts.setFont(u8g2_font_helvB10_tf);
        u8g2Fonts.setCursor(8,24);
        u8g2Fonts.print("Standby / Medical ID");
        u8g2Fonts.setFont(u8g2_font_6x12_tf);
        u8g2Fonts.setCursor(8,50);
        u8g2Fonts.print("Anyone can read card + last GPS.");
        u8g2Fonts.setCursor(8,72);
        u8g2Fonts.print(standbyMedical?"B: Hide in standby":"B: Show card + last GPS");
        u8g2Fonts.setCursor(8,105);
        u8g2Fonts.print(standbyMedical && !standbyGps?"A: Cancel   C: Add last GPS":"A: Cancel   C: Card only");
        return;
    }
    display.fillRect(0, 0, w, 28, GxEPD_BLACK);
    display.fillRect(12, 5, 6, 18, GxEPD_WHITE);        // the cross
    display.fillRect(6, 11, 18, 6, GxEPD_WHITE);
    u8g2Fonts.setForegroundColor(GxEPD_WHITE);
    u8g2Fonts.setBackgroundColor(GxEPD_BLACK);
    String name = medField(MED_NAME);
    if (!name.length()) name = myName;
    u8g2Fonts.setFont(u8g2_font_helvB12_tf);
    const String blood = medField(MED_BLOOD);
    const int bloodW = blood.length() ? u8g2Fonts.getUTF8Width(blood.c_str()) + 10 : 0;
    if (u8g2Fonts.getUTF8Width(name.c_str()) > w - 40 - bloodW) u8g2Fonts.setFont(u8g2_font_helvB08_tf);
    const bool sleeping = currentState == STANDBY_MODE && !battEmptyOnScreen;
    const bool location = battEmptyOnScreen && showLastFix && fieldFix[0];
    u8g2Fonts.setCursor(32, (location || sleeping) ? 16 : 19);
    u8g2Fonts.print(name);
    if (sleeping) {
        u8g2Fonts.setFont(u8g2_font_5x7_tf);
        u8g2Fonts.setCursor(32,26);
        u8g2Fonts.print("STANDBY");
        if (batteryTrustedVoltage()>0.5f) u8g2Fonts.print(String("   BAT ")+getBatteryPercent()+"%");
    }
    if (location) {
        display.fillRect(0,20,w,8,GxEPD_WHITE);
        u8g2Fonts.setForegroundColor(GxEPD_BLACK);
        u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
        u8g2Fonts.setFont(u8g2_font_5x7_tf);
        u8g2Fonts.setCursor(3,27);
        u8g2Fonts.print(fieldFix);
    }
    if (bloodW) {
        u8g2Fonts.setFont(u8g2_font_helvB12_tf);
        display.fillRoundRect(w - bloodW - 4, location ? 0 : 4, bloodW, 20, 4, GxEPD_WHITE);
        u8g2Fonts.setForegroundColor(GxEPD_BLACK);
        u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
        u8g2Fonts.setCursor(w - bloodW + 1, location ? 16 : 19);
        u8g2Fonts.print(blood);
    }
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    if(location) { u8g2Fonts.setFont(u8g2_font_5x7_tf);u8g2Fonts.setCursor(3,36);u8g2Fonts.print(lastDetail); }
    int y = medBlock("ALLERGY", medField(MED_ALLERGY), location?39:31, 3);
    y = medBlock("MEDICAL", medField(MED_CONDITION), y, location?2:3);
    // Whom to call keeps its place at the bottom, however long the rest is.
    display.drawLine(0, GLASS_H - 15, w, GLASS_H - 15, GxEPD_BLACK);
    medBlock("CALL", medField(MED_CONTACT), GLASS_H - 14, 1);
}
