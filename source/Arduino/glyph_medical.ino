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
    const String stored=medField(f);
    if(stored!=clean) notifyPhone("SYS_MED_ERR:WRITE FAILED");
    else notifyPhone("SYS_MED:" + String(f) + ":" + stored);
    return true;
}

// Reserve two lines even at the full 76-character limit. Use larger
// text whenever the complete value fits, with a fixed-width fallback.
static void rescueRows(const char *label, const String &value, int y) {
    u8g2Fonts.setFont(u8g2_font_5x7_tf);
    u8g2Fonts.setCursor(4,y);
    u8g2Fonts.print(label);
    if(value.length()<=32) {
        u8g2Fonts.setFont(u8g2_font_helvB08_tf);
        if(u8g2Fonts.getUTF8Width(value.c_str())>190) u8g2Fonts.setFont(u8g2_font_6x12_tf);
        u8g2Fonts.setCursor(55,y+1);
        u8g2Fonts.print(value.length()?value:String("--"));
        return;
    }
    u8g2Fonts.setCursor(55,y-3);u8g2Fonts.print(value.substring(0,38));
    if(value.length()>38){
        u8g2Fonts.setCursor(55,y+6);u8g2Fonts.print(value.substring(38));
    }
}

static const char *const idLabels[]={"EN","NAME","BLOOD","ALLERGY","MEDS/DX","CALL"};
static void medicalPanel(const char *const *labels, const String &status, bool location) {
    const String name=medField(MED_NAME), blood=medField(MED_BLOOD);
    const String contact=medField(MED_CONTACT);
    display.fillRoundRect(2,1,246,24,5,GxEPD_BLACK);
    display.fillRect(11,6,5,14,GxEPD_WHITE);
    display.fillRect(7,11,13,4,GxEPD_WHITE);
    u8g2Fonts.setForegroundColor(GxEPD_WHITE);
    u8g2Fonts.setBackgroundColor(GxEPD_BLACK);
    u8g2Fonts.setFont(u8g2_font_helvB10_tf);
    if(u8g2Fonts.getUTF8Width(name.c_str())>144)u8g2Fonts.setFont(u8g2_font_6x12_tf);
    u8g2Fonts.setCursor(26,18);
    u8g2Fonts.print(name.length()?name:String("Medical ID"));
    if(blood.length()){
        display.fillRoundRect(181,4,63,18,4,GxEPD_WHITE);
        u8g2Fonts.setForegroundColor(GxEPD_BLACK);
        u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
        u8g2Fonts.setFont(u8g2_font_5x7_tf);
        u8g2Fonts.setCursor(212-u8g2Fonts.getUTF8Width(labels[2])/2,11);
        u8g2Fonts.print(labels[2]);
        u8g2Fonts.setFont(u8g2_font_6x12_tf);
        u8g2Fonts.setCursor(212-3*blood.length(),21);u8g2Fonts.print(blood);
    }
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    u8g2Fonts.setFont(u8g2_font_5x7_tf);
    u8g2Fonts.setCursor(4,39);u8g2Fonts.print(labels[5]);
    u8g2Fonts.setFont(u8g2_font_helvB10_tf);
    if(u8g2Fonts.getUTF8Width(contact.c_str())>190)u8g2Fonts.setFont(u8g2_font_6x12_tf);
    u8g2Fonts.setCursor(50,40);u8g2Fonts.print(contact.length()?contact:String("--"));
    display.drawFastHLine(4,45,242,GxEPD_BLACK);
    rescueRows(labels[3],medField(MED_ALLERGY),58);
    rescueRows(labels[4],medField(MED_CONDITION),location?78:84);
    display.drawFastHLine(4,location?87:99,242,GxEPD_BLACK);
    u8g2Fonts.setFont(u8g2_font_6x12_tf);
    if(!location){
        u8g2Fonts.setCursor(5,115);u8g2Fonts.print(status);
        return;
    }
    String fix(fieldFix);
    int split=fix.length()>5?fix.indexOf(' ',5):-1;
    u8g2Fonts.setCursor(4,101);
    u8g2Fonts.print(split>5?String("LAST GPS  ")+fix.substring(5,split):String("LAST GPS  NO VALID FIX"));
    u8g2Fonts.setFont(u8g2_font_5x7_tf);
    u8g2Fonts.setCursor(4,111);
    if(split>5)u8g2Fonts.print(fix.substring(split+1)+" UTC");
    u8g2Fonts.setCursor(4,120);
    if(split>5)u8g2Fonts.print(fixInfo);
    u8g2Fonts.setCursor(245-5*status.length(),116);u8g2Fonts.print(status);
}

// English labels on purpose: whoever finds it may not read the owner's language.
void renderMedical() {
    display.fillScreen(GxEPD_WHITE);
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
    const bool sleeping=currentState==STANDBY_MODE && !battEmptyOnScreen;
    const bool location=battEmptyOnScreen ? showLastFix : sleeping && standbyMedical && standbyGps;
    String status=battEmptyOnScreen ? "LOW BATTERY" : sleeping ? "STANDBY" : "A Back                   C Standby";
    if(sleeping && batteryTrustedVoltage()>0.5f) status+="  "+String(getBatteryPercent())+"%";
    medicalPanel(idLabels,status,location);
}
