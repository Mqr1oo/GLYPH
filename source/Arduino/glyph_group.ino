//file name:glyph_group.ino
//
// The private group: a standard Meshtastic channel with its own name and key,
// so friends with any Meshtastic device can be in it. The app makes it (or
// joins one from a link) and shows the QR code; anyone without the key sees
// only noise. It lives next to PUBLIC and SECURE: all three are always heard,
// and the message page picks where GLYPH writes.
//
// From the phone:
//   CMD_GRP:<name>|<base64 key, 16 or 32 bytes>   keep this group
//   CMD_GRP:                                      leave it
//   CMD_GRP?                                      answers SYS_GRP:<name>|<base64 key>
//   CMD_CHAT:0|1|2                                write to public, team, group
//                                                 (answers SYS_SEC and SYS_CHAT)

static char    grpName[12] = "";                // Meshtastic allows 11 bytes
static uint8_t grpKey[32];
static uint8_t grpKeyLen = 0;                   // 0: no group
RTC_DATA_ATTR bool grpMode = false;             // GLYPH writes to the group

bool   groupOn() { return grpKeyLen != 0; }
bool   groupMode() { return grpMode && groupOn(); }
String groupName() { return String(grpName); }

static uint8_t groupHash() { return mtChannelHash(grpName, grpKey, grpKeyLen); }

void groupBegin() {
    const String n = prefs.getString("grpn", "");
    const size_t k = prefs.getBytesLength("grpk");
    if (n.length() && (k == 16 || k == 32)) {
        strlcpy(grpName, n.c_str(), sizeof(grpName));
        prefs.getBytes("grpk", grpKey, k);
        grpKeyLen = k;
    }
}

// 0 public, 1 team, 2 group.
int chatMode() { return groupMode() ? 2 : secureMode ? 1 : 0; }

void sendChatMode() {
    notifyPhone(secureMode ? "SYS_SEC:1" : "SYS_SEC:0");
    delay(BLE_NOTIFY_GAP_MS);
    notifyPhone("SYS_CHAT:" + String(chatMode()));
}

void setChatMode(int mode) {
    grpMode = mode == 2 && groupOn();
    secureMode = mode == 1;
    sendChatMode();
    requestUIUpdate = true;
    fullRefreshNeeded = false;
}

static void groupReport() {
    if (!groupOn()) { notifyPhone("SYS_GRP:"); return; }
    unsigned char b[48];
    size_t n = 0;
    mbedtls_base64_encode(b, sizeof(b), &n, grpKey, grpKeyLen);
    notifyPhone("SYS_GRP:" + String(grpName) + "|" + String((const char *)b));
}

// True when the line was one.
bool handleGroupCommand(const String &cmd) {
    if (cmd == "CMD_GRP?") { groupReport(); return true; }
    if (cmd.startsWith("CMD_CHAT:")) { setChatMode(cmd.substring(9).toInt()); return true; }
    if (!cmd.startsWith("CMD_GRP:")) return false;

    const String arg = cmd.substring(8);
    if (arg.length() == 0) {
        grpKeyLen = 0;
        grpName[0] = 0;
        prefs.remove("grpn");
        prefs.remove("grpk");
        if (grpMode) setChatMode(1);
        groupReport();
        return true;
    }
    const int bar = arg.lastIndexOf('|');
    uint8_t key[33];
    size_t n = 0;
    const String name = arg.substring(0, bar), b64 = arg.substring(bar + 1);
    if (bar < 1 || name.length() >= sizeof(grpName)
        || mbedtls_base64_decode(key, sizeof(key), &n, (const unsigned char *)b64.c_str(), b64.length()) != 0
        || (n != 16 && n != 32)) {
        notifyPhone("SYS_GRP_ERR:BAD GROUP");
        return true;
    }
    // The default channel's number, or none at all, cannot be told apart from it.
    const uint8_t h = mtChannelHash(name.c_str(), key, n);
    if (h == 0 || h == mtPublicHash()) { notifyPhone("SYS_GRP_ERR:SAME NUMBER AS PUBLIC"); return true; }
    strlcpy(grpName, name.c_str(), sizeof(grpName));
    memcpy(grpKey, key, n);
    grpKeyLen = n;
    prefs.putString("grpn", name);
    prefs.putBytes("grpk", grpKey, n);
    groupReport();
    setChatMode(2);
    mtIntroduceToGroup();
    return true;
}
