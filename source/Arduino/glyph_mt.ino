//file name:glyph_mt.ino
// GLYPH is a Meshtastic node, always: one radio setting, LongFast, in every
// mode. It hears and relays everyone's packets, as their nodes relay GLYPH's.
//
//   PUBLIC  sends to the default channel, which every Meshtastic node reads.
//   SECURE  sends to the team: the same kind of packet, sealed with the team
//           key (AES-256-CCM). Other nodes carry it without reading it.
//
// The mode chooses only where messages go; both kinds are always received,
// and direct messages (Curve25519) too. The wire format is glyph_mt_core.h,
// what a team packet holds is glyph_protocol.ino, both covered by the PC tests.
//
// The position goes out to the team. In public only inside an SOS, or, when the
// user turned that on, blurred to about 5 km.

static const uint32_t MT_BUDGET_MS        = 300000;      // airtime an hour; the EU channel allows 360 s
static const uint32_t MT_NODEINFO_MS      = 3UL * 3600UL * 1000UL;
static const uint32_t MT_NODEINFO_GAP_MS  = 60000;       // between two asked-for introductions
static const uint32_t MT_RETRY_MS         = 7500;        // two airtimes, the relays' window, some slack
static const uint8_t  MT_TRIES            = 3;
static const uint8_t  MT_HOPS             = 3;

static uint32_t mtNum = 0;              // this node: the last four bytes of the chip's MAC
static uint8_t  mtPriv[32], mtPub[32];
static bool     mtHasKey = false;
static const uint8_t MT_HASH = mtChannelHash(MT_CHANNEL_NAME, MT_DEFAULT_KEY, sizeof(MT_DEFAULT_KEY));

static DutyBudget mtDuty;
static MeshSeen   mtSeen;
static uint32_t   mtHeard = 0, mtSent = 0, mtRelayed = 0;
static uint32_t   mtIntroAt = 0;        // when to introduce ourselves next; 0 = not scheduled
static uint32_t   mtIntroLast = 0;
static uint32_t   mtSosId = 0;
static bool       mtSharePos = false;   // pref "mtpos"
static bool       mtNet = false;        // pref "mtnet": gateways may pass our public words on
static uint32_t   mtPosLast = 0;
static int32_t    mtPosLat = 0, mtPosLon = 0;    // the blurred square last sent
static const int      MT_POS_BITS   = 13;
static const uint32_t MT_POS_MIN_MS = 15UL * 60UL * 1000UL;
static float      mtRxSnr = 0, mtRxRssi = 0;     // of the packet being read
bool              mtAttention = false;           // a message worth waking for (standby)

// Nodes heard, the newest MT_NODES of them.
static const int MT_NODES = 24;
static MtNode mtNodes[MT_NODES];

// Packets waiting for their moment: this GLYPH's own and the relays.
static const int MT_QUEUE = 8;
static MtTx mtQueue[MT_QUEUE];

// A direct message from a node whose key is not known yet, kept until its
// NodeInfo arrives.
static uint8_t  mtHeldBuf[MT_MAX_PACKET];
static uint8_t  mtHeldLen = 0;
static uint32_t mtHeldAt = 0;

bool mtActive() {
    return health.radioOk && currentPowerMode != STEALTH_MODE;
}

// The team's key and its channel hash. 0 and LongFast's hash mean other things.
static uint8_t mtTeamKey(uint8_t key[32]) {
    getAESKey(key);
    const uint8_t h = mtChannelHash("", key, 32);
    return (h == 0 || h == MT_HASH) ? h ^ 0x55 : h;
}

static bool mtDue(uint32_t at) { return (int32_t)(millis() - at) >= 0; }

static uint32_t mtNewId() {
    uint32_t id;
    do id = esp_random(); while (id == 0);
    return id;
}

void mtBegin() {
    mtNum = strtoul(chipId().substring(4).c_str(), NULL, 16);
    mtDuty.begin(MT_BUDGET_MS, millis());
    mtSeen.begin();
    mtIntroAt = millis() + 8000;
    mtSharePos = prefs.getBool("mtpos", false);
    mtNet = prefs.getBool("mtnet", false);
}

// Made once and kept: other nodes remember the key and
// refuse one that changes.
static void mtLoadKey() {
    if (mtHasKey) return;
    if (prefs.getBytes("mtkey", mtPriv, 32) != 32) {
        mtRandom(nullptr, mtPriv, 32);
        prefs.putBytes("mtkey", mtPriv, 32);
    }
    mtHasKey = mtX25519(mtPriv, nullptr, mtPub);
}

// ---------------------------------------------------------------- nodes
static MtNode *mtFindNode(uint32_t num) {
    for (auto &n : mtNodes) if (n.num == num) return &n;
    return nullptr;
}

static MtNode &mtNoteNode(uint32_t num, float snr) {
    MtNode *n = mtFindNode(num);
    if (!n) {
        n = &mtNodes[0];
        for (auto &c : mtNodes) {
            if (c.num == 0) { n = &c; break; }
            if ((int32_t)(c.heardAt - n->heardAt) < 0) n = &c;
        }
        *n = MtNode();
        n->num = num;
    }
    n->heardAt = millis();
    n->snr = snr;
    return *n;
}

// The name as it goes into "name: text" lines: without the marks the app and
// the watch split those lines by.
static String mtName(uint32_t num) {
    const MtNode *n = mtFindNode(num);
    if (!n || !n->user.longName[0]) {
        char id[12];
        snprintf(id, sizeof(id), "!%08lx", (unsigned long)num);
        return String(id);
    }
    String s = n->user.longName;
    for (unsigned i = 0; i < s.length(); i++) {
        const char c = s[i];
        if (c == ':' || c == '|' || c == '[' || c == ']' || (uint8_t)c < 0x20) s.setCharAt(i, ' ');
    }
    s.trim();
    return s;
}

static bool mtHasKeyOf(uint32_t num) {
    const MtNode *n = mtFindNode(num);
    return n && n->user.hasKey;
}

// The key shared with a node. The first time costs a good part of a second,
// so it is asked for only when there is a direct message to read or send.
static const uint8_t *mtSharedWith(uint32_t num) {
    MtNode *n = mtFindNode(num);
    if (!n || !n->user.hasKey) return nullptr;
    mtLoadKey();
    if (!mtHasKey) return nullptr;
    if (!n->hasShared) n->hasShared = mtSharedKey(mtPriv, n->user.key, n->shared);
    return n->hasShared ? n->shared : nullptr;
}

// ---------------------------------------------------------------- sending
static MtTx *mtFreeSlot(bool own) {
    for (auto &t : mtQueue) if (!t.used) return &t;
    // Full: an own packet takes a relay's place, never the other way round.
    if (own) for (auto &t : mtQueue) if (t.relay) return &t;
    return nullptr;
}

uint8_t mtPublicHash() { return MT_HASH; }

// Header and body into pkt; returns the length, 0 when it does not fit.
// ccmKey seals it (a direct message, or the team's); without one it is
// encrypted for the private group when that is the channel, else for the
// default one.
static size_t mtSeal(uint8_t *pkt, uint32_t to, uint32_t id, const uint8_t *data, size_t len,
                     const uint8_t *ccmKey, uint8_t channel, bool wantAck, uint8_t hops) {
    const size_t total = MT_HEADER_LEN + len + (ccmKey ? MT_PKC_OVERHEAD : 0);
    if (len == 0 || total > MT_MAX_PACKET) return 0;
    MtHeader h;
    h.to = to; h.from = mtNum; h.id = id;
    h.hopLimit = h.hopStart = hops;
    h.wantAck = wantAck;
    h.channel = channel;
    h.relay = mtNum & 0xFF;
    mtWriteHeader(pkt, h);
    uint8_t *body = pkt + MT_HEADER_LEN;
    if (ccmKey) {
        if (!mtSealDirect(ccmKey, mtNum, id, esp_random(), data, len, body)) return 0;
    } else {
        memcpy(body, data, len);
        const bool group = groupOn() && channel == groupHash();
        if (!mtCrypt(group ? grpKey : MT_DEFAULT_KEY, group ? grpKeyLen : sizeof(MT_DEFAULT_KEY), mtNum, id, body, len)) return 0;
    }
    // Heard back from a relay, it is known as ours.
    mtSeen.remember((uint16_t)mtNum, id, millis());
    return total;
}

static MtTx *mtQueueOwn(uint32_t to, const uint8_t *data, size_t len, const uint8_t *ccmKey,
                        uint8_t channel, bool wantAck, uint8_t hops) {
    MtTx *t = mtFreeSlot(true);
    if (!t) return nullptr;
    *t = MtTx();
    const uint32_t id = mtNewId();
    const size_t n = mtSeal(t->buf, to, id, data, len, ccmKey, channel, wantAck, hops);
    if (n == 0) return nullptr;
    t->used = true;
    t->len = (uint8_t)n;
    t->to = to; t->from = mtNum; t->id = id;
    t->tries = 1;
    t->dueAt = millis() + (esp_random() % 8) * 28;
    return t;
}

// To the team. Null when it could not be sealed or queued.
MtTx *mtQueueTeam(uint8_t type, const String &body, bool withPosition, uint8_t hops) {
    uint8_t key[32], plain[MT_MAX_PACKET];
    const uint8_t channel = mtTeamKey(key);
    double lat = 0, lon = 0;
    if (withPosition) getGpsPosition(lat, lon);
    const uint32_t counter = nextTxCounter();
    const size_t n = buildTeamPlain(plain, MT_MAX_PACKET - MT_HEADER_LEN - MT_PKC_OVERHEAD,
                                    type, counter, body, lat, lon);
    MtTx *t = mtQueueOwn(MT_BROADCAST, plain, n, key, channel, false, hops);
    if (t) { t->team = true; t->counter = counter; }
    return t;
}

static void mtIntroduce(uint32_t to, bool wantResponse, bool toGroup = false) {
    if (myName.length() == 0) return;       // not set up yet
    mtLoadKey();
    char shortName[5];
    mtCopyText(shortName, sizeof(shortName), (const uint8_t *)myName.c_str(), myName.length());
    uint8_t user[100], data[120];
    const size_t n = mtBuildUser(user, sizeof(user), mtNum, myName.c_str(), shortName,
                                 mtHasKey ? mtPub : nullptr);
    const size_t d = mtBuildData(data, sizeof(data), MT_PORT_NODEINFO, user, n, wantResponse, 0, mtNet);
    if (mtQueueOwn(to, data, d, nullptr, toGroup ? groupHash() : MT_HASH, false, MT_HOPS)) mtIntroLast = millis();
}

// The group hears our name on its own channel, and answers with theirs.
void mtIntroduceToGroup() { if (groupOn()) mtIntroduce(MT_BROADCAST, true, true); }

static void mtSendRouting(uint32_t to, uint32_t requestId, uint32_t error, uint8_t hops) {
    uint8_t r[8], data[24];
    const size_t n = mtBuildRouting(r, sizeof(r), error);
    const size_t d = mtBuildData(data, sizeof(data), MT_PORT_ROUTING, r, n, false, requestId);
    mtQueueOwn(to, data, d, nullptr, MT_HASH, false, hops);
}

static uint32_t mtUnixTime() {
    const time_t t = time(nullptr);
    return t > 1700000000 ? (uint32_t)t : 0;        // not set yet
}

static bool mtOwnPosition(int32_t &lat, int32_t &lon) {
    if (!liveGnssFix()) return false;
    double la, lo;
    getGpsPosition(la, lo);
    lat = (int32_t)lround(la * 1e7);
    lon = (int32_t)lround(lo * 1e7);
    return lat != 0 || lon != 0;
}

static void mtSendPosition(uint32_t to, uint32_t requestId) {
    int32_t lat, lon;
    if (!mtSharePos || !mtOwnPosition(lat, lon)) return;
    uint8_t p[32], data[48];
    const size_t n = mtBuildPosition(p, sizeof(p), lat, lon, mtUnixTime(), MT_POS_BITS);
    const size_t d = mtBuildData(data, sizeof(data), MT_PORT_POSITION, p, n, false, requestId);
    if (mtQueueOwn(to, data, d, nullptr, MT_HASH, false, MT_HOPS)) {
        mtPosLast = millis() | 1;
        mtPosLat = mtBlur(lat, MT_POS_BITS);
        mtPosLon = mtBlur(lon, MT_POS_BITS);
    }
}

// On the move: when the square changed, every 15 minutes at most. Otherwise
// with the introduction, every three hours.
static void mtServicePosition() {
    int32_t lat, lon;
    if (!mtSharePos || !mtOwnPosition(lat, lon)) return;
    const uint32_t since = millis() - mtPosLast;
    const bool moved = mtBlur(lat, MT_POS_BITS) != mtPosLat || mtBlur(lon, MT_POS_BITS) != mtPosLon;
    if (mtPosLast == 0 || since > MT_NODEINFO_MS || (moved && since > MT_POS_MIN_MS)) mtSendPosition(MT_BROADCAST, 0);
}

// CMD_MTPOS:1 / :0
void mtSetShare(bool on) {
    mtSharePos = on;
    prefs.putBool("mtpos", on);
    mtPosLast = 0;
    mtSendShareState();
}
// CMD_MTNET:1 / :0 - a Meshtastic node with internet (a gateway) may carry
// our public messages, and a public SOS, to people out of radio range.
void mtSetNet(bool on) {
    mtNet = on;
    prefs.putBool("mtnet", on);
    mtSendShareState();
}

void mtSendShareState() {
    notifyPhone(mtSharePos ? "SYS_MTPOS:1" : "SYS_MTPOS:0");
    delay(BLE_NOTIFY_GAP_MS);
    notifyPhone(mtNet ? "SYS_MTNET:1" : "SYS_MTNET:0");
}

static void mtSendTelemetry(uint32_t to, uint32_t requestId) {
    uint8_t p[48], data[64];
    const size_t n = mtBuildTelemetry(p, sizeof(p), mtUnixTime(), (uint32_t)batteryShownPercent(), batVoltage,
                                      mtDuty.usedInWindow() / 36000.0f, millis() / 1000UL);
    const size_t d = mtBuildData(data, sizeof(data), MT_PORT_TELEMETRY, p, n, false, requestId);
    mtQueueOwn(to, data, d, nullptr, MT_HASH, false, MT_HOPS);
}

static uint32_t mtExactAddress(const String &id) {
    if (id.length() != 9 || id[0] != '!') return 0;
    for (const auto &node : mtNodes) {
        if (!node.num || node.num == MT_BROADCAST) continue;
        char addr[12];
        snprintf(addr, sizeof(addr), "!%08lx", (unsigned long)node.num);
        if (id.equalsIgnoreCase(addr)) return node.num;
    }
    return 0;
}

// A phone message must never become keyboard input, a setup value or a
// broadcast after a mode change. Older devices reject unknown CMD_ lines.
bool mtPhoneText(const String &input) {
    String cmd = input, ref;
    if (input.startsWith("CMD_TX:")) {
        const int stop = input.indexOf('|', 7);
        if (stop < 9 || stop > 27) return true;
        ref = input.substring(7, stop);
        for (size_t i = 0; i < ref.length(); ++i) if (!isalnum((unsigned char)ref[i])) return true;
        cmd = "CMD_TEXT:" + input.substring(stop + 1);
    }
    const bool keyRequest = cmd.startsWith("CMD_KEY:");
    if (!keyRequest && !cmd.startsWith("CMD_TEXT:")) return false;
    if (currentPowerMode == STEALTH_MODE || !health.radioOk || inSetupPage()) {
        if (ref.length()) notifyPhone("SYS_TXSTATUS:" + ref + "|failed");
        notifyPhone("[SYS] Transmit failed: radio unavailable or device in setup");
        return true;
    }
    if (keyRequest) {
        const uint32_t to = mtExactAddress(cmd.substring(8));
        if (to && millis() - mtIntroLast > MT_NODEINFO_GAP_MS) mtIntroduce(to, true);
        else notifyPhone("[SYS] Node unavailable or key request too soon");
        return true;
    }
    const int bar = cmd.indexOf('|', 9);
    const String target = bar > 9 ? cmd.substring(9, bar) : String("");
    String body = cmd.substring(bar + 1);
    body.trim();
    const bool dm = mtExactAddress(target) != 0;
    if (!body.length() || body.length() > MT_MAX_TEXT || (!dm &&
        (target != String(chatMode()) || body.startsWith("/dm ")))) {
        if (ref.length()) notifyPhone("SYS_TXSTATUS:" + ref + "|failed");
        notifyPhone("[SYS] Transmit failed: check destination and message");
        sendChatMode();
        return true;
    }
    if (!mtSendText(dm ? "/dm " + target + " " + body : body, ref) && ref.length())
        notifyPhone("SYS_TXSTATUS:" + ref + "|failed");
    return true;
}

// "/dm Ana see you there": the node whose name the text starts with, the
// longest match first. text is left with the message alone.
static uint32_t mtTakeRecipient(String &text) {
    String low = text;
    low.toLowerCase();
    // An explicit ID is never a display name, even if a node chose it as one.
    if (low.length() > 9 && low[0] == '!' && low[9] == ' ') {
        const uint32_t num = mtExactAddress(low.substring(0, 9));
        if (num) { text = text.substring(10); text.trim(); }
        return num;
    }
    uint32_t best = 0;
    unsigned bestLen = 0;
    for (const auto &n : mtNodes) {
        if (n.num == 0) continue;
        char id[12];
        snprintf(id, sizeof(id), "!%08lx", (unsigned long)n.num);
        String names[3] = { mtName(n.num), n.user.shortName, id };
        for (String &name : names) {
            name.toLowerCase();
            const unsigned l = name.length();
            if (l > bestLen && low.length() > l && low[l] == ' ' && low.startsWith(name)) {
                best = n.num;
                bestLen = l;
            }
        }
    }
    if (best) { text = text.substring(bestLen + 1); text.trim(); }
    return best;
}

// A message of the user's, to the team (SECURE), to everyone (PUBLIC), or,
// "/dm Ana see you there", to one node. What became of it follows:
// "[TX]: ..." when it leaves the antenna, SYS_ACK when a teammate or the
// recipient got it, or, in public, when another node passed it on.
bool mtSendText(String text, String ref) {
    text.trim();
    uint32_t to = MT_BROADCAST;
    const uint8_t *shared = nullptr;
    const String typed = text;
    if (text.startsWith("/dm ")) {
        text = text.substring(4);
        text.trim();
        to = mtTakeRecipient(text);
        if (to == 0) { notifyPhone("[SYS] Transmit failed: no such Meshtastic node heard yet"); return false; }
        shared = mtSharedWith(to);
        if (!shared) {
            mtIntroduce(to, true);          // its answer brings its key
            notifyPhone("[SYS] Transmit failed: " + mtName(to) + " has not sent its key yet, try again in a minute");
            return false;
        }
    }
    text = fitMessage(text);
    if (text.length() == 0) return false;

    mtDuty.tick(millis());
    if (!mtDuty.canSend(mtAirtimeMs(MT_HEADER_LEN + 40 + text.length()))) {
        notifyPhone("[SYS] Transmit failed: airtime budget spent, wait a few minutes");
        return false;
    }

    MtTx *t;
    const bool toGroup = groupMode() && !shared;
    if (secureMode && !shared && !toGroup) {
        t = mtQueueTeam(MSG_TEXT, myName + ": " + text, true, MT_HOPS);
    } else {
        uint8_t data[MT_MAX_TEXT + 12];
        const size_t d = mtBuildData(data, sizeof(data), MT_PORT_TEXT, text.c_str(), text.length(),
                                     false, 0, mtNet && !shared && !toGroup);
        t = mtQueueOwn(to, data, d, shared, shared ? 0 : toGroup ? groupHash() : MT_HASH, true, MT_HOPS);
    }
    if (!t) { notifyPhone("[SYS] Transmit failed: the radio is busy, try again"); return false; }
    t->phoneRef = ref;
    t->text = true;
    t->direct = shared != nullptr;
    t->tries = MT_TRIES;
    // The phone recognises its message by the text it typed.
    t->echo = myName + ": " + fitMessage(typed);
    pushLoraHistory(">> [" + formatLocalTime() + "] " + mtScreenText(t->echo));
    return true;
}

// True while the channel is taken: a packet is coming in, or another node is
// heard sending (one channel activity check, about 30 ms).
static bool mtChannelBusy() {
    static uint32_t since = 0;
    if (digitalRead(RADIO_DIO1) == HIGH) return true;      // received, not read yet
    const uint32_t f = radio.getIrqFlags();
    if (f & (RADIOLIB_SX126X_IRQ_HEADER_VALID | RADIOLIB_SX126X_IRQ_PREAMBLE_DETECTED)) {
        if (since == 0) since = millis() | 1;
        // The longest packet lasts 2.2 s. A preamble with nothing after it
        // was noise.
        const uint32_t limit = (f & RADIOLIB_SX126X_IRQ_HEADER_VALID) ? 2400 : 300;
        if (millis() - since > limit) { since = 0; radioListen(); }
        return true;
    }
    since = 0;
    if (radio.scanChannel() == RADIOLIB_LORA_DETECTED) { radioListen(); return true; }
    return false;                                          // in standby, ready to send
}

static int mtTransmit(uint8_t *buf, size_t len) {
    radio.standby();
    const int st = radio.transmit(buf, len);
    if (st == RADIOLIB_ERR_NONE) {
        mtDuty.tick(millis());
        mtDuty.add(mtAirtimeMs(len));
    }
    return st;
}

static MtTx *findPacket=nullptr;
static uint32_t findId=0;
static unsigned long findQueued=0;
static int findSent=0;
static bool isFindPacket(const MtTx &t) {
    return &t==findPacket && t.id==findId && !t.relay && t.from==mtNum;
}
void rescueCancelPacket(){
    if(findPacket && isFindPacket(*findPacket)) findPacket->used=false;
    findPacket=nullptr;
}
bool rescueQueue(const String &body){
    if(!mtActive() || sosArmed() || body.length()>MT_MAX_TEXT) return false;
    mtDuty.tick(millis());
    uint8_t data[MT_MAX_TEXT+12];
    size_t n=mtBuildData(data,sizeof(data),MT_PORT_TEXT,body.c_str(),body.length(),false,0,false);
    if(!n || !mtDuty.canSend(mtAirtimeMs(MT_HEADER_LEN+n))) return false;
    findPacket=mtQueueOwn(MT_BROADCAST,data,n,nullptr,MT_HASH,false,MT_HOPS);
    if(!findPacket) return false;
    findId=findPacket->id;
    findQueued=millis();
    return true;
}

static void mtSendSlot(MtTx &t) {
    const bool beacon=isFindPacket(t);
    if(beacon && (!rescueBeacon || sosArmed() || millis()-findQueued>=15000UL ||
        !mtDuty.canSend(mtAirtimeMs(t.len)))) {
        rescueCancelPacket();
        radioListen();
        return;
    }
    const int st = mtTransmit(t.buf, t.len);
    if(beacon){
        findPacket=nullptr;
        if(st==RADIOLIB_ERR_NONE) findSent++;
        if(currentState==PAGE_RESCUE) requestUIUpdate=true;
    }
    radioListen();
    if (st == RADIOLIB_ERR_NONE) {
        if (t.relay) mtRelayed++; else mtSent++;
        if (t.text && !t.onAir) notifyPhone(t.phoneRef.length() ?
            "SYS_TXSTATUS:" + t.phoneRef + "|sent" : "[TX]: " + t.echo);
        t.onAir = true;
    } else if (t.text && !t.onAir && t.tries <= 1) {
        if (t.phoneRef.length()) notifyPhone("SYS_TXSTATUS:" + t.phoneRef + "|failed");
        notifyPhone("[SYS] Transmit failed (" + String(st) + ")");
        pushLoraHistory("!! [" + formatLocalTime() + "] NOT SENT: " + mtScreenText(t.echo));
        requestUIUpdate = true;
    }
    if (t.tries > 0) t.tries--;
    // A message that left stays a little longer, for the answer to its last copy.
    if (t.tries == 0 && !(t.text && t.onAir)) { t.used = false; t.echo = ""; }
    else t.dueAt = millis() + MT_RETRY_MS + esp_random() % 1500;
}

// From loop() and standby: at most one packet a pass.
void serviceMt() {
    if (!mtActive() || sosActive()) return;
    mtDuty.tick(millis());

    if (mtIntroAt && mtDue(mtIntroAt)) {
        mtIntroAt = millis() + MT_NODEINFO_MS;
        mtIntroduce(MT_BROADCAST, false);
    }
    mtServicePosition();
    if (mtHeldLen && millis() - mtHeldAt > 120000UL) mtHeldLen = 0;

    MtTx *next = nullptr;
    for (auto &t : mtQueue) {
        if (!t.used || !mtDue(t.dueAt)) continue;
        if (!next || (next->relay && !t.relay)) next = &t;
    }
    if (!next) return;
    if (next->tries == 0) {
        if (next->direct) notifyPhone("[SYS] " + mtName(next->to) + " has not confirmed your message");
        next->used = false;
        next->echo = "";
        return;
    }
    if (next->relay && !mtDuty.canRelay(mtAirtimeMs(next->len))) { next->used = false; return; }
    if (mtChannelBusy()) { next->dueAt = millis() + (1 + esp_random() % 8) * 28; return; }
    mtSendSlot(*next);
}

// ---------------------------------------------------------------- SOS
// One packet of an SOS round, sent at once: to the team, or to everyone with
// a Meshtastic node. The same packet id through the round, so the mesh
// carries each of the two once and hears the repeats as repeats.
static uint32_t mtSosGroupId = 0, mtSosTeamId = 0, mtSosCounter = 0;

// target: 1 the team, 2 the private group, 0 everyone.
int mtSendSos(const String &text, int target, bool newRound) {
    if (newRound || mtSosId == 0) {
        mtSosId = mtNewId();
        mtSosTeamId = mtNewId();
        mtSosGroupId = mtNewId();
        mtSosCounter = nextTxCounter();
    }
    uint8_t data[160], pkt[MT_MAX_PACKET];
    size_t n;
    if (target == 1) {
        uint8_t key[32];
        const uint8_t channel = mtTeamKey(key);
        double lat = 0, lon = 0;
        if (liveGnssFix()) getGpsPosition(lat, lon);
        n = buildTeamPlain(data, sizeof(data), MSG_SOS, mtSosCounter, text, lat, lon);
        n = mtSeal(pkt, MT_BROADCAST, mtSosTeamId, data, n, key, channel, false, MESH_HOPS_SOS);
    } else {
        n = mtBuildData(data, sizeof(data), MT_PORT_TEXT, text.c_str(), mtUtf8Cut(text.c_str(), text.length(), 120),
                        false, 0, mtNet && target == 0);
        n = mtSeal(pkt, MT_BROADCAST, target == 2 ? mtSosGroupId : mtSosId, data, n, nullptr,
                   target == 2 ? groupHash() : MT_HASH, true, MESH_HOPS_SOS);
    }
    if (n == 0) return -1;
    const int st = mtTransmit(pkt, n);
    radioListen();                          // the answers come between the packets
    return st;
}

// ---------------------------------------------------------------- receiving
String mtScreenText(const String &s) {
    char out[MT_MAX_PACKET + 48];
    mtFoldText(s.c_str(), out, sizeof(out));
    return String(out);
}

// Chat lines that came while no phone was linked (GLYPH drops the link in
// standby). The app gets them when it asks for the state.
static String mtMissed[6];
static int    mtMissedCount = 0;

static void mtToPhone(const String &line) {
    if (deviceConnected) { notifyPhone(line); delay(BLE_NOTIFY_GAP_MS); return; }
    watchHears(line);
    const int cap = sizeof(mtMissed) / sizeof(mtMissed[0]);
    if (mtMissedCount == cap) {
        for (int i = 1; i < cap; i++) mtMissed[i - 1] = mtMissed[i];
        mtMissedCount--;
    }
    mtMissed[mtMissedCount++] = line;
}

void mtSendMissed() {
    for (int i = 0; i < mtMissedCount; i++) {
        notifyPhone(mtMissed[i]);
        delay(BLE_NOTIFY_GAP_MS);
        mtMissed[i] = "";
    }
    mtMissedCount = 0;
}

// Something a person wrote: on the screen, the card, the phone, the watch.
// body is "name: text" (an SOS: "name SOS! ...").
void showIncoming(const String &body, bool sos, bool fromTeam) {
    const String head = "[" + formatLocalTime() + "] " + (sos ? "SOS " : "");
    // A notification holds 244 bytes: a long message reaches the phone as
    // two, each under the sender's name.
    const int colon = body.indexOf(": ");
    const String who = (!sos && colon > 0) ? body.substring(0, colon + 2) : String("");
    const String text = body.substring(who.length());
    const size_t room = 240 - head.length() - who.length();
    for (size_t at = 0; at < text.length(); ) {
        const size_t n = mtUtf8Cut(text.c_str() + at, text.length() - at, room);
        if (n == 0) break;
        mtToPhone(head + who + text.substring(at, at + n));
        at += n;
    }
    pushLoraHistory(mtScreenText(head + body));
    if (currentState != PAGE_LORA && unreadMsgs < 99) unreadMsgs++;
    logLoraMessage(head + body, fromTeam);
    watchHeard(sos, mtScreenText(body));
    requestUIUpdate = true;
    fullRefreshNeeded = false;
}

static void mtShowText(uint32_t from, const uint8_t *p, size_t len, bool direct, bool group) {
    String text;
    text.reserve(len);
    for (size_t i = 0; i < len; i++) text += (p[i] < 0x20 || p[i] == 0x7F) ? ' ' : (char)p[i];
    text.trim();
    if (text.length() == 0) return;
    if (direct || group) mtAttention = true;
    // Marked, so that nobody can pass for a teammate by taking their name.
    char addr[12];
    snprintf(addr, sizeof(addr), "!%08lx", (unsigned long)from);
    String sender = mtName(from);
    sender.replace(":", "_");
    if (sender != addr) sender += " " + String(addr);
    showIncoming(sender + (direct ? " (DM): " : group ? " (group): " : " (public): ") + text, false, false);
}

// One of our packets, sent on by another node: it is out in the mesh.
static void mtHeardBack(const MtHeader &h) {
    for (auto &t : mtQueue) {
        if (!t.used || t.relay || t.id != h.id) continue;
        if (t.direct || t.team) { t.tries = 0; return; }   // on its way; who got it will answer
        if (t.text) {
            if (t.phoneRef.length()) notifyPhone("SYS_TXSTATUS:" + t.phoneRef + "|relayed");
            String by = "a Meshtastic node";
            for (const auto &n : mtNodes) if (n.num && (n.num & 0xFF) == h.relay) by = mtName(n.num);
            char ctr[10];
            snprintf(ctr, sizeof(ctr), "%08lX", (unsigned long)h.id);
            notifyPhone("SYS_ACK:" + by + "|" + by + ": " + ctr + ">" + myName);
        }
        t.used = false;
        t.echo = "";
        return;
    }
}

// A teammate's ack: its message needs no more copies.
void mtTeamAcked(uint32_t counter) {
    for (auto &t : mtQueue) {
        if (t.used && t.team && t.text && t.counter == counter) {
            if(t.onAir) tripAck(counter,true);
            if (t.phoneRef.length()) notifyPhone("SYS_TXSTATUS:" + t.phoneRef + "|heard");
            t.used = false;
            t.echo = "";
        }
    }
}

static void mtOnRouting(const MtHeader &h, const MtData &d) {
    for (auto &t : mtQueue) {
        if (!t.used || t.relay || t.id != d.requestId || t.to != h.from) continue;
        const uint32_t err = mtParseRoutingError(d.payload, d.len);
        const String who = mtName(h.from);
        if (t.text && t.phoneRef.length())
            notifyPhone("SYS_TXSTATUS:" + t.phoneRef + (err == MT_ERR_NONE ? "|heard" : "|rejected"));
        if (t.text && err == MT_ERR_NONE) {
            if(t.onAir) tripAck(t.id,false);
            char ctr[10];
            snprintf(ctr, sizeof(ctr), "%08lX", (unsigned long)t.id);
            notifyPhone("SYS_ACK:" + who + "|" + who + ": " + ctr + ">" + myName);
        } else if (t.text) {
            notifyPhone("[SYS] Transmit failed: " + who + " could not read it (" + String((unsigned long)err) + ")");
            mtIntroduce(h.from, true);      // perhaps it does not know our key
        }
        t.used = false;
        t.echo = "";
        return;
    }
}

static bool mtIsOurs(const MtHeader &h) { return h.to == mtNum; }

// How far an answer has to travel: as far as the question did, and a bit.
uint8_t mtReplyHops(const MtHeader &h) {
    if (h.hopStart < h.hopLimit || h.hopStart == 0) return MT_HOPS;
    const int used = h.hopStart - h.hopLimit;
    return used == 0 ? 0 : (used + 2 > 7 ? 7 : used + 2);
}

// "SYS_NODE:!id|name|short|snr|seconds ago|has key|hops|lat|lon"; the last
// two are empty until the node has said where it is.
static void mtTellNode(const MtNode &n) {
    char pos[32] = "|";
    if (n.hasPos) snprintf(pos, sizeof(pos), "%.5f|%.5f", n.lat / 1e7, n.lon / 1e7);
    char b[170];
    const String name = mtName(n.num);
    String sn = n.user.shortName;
    sn.replace("|", " ");
    snprintf(b, sizeof(b), "SYS_NODE:!%08lx|%s|%s|%.1f|%lu|%d|%u|%s", (unsigned long)n.num, name.c_str(), sn.c_str(),
             n.snr, (unsigned long)((millis() - n.heardAt) / 1000UL), n.user.hasKey ? 1 : 0, n.hops, pos);
    notifyPhone(b);
    delay(BLE_NOTIFY_GAP_MS);
}

// Reads a packet for us or for the channel. False when it cannot be read.
static bool mtDeliver(const uint8_t *pkt, size_t len, const MtHeader &h) {
    uint8_t plain[MT_MAX_PACKET];
    const uint8_t *body = pkt + MT_HEADER_LEN;
    size_t n = len - MT_HEADER_LEN;
    if (n == 0) return false;

    if (h.to == MT_BROADCAST) {
        uint8_t key[32];
        if (h.channel == mtTeamKey(key) && mtOpenDirect(key, h.from, h.id, body, n, plain)) {
            teamReceived(parseTeamPlain(plain, n - MT_PKC_OVERHEAD), h, mtRxSnr, mtRxRssi);
            return true;
        }
    }

    const bool direct = h.channel == 0 && mtIsOurs(h);
    bool group = false;
    if (direct) {
        const uint8_t *shared = mtSharedWith(h.from);
        if (!shared || !mtOpenDirect(shared, h.from, h.id, body, n, plain)) return false;
        n -= MT_PKC_OVERHEAD;
    } else if (h.channel == MT_HASH) {
        memcpy(plain, body, n);
        if (!mtCrypt(MT_DEFAULT_KEY, sizeof(MT_DEFAULT_KEY), h.from, h.id, plain, n)) return false;
    } else if (groupOn() && h.channel == groupHash()) {
        memcpy(plain, body, n);
        if (!mtCrypt(grpKey, grpKeyLen, h.from, h.id, plain, n)) return false;
        group = true;
    } else {
        return false;                       // someone's private channel
    }

    MtData d;
    if (!mtParseData(plain, n, d)) return false;
    const bool forUs = mtIsOurs(h);
    if (!forUs && h.to != MT_BROADCAST) return true;    // between two others

    MtNode *node = mtFindNode(h.from);
    if (d.port == MT_PORT_NODEINFO) {
        MtUser u;
        if (node && mtParseUser(d.payload, d.len, u)) {
            // The first key heard stays: a later, different one may be
            // someone posing as that node.
            if (node->user.hasKey) { memcpy(u.key, node->user.key, 32); u.hasKey = true; }
            node->user = u;
        }
        if (d.wantResponse && forUs && millis() - mtIntroLast > MT_NODEINFO_GAP_MS) mtIntroduce(h.from, false);
        if (node) mtTellNode(*node);
    } else if (d.port == MT_PORT_POSITION) {
        MtPosition p;
        if (node && mtParsePosition(d.payload, d.len, p)) {
            node->hasPos = true;
            node->lat = p.lat;
            node->lon = p.lon;
            mtTellNode(*node);
        }
        if (d.wantResponse && forUs) mtSendPosition(h.from, h.id);
    } else if (d.port == MT_PORT_TELEMETRY) {
        if (d.wantResponse && forUs) mtSendTelemetry(h.from, h.id);
    } else if (d.port == MT_PORT_TRACEROUTE) {
        if (forUs && d.wantResponse && d.requestId == 0) {
            const size_t grown = mtTraceAdd(plain, n, sizeof(plain), d, false, 0, mtRxSnr);
            if (grown && mtParseData(plain, grown, d)) {
                uint8_t data[160];
                const size_t k = mtBuildData(data, sizeof(data), MT_PORT_TRACEROUTE, d.payload, d.len, false, h.id);
                mtQueueOwn(h.from, data, k, nullptr, MT_HASH, false, mtReplyHops(h));
            }
        }
    } else if (d.port == MT_PORT_TEXT) {
        mtShowText(h.from, d.payload, d.len, direct, group);
        // Someone without a name yet: ask once who it is.
        if (node && !node->user.longName[0] && !node->asked && millis() - mtIntroLast > 5000) {
            node->asked = true;
            mtIntroduce(h.from, true);
        }
    } else if (d.port == MT_PORT_ROUTING && forUs && d.requestId) {
        mtOnRouting(h, d);
    }
    return true;
}

static void mtRelay(const uint8_t *pkt, size_t len, const MtHeader &h, float snr) {
    if (h.hopLimit == 0 || h.id == 0) return;
    if (h.nextHop != 0 && h.nextHop != (mtNum & 0xFF)) return;     // another node was asked to
    MtTx *t = mtFreeSlot(false);
    if (!t) return;
    *t = MtTx();
    memcpy(t->buf, pkt, len);
    MtHeader out = h;
    out.hopLimit--;
    out.nextHop = 0;
    out.relay = mtNum & 0xFF;
    mtWriteHeader(t->buf, out);
    // A traceroute passing through: GLYPH signs it, or it would be missing
    // from the route the sender is shown.
    uint8_t *body = t->buf + MT_HEADER_LEN;
    size_t n = len - MT_HEADER_LEN;
    if (h.channel == MT_HASH && h.to != MT_BROADCAST && n > 0) {
        uint8_t plain[MT_MAX_PACKET];
        MtData d;
        memcpy(plain, body, n);
        if (mtCrypt(MT_DEFAULT_KEY, sizeof(MT_DEFAULT_KEY), h.from, h.id, plain, n)
            && mtParseData(plain, n, d) && d.port == MT_PORT_TRACEROUTE) {
            const size_t grown = mtTraceAdd(plain, n, MT_MAX_PACKET - MT_HEADER_LEN, d, d.requestId != 0, mtNum, snr);
            if (grown && mtCrypt(MT_DEFAULT_KEY, sizeof(MT_DEFAULT_KEY), h.from, h.id, plain, grown)) {
                memcpy(body, plain, grown);
                len = MT_HEADER_LEN + grown;
            }
        }
    }
    t->used = t->relay = true;
    t->len = (uint8_t)len;
    t->to = h.to; t->from = h.from; t->id = h.id;
    t->tries = 1;
    t->dueAt = millis() + mtRelayDelayMs(snr, esp_random());
}

static void mtReadPacket();

// Anything to do now: a packet came in, or one is due to go out.
bool mtWork() {
    if (!mtActive()) return false;
    if (digitalRead(RADIO_DIO1) == HIGH || (mtIntroAt && mtDue(mtIntroAt))) return true;
    for (const auto &t : mtQueue) if (t.used && mtDue(t.dueAt)) return true;
    return false;
}

// From loop() and standby: reads a packet if one came, and listens again.
void mtPoll() {
    if (!loraListening || !mtActive() || digitalRead(RADIO_DIO1) == LOW) return;
    mtReadPacket();
    radioListen();
}

static void mtReadPacket() {
    uint8_t pkt[MT_MAX_PACKET];
    const size_t len = radio.getPacketLength();
    if (len == 0 || len > sizeof(pkt)) return;
    if (radio.readData(pkt, len) != RADIOLIB_ERR_NONE) return;
    const float snr = radio.getSNR();
    mtRxSnr = snr;
    mtRxRssi = radio.getRSSI();

    MtHeader h;
    if (!mtReadHeader(pkt, len, h)) return;
    mtHeard++;
    if (h.from == mtNum) { mtHeardBack(h); return; }

    const uint16_t key = (uint16_t)(h.from ^ (h.from >> 16));
    if (mtSeen.seen(key, h.id)) {
        // Someone relayed it first: ours is not needed.
        for (auto &t : mtQueue) if (t.used && t.relay && t.id == h.id && t.from == h.from) t.used = false;
        // The sender did not hear our answer and tries again.
        if (mtIsOurs(h) && h.wantAck && h.hopLimit == h.hopStart
            && (h.channel == MT_HASH || (h.channel == 0 && mtHasKeyOf(h.from)))) {
            mtSendRouting(h.from, h.id, MT_ERR_NONE, mtReplyHops(h));
        }
        return;
    }
    mtSeen.remember(key, h.id, millis());
    MtNode &from = mtNoteNode(h.from, snr);
    const bool knewKey = from.user.hasKey;
    from.hops = h.hopStart >= h.hopLimit ? h.hopStart - h.hopLimit : 0;

    const bool read = mtDeliver(pkt, len, h);

    if (mtIsOurs(h)) {
        if (read) {
            if (h.wantAck) mtSendRouting(h.from, h.id, MT_ERR_NONE, mtReplyHops(h));
        } else if (h.channel == 0 && !knewKey) {
            memcpy(mtHeldBuf, pkt, len);
            mtHeldLen = (uint8_t)len;
            mtHeldAt = millis();
            mtIntroduce(h.from, true);
        } else if (h.wantAck) {
            mtSendRouting(h.from, h.id, MT_ERR_NO_CHANNEL, mtReplyHops(h));
        }
    } else {
        mtRelay(pkt, len, h, snr);
    }

    // The key a held message was waiting for may just have come.
    if (mtHeldLen) {
        MtHeader held;
        if (mtReadHeader(mtHeldBuf, mtHeldLen, held) && held.from == h.from && mtHasKeyOf(h.from)) {
            const size_t n = mtHeldLen;
            mtHeldLen = 0;
            const bool ok = mtDeliver(mtHeldBuf, n, held);
            mtSendRouting(held.from, held.id, ok ? MT_ERR_NONE : MT_ERR_NO_CHANNEL, mtReplyHops(held));
        }
    }
}

// ---------------------------------------------------------------- state
// "LongFast !4a26e210, heard 12, sent 3, relayed 2, 4 nodes, 1% of the airtime"
String mtStatusLine() {
    int nodes = 0;
    for (const auto &n : mtNodes) if (n.num) nodes++;
    mtDuty.tick(millis());
    char b[140];
    snprintf(b, sizeof(b), "%s !%08lx, heard %lu, sent %lu, relayed %lu, %d nodes, %d%% of the airtime",
             MT_CHANNEL_NAME, (unsigned long)mtNum,
             (unsigned long)mtHeard, (unsigned long)mtSent, (unsigned long)mtRelayed, nodes, mtDuty.percentUsed());
    return String(b);
}

int mtDutyPercent() { mtDuty.tick(millis()); return mtDuty.percentUsed(); }

// CMD_NODES: every node heard, then the end.
void mtSendNodes() {
    for (const auto &n : mtNodes) if (n.num) mtTellNode(n);
    notifyPhone("SYS_NODES_END");
}
