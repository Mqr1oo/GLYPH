//file name:ble_phone.ino
#include <host/ble_store.h>

#define SERVICE_UUID           "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_RX "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_TX "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

// The watch (GLYPH Watch, Wear OS) has a service of its own: the phone's
// stream never reaches it and its few lines never reach the phone, because a
// notification goes only to the links subscribed to that characteristic.
// glyph_watch.ino speaks its protocol.
#define WATCH_SERVICE_UUID     "6E400010-B5A3-F393-E0A9-E50E24DCCA9E"
#define WATCH_UUID_RX          "6E400011-B5A3-F393-E0A9-E50E24DCCA9E"
#define WATCH_UUID_TX          "6E400012-B5A3-F393-E0A9-E50E24DCCA9E"

// The MTU the phone actually agreed to. We ASK for BLE_REQUESTED_MTU, but the
// phone decides: Android usually grants it, iOS settles at 185, and a phone
// that never negotiates stays at the 23-byte default. 0 means "not told yet".
static volatile uint16_t negotiatedMTU = 0;

// The one phone GLYPH talks to. The core's BLE library runs on NimBLE here,
// and its server keeps only the newest connection's handle, so ours is kept
// apart: a second phone that connects is turned away, and its disconnect
// must not look like ours.
static const uint16_t NO_CONN = 0xFFFF;
static volatile uint16_t phoneConn = NO_CONN;

// The second link: one watch, next to the phone. A link takes the watch's
// place when it is the paired watch, or when the phone's place is taken.
// Until it is paired it can read and write nothing (with pairing on), and it
// has WATCH_CLAIM_MS to subscribe to the watch characteristic, or its place
// goes back: a stranger's phone does not sit on it.
static volatile uint16_t watchConn = NO_CONN;
static volatile bool watchSubscribed = false;   // listening on the watch characteristic
static volatile bool watchTrusted = false;      // its link is encrypted and authenticated
static volatile unsigned long watchLinkAt = 0;
static ble_addr_t watchPeer;                    // the paired watch (pref "watch")
static bool watchPeerKnown = false;
static const unsigned long WATCH_CLAIM_MS = 120000;
BLECharacteristic *pWatchTx = NULL;

// A link came or went: the stack stopped advertising, serviceLinks() starts
// it again while a place is free.
static volatile bool bleSlotsChanged = false;

// A watch that came while no phone was linked sat in the phone's place. Using
// a watch characteristic says what it is: it moves over and the phone's place
// is free again. Only a link that may use the characteristic gets this far,
// with pairing on a paired one. Runs in the NimBLE host task.
static volatile bool watchClaimEvent = false;
static ble_addr_t watchClaimPeer;
// The link in the phone's place subscribed to the phone's characteristic:
// it is the phone, and a pairing it made is the phone's.
static volatile bool phoneProvenEvent = false;
static ble_addr_t phoneProvenPeer;
extern bool blePairRequired;   // below, with pairing

static bool claimWatch(uint16_t h, bool secure, const ble_addr_t &peer) {
    if (h == watchConn) return true;
    if (h != phoneConn || watchConn != NO_CONN) return false;
    if (blePairRequired && !secure) return false;
    phoneConn = NO_CONN;
    deviceConnected = false;
    negotiatedMTU = 0;
    watchConn = h;
    watchTrusted = secure;
    watchSubscribed = false;
    watchLinkAt = millis();
    watchClaimPeer = peer;
    watchClaimEvent = true;
    if (pServer) pServer->requestConnParams(h, 80, 160, 4, 600);
    bleSlotsChanged = true;
    return true;
}

// The watch's link is up and listening, and may be told things.
bool watchLinkReady() {
    return watchConn != NO_CONN && watchSubscribed && (!blePairRequired || watchTrusted);
}

class MyServerCallbacks: public BLEServerCallbacks {
#if defined(CONFIG_NIMBLE_ENABLED)
    // The NimBLE forms, with the connection's descriptor. The plain
    // onConnect(BLEServer*) and the Bluedroid ones the sketch used before are
    // never called in this build, so the MTU and the link timing were never
    // set, and SYS_BUF stayed at its fallback.
    void onConnect(BLEServer* srv, ble_gap_conn_desc *desc) {
        uint16_t h = desc->conn_handle;
        bool knownWatch = watchPeerKnown && ble_addr_cmp(&desc->peer_id_addr, &watchPeer) == 0;
        if (watchConn == NO_CONN && (knownWatch || phoneConn != NO_CONN)) {
            watchConn = h;
            watchSubscribed = false;
            watchTrusted = false;
            watchLinkAt = millis();
            // Unhurried: a few lines a minute, and the watch's battery.
            // 100-200 ms apart, four events may be skipped, six seconds of
            // silence before either side gives up.
            srv->requestConnParams(h, 80, 160, 4, 600);
            bleSlotsChanged = true;
            return;
        }
        if (phoneConn != NO_CONN) {
            srv->disconnect(h);
            return;
        }
        bleSlotsChanged = true;
        phoneConn = desc->conn_handle;
        negotiatedMTU = 0;
        deviceConnected = true;
        // THE SUPERVISION TIMEOUT IS THE REASON THE LINK KEPT DROPPING.
        // Phones propose a short one, often around two seconds: a hand over
        // the antenna or a body in between and the link is declared dead, in
        // the middle of a firmware update too. Units: interval in 1.25 ms
        // steps, timeout in 10 ms steps. 12-24 keeps packets 15-30 ms apart,
        // enough to push 1.4 MB in a few minutes; 600 allows six seconds of
        // silence before either side gives up.
        srv->requestConnParams(desc->conn_handle, 12, 24, 0, 600);
        // Advertising stays off while connected (NimBLE stops it); it starts
        // again on disconnect, in checkBLEInput().
    }

    void onDisconnect(BLEServer* srv, ble_gap_conn_desc *desc) {
        if (desc->conn_handle == watchConn) {
            watchConn = NO_CONN;
            watchSubscribed = false;
            watchTrusted = false;
            bleSlotsChanged = true;
            return;
        }
        bleSlotsChanged = true;
        if (desc->conn_handle != phoneConn) return;   // the phone that was turned away
        phoneConn = NO_CONN;
        deviceConnected = false;
        negotiatedMTU = 0;
        bleDisconnects = bleDisconnects + 1;
    }

    void onMtuChanged(BLEServer* srv, ble_gap_conn_desc *desc, uint16_t mtu) {
        if (desc->conn_handle == phoneConn) negotiatedMTU = mtu;
    }
#else
    void onConnect(BLEServer* srv) {
        deviceConnected = true;
        negotiatedMTU = 0;
    }

    void onDisconnect(BLEServer* srv) {
        deviceConnected = false;
        negotiatedMTU = 0;
        bleDisconnects = bleDisconnects + 1;
    }
#endif
};

// ---------------------------------------------------------------- pairing
// With pairing on (the default), the link is encrypted: LE Secure
// Connections with a 6-digit code GLYPH shows on its screen and the phone
// asks for (GLYPH can display, not type: DisplayOnly), and the phone is
// remembered (bonded) so the code is asked once. Only one phone stays
// paired. Both characteristics need the encrypted, authenticated link, so a
// phone that is not paired cannot read or write anything.
//
// The security callbacks run in the NimBLE host task: they only note what
// happened, and checkBLEInput() acts on it in loop().
bool blePairRequired = true;               // pref "pair"
volatile bool bleLinkTrusted = false;      // this link is encrypted and authenticated
volatile uint32_t blePasskey = 0;
volatile bool blePasskeyShown = false;     // the code is on screen, waiting for the phone
static volatile bool bleAuthEvent = false; // onAuthenticationComplete fired
static volatile bool bleAuthOk = false;
static volatile bool bleAuthBonded = false;
static ble_addr_t bleAuthPeer;
// The same, for the watch's link.
static volatile bool watchAuthEvent = false;
static volatile bool watchAuthOk = false;
static volatile bool watchAuthBonded = false;
static ble_addr_t watchAuthPeer;
static unsigned long blePasskeyAt = 0;
// A short notice after pairing: 1 paired, -1 failed, 0 none.
int blePairNotice = 0;
unsigned long blePairNoticeAt = 0;
static bool bleRestartPending = false;
static bool bleForgetPending = false;
static unsigned long bleActionAt = 0;
static const unsigned long PASSKEY_TIMEOUT_MS = 90000;
static const unsigned long PAIR_NOTICE_MS = 2500;

class GlyphSecurityCallbacks : public BLESecurityCallbacks {
    uint32_t onPassKeyRequest() { return 0; }   // never asked: GLYPH has no keypad
    void onPassKeyNotify(uint32_t passkey) {
        blePasskey = passkey;
        blePasskeyShown = true;
    }
    bool onSecurityRequest() { return true; }
    bool onConfirmPIN(uint32_t pin) { return false; }   // no Yes/No buttons offered
    bool onAuthorizationRequest(uint16_t, uint16_t, bool) { return true; }
#if defined(CONFIG_NIMBLE_ENABLED)
    // Fires on success AND on failure: the descriptor says which.
    void onAuthenticationComplete(ble_gap_conn_desc *desc) {
        if (desc->conn_handle == watchConn) {
            watchAuthOk = desc->sec_state.encrypted && desc->sec_state.authenticated;
            watchAuthBonded = desc->sec_state.bonded;
            watchAuthPeer = desc->peer_id_addr;
            watchAuthEvent = true;
            return;
        }
        if (desc->conn_handle != phoneConn) return;
        bleAuthOk = desc->sec_state.encrypted && desc->sec_state.authenticated;
        bleAuthBonded = desc->sec_state.bonded;
        bleAuthPeer = desc->peer_id_addr;
        bleAuthEvent = true;
    }
#endif
};

int bleBondCount() {
    int n = 0;
    if (ble_store_util_count(BLE_STORE_OBJ_TYPE_OUR_SEC, &n) != 0) return 0;
    return n;
}

void sendPairState() {
    char buf[40];
    snprintf(buf, sizeof(buf), "SYS_PAIR:%d|%d|%d", blePairRequired ? 1 : 0,
             bleLinkTrusted ? 1 : 0, bleBondCount());
    notifyPhone(buf);
}

// One paired phone and one paired watch. A phone that pairs replaces the
// phone before it: everyone but this phone and the watch forgets.
static void keepOnlyBond(const ble_addr_t &peer) {
    ble_addr_t peers[8];
    int num = 0;
    if (ble_store_util_bonded_peers(peers, &num, 8) != 0) return;
    for (int i = 0; i < num; i++) {
        if (ble_addr_cmp(&peers[i], &peer) == 0) continue;
        if (watchPeerKnown && ble_addr_cmp(&peers[i], &watchPeer) == 0) continue;
        ble_store_util_delete_peer(&peers[i]);
    }
}

// A watch that pairs replaces the watch before it; the phone stays.
static void keepWatchBond(const ble_addr_t &peer) {
    if (watchPeerKnown && ble_addr_cmp(&watchPeer, &peer) == 0) return;
    if (watchPeerKnown) ble_store_util_delete_peer(&watchPeer);
    watchPeer = peer;
    watchPeerKnown = true;
    prefs.putBytes("watch", &watchPeer, sizeof(watchPeer));
}

// A pairing in the phone's place can still turn out to be a watch's (it
// claims the watch characteristic a moment later), so the phone's bonds are
// settled a few seconds after it, not at once.
static bool bondPending = false;
static ble_addr_t bondPendingPeer;
static unsigned long bondPendingAt = 0;
static const unsigned long BOND_SETTLE_MS = 8000;

// What a phone sees before it connects (manufacturer data, Espressif's
// company id E5 02, then "GL" and flags): bit 0 pairing is on, bit 1 a
// phone is already paired. The app uses it to pair before the first write,
// so Android asks for the code in a dialog instead of a notification.
void updateAdvertising() {
    BLEAdvertising *adv = BLEDevice::getAdvertising();
    if (!adv) return;
    uint8_t flags = (blePairRequired ? 1 : 0) | (bleBondCount() > 0 ? 2 : 0);
    BLEAdvertisementData data;
    data.setFlags(0x06);                     // LE general discoverable, no classic Bluetooth
    data.setName("GLYPH");
    char mfr[5] = { (char)0xE5, (char)0x02, 'G', 'L', (char)flags };
    data.setManufacturerData(String(mfr, 5));
    adv->setAdvertisementData(data);
    BLEAdvertisementData scan;
    scan.setCompleteServices(BLEUUID(SERVICE_UUID));
    adv->setScanResponseData(scan);
}

// Security per the setting. BLEDevice::init() resets the stack's security
// configuration, so this runs after every init.
static void applyBleSecurity() {
    static GlyphSecurityCallbacks securityCallbacks;
    static BLESecurity *security = nullptr;
    if (!security) security = new BLESecurity();   // its constructor sets defaults: once
    BLEDevice::setSecurityCallbacks(&securityCallbacks);
    BLESecurity::setInitEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
    BLESecurity::setRespEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
    if (blePairRequired) {
        BLESecurity::setCapability(ESP_IO_CAP_OUT);              // display only
        BLESecurity::setAuthenticationMode(true, true, true);    // bonding, MITM, Secure Connections
        BLESecurity::setPassKey(false);                          // random, not 123456
        BLESecurity::regenPassKeyOnConnect(true);                // a new code each pairing
    } else {
        BLESecurity::setCapability(ESP_IO_CAP_NONE);
        BLESecurity::setAuthenticationMode(false, false, false);
    }
}

// Pairing on/off and Forget, from the phone (CMD_PAIR, CMD_FORGET) or the
// PHONE menu. Both end the link; the phone reconnects.
void setPairRequired(bool on) {
    blePairRequired = on;
    prefs.putBool("pair", on);
    bleRestartPending = true;          // characteristic permissions are fixed until a restart
    bleActionAt = millis();
}

// The phone and the watch both forget, and both pair again.
void forgetPhones() {
    bleForgetPending = true;
    bleActionAt = millis();
}

bool handlePairCommand(const String &cmd) {
    if (cmd.startsWith("CMD_PAIR:")) {
        String v = cmd.substring(9);
        v.trim();
        if (v != "ON" && v != "OFF") { notifyPhone("SYS_PAIR_ERR:BAD ARGS"); return true; }
        bool on = (v == "ON");
        if (on == blePairRequired) { sendPairState(); return true; }
        blePairRequired = on;          // so the answer already says the new state
        sendPairState();
        setPairRequired(on);
        return true;
    }
    if (cmd == "CMD_FORGET") {
        char buf[40];
        snprintf(buf, sizeof(buf), "SYS_PAIR:%d|0|0", blePairRequired ? 1 : 0);
        notifyPhone(buf);
        forgetPhones();
        return true;
    }
    return false;
}

// Advertising: fast for the first 30 s (a phone that is looking finds GLYPH
// at once), then every 0.5-1 s, about a milliamp less for as long as no
// phone is linked. With the phone linked and the watch's place free, slow
// from the start: only the watch is still to come. Units of 0.625 ms.
static unsigned long bleAdvStartedAt = 0;
static bool bleAdvSlow = false;

static bool bleSlotFree() {
    return phoneConn == NO_CONN || watchConn == NO_CONN;
}

static void startSlowAdvertising() {
    BLEAdvertising *adv = BLEDevice::getAdvertising();
    if (!adv) return;
    adv->stop();
    adv->setMinInterval(0x320);      // 500 ms
    adv->setMaxInterval(0x640);      // 1 s
    adv->start();
    bleAdvSlow = true;
}

static void startFastAdvertising() {
    if (phoneConn != NO_CONN) { startSlowAdvertising(); return; }
    BLEAdvertising *adv = BLEDevice::getAdvertising();
    if (!adv) return;
    adv->setMinInterval(0x30);       // 30 ms
    adv->setMaxInterval(0x60);       // 60 ms
    adv->start();
    bleAdvStartedAt = millis();
    bleAdvSlow = false;
}

static void serviceAdvertising() {
    if (bleAdvSlow || !pServer || !bleSlotFree()) return;
    if (millis() - bleAdvStartedAt < 30000UL) return;
    startSlowAdvertising();
}

// After a link came or went the stack is not advertising: while a place is
// free, it advertises again. And a second link that never became a watch (a
// phone that is not ours, a pairing nobody finished) gives its place back.
static void serviceLinks() {
    if (!pServer) return;
    uint16_t w = watchConn;
    if (w != NO_CONN && !watchLinkReady() && millis() - watchLinkAt > WATCH_CLAIM_MS) {
        watchLinkAt = millis();           // once a period, until the stack says it is gone
        pServer->disconnect(w);
    }
    if (!bleSlotsChanged) return;
    bleSlotsChanged = false;
    if (!bleSlotFree()) return;
    BLEAdvertising *adv = BLEDevice::getAdvertising();
    if (adv) adv->stop();                 // the data changes only while stopped
    updateAdvertising();
    startFastAdvertising();
}

// Ends the links to the phone and the watch, if there are (standby, a BLE
// restart, Forget).
void dropBleLinks() {
    uint16_t links[2] = { phoneConn, watchConn };
    for (int i = 0; i < 2; i++) {
        if (pServer && links[i] != NO_CONN) {
            pServer->disconnect(links[i]);
            delay(50);
        }
    }
}

// The BLE stack was shut down (standby): no link, and nothing to notify on.
void bleStackReleased() {
    deviceConnected = false;
    pServer = NULL;
    pTxCharacteristic = NULL;
    pWatchTx = NULL;
    phoneConn = NO_CONN;
    watchConn = NO_CONN;
    watchSubscribed = false;
    watchTrusted = false;
}

// A second link that uses the phone's characteristics is the phone app
// coming back before GLYPH noticed its old link was gone. It is turned away,
// as before there was a watch, and it tries again.
static void turnAwayFromPhonePlace(uint16_t h) {
    if (h == watchConn && !watchSubscribed && pServer) pServer->disconnect(h);
}

class MyCallbacks: public BLECharacteristicCallbacks {
    void queueLine(BLECharacteristic *pCharacteristic) {
        // auto: getValue() returns std::string on core 2.x, String on core 3.x.
        auto rxValue = pCharacteristic->getValue();
        const char* src = rxValue.c_str();
        size_t n = rxValue.length();
        if (n == 0) return;
        if (n >= BLE_RX_BUF_SIZE) n = BLE_RX_BUF_SIZE - 1;

        // memcpy only inside the critical section: no allocation here.
        portENTER_CRITICAL(&bleMux);
        if (bleRxCount < BLE_RX_SLOTS) {
            memcpy((void*)bleRxQueue[bleRxHead], src, n);
            bleRxQueue[bleRxHead][n] = '\0';
            bleRxHead = (bleRxHead + 1) % BLE_RX_SLOTS;
            bleRxCount = bleRxCount + 1;
        } else {
            bleRxDropped = bleRxDropped + 1;          // loop() is stuck; counted in diagnostics
        }
        portEXIT_CRITICAL(&bleMux);
    }
#if defined(CONFIG_NIMBLE_ENABLED)
    // Only the phone's link writes here.
    void onWrite(BLECharacteristic *pCharacteristic, ble_gap_conn_desc *desc) {
        if (desc->conn_handle != phoneConn) { turnAwayFromPhonePlace(desc->conn_handle); return; }
        queueLine(pCharacteristic);
    }
#else
    void onWrite(BLECharacteristic *pCharacteristic) { queueLine(pCharacteristic); }
#endif
};

// The watch's lines, apart from the phone's: a few short ones, drained by
// serviceWatch() (glyph_watch.ino).
#define WATCH_RX_SLOTS 3
#define WATCH_RX_BUF   160

#if defined(CONFIG_NIMBLE_ENABLED)
class PhoneTxCallbacks: public BLECharacteristicCallbacks {
    void onSubscribe(BLECharacteristic *c, ble_gap_conn_desc *desc, uint16_t subValue) {
        if (subValue && desc->conn_handle != phoneConn) turnAwayFromPhonePlace(desc->conn_handle);
        // Listening on the phone's characteristic says it is the phone: its
        // pairing may now settle (servicePairing).
        if (subValue && desc->conn_handle == phoneConn) {
            phoneProvenPeer = desc->peer_id_addr;
            phoneProvenEvent = true;
        }
    }
};

static volatile char watchRxQueue[WATCH_RX_SLOTS][WATCH_RX_BUF];
static volatile uint8_t watchRxHead = 0, watchRxTail = 0, watchRxCount = 0;

static bool linkSecure(const ble_gap_conn_desc *desc) {
    return desc->sec_state.encrypted && desc->sec_state.authenticated;
}

class WatchRxCallbacks: public BLECharacteristicCallbacks {
    void onWrite(BLECharacteristic *c, ble_gap_conn_desc *desc) {
        if (!claimWatch(desc->conn_handle, linkSecure(desc), desc->peer_id_addr)) return;
        auto v = c->getValue();
        size_t n = v.length();
        if (n == 0) return;
        if (n >= WATCH_RX_BUF) n = WATCH_RX_BUF - 1;
        portENTER_CRITICAL(&bleMux);
        if (watchRxCount < WATCH_RX_SLOTS) {
            memcpy((void*)watchRxQueue[watchRxHead], v.c_str(), n);
            watchRxQueue[watchRxHead][n] = '\0';
            watchRxHead = (watchRxHead + 1) % WATCH_RX_SLOTS;
            watchRxCount = watchRxCount + 1;
        }
        portEXIT_CRITICAL(&bleMux);
    }
};

class WatchTxCallbacks: public BLECharacteristicCallbacks {
    void onSubscribe(BLECharacteristic *c, ble_gap_conn_desc *desc, uint16_t subValue) {
        if (!subValue) {
            if (desc->conn_handle == watchConn) watchSubscribed = false;
            return;
        }
        if (claimWatch(desc->conn_handle, linkSecure(desc), desc->peer_id_addr)) watchSubscribed = true;
    }
};

// One line from the watch, oldest first; false when there is none.
bool takeWatchLine(char *out, size_t size) {
    bool have = false;
    portENTER_CRITICAL(&bleMux);
    if (watchRxCount > 0) {
        size_t n = size < WATCH_RX_BUF ? size : WATCH_RX_BUF;
        memcpy(out, (const void*)watchRxQueue[watchRxTail], n);
        out[n - 1] = '\0';
        watchRxTail = (watchRxTail + 1) % WATCH_RX_SLOTS;
        watchRxCount = watchRxCount - 1;
        have = true;
    }
    portEXIT_CRITICAL(&bleMux);
    return have;
}
#else
bool takeWatchLine(char *out, size_t size) { return false; }   // the watch needs NimBLE
#endif

void initBLE() {
    // The library keeps a pointer to these, and never frees them: one of
    // each for the life of the program, not a new pair per BLE restart.
    static MyServerCallbacks serverCallbacks;
    static MyCallbacks rxCallbacks;
#if defined(CONFIG_NIMBLE_ENABLED)
    static PhoneTxCallbacks txCallbacks;
    static WatchRxCallbacks watchRxCallbacks;
    static WatchTxCallbacks watchTxCallbacks;
#endif

    phoneConn = NO_CONN;
    watchConn = NO_CONN;
    watchSubscribed = false;
    watchTrusted = false;
    bleLinkTrusted = false;
    blePasskeyShown = false;
    blePairRequired = prefs.getBool("pair", true);
    watchPeerKnown = prefs.getBytes("watch", &watchPeer, sizeof(watchPeer)) == sizeof(watchPeer);
    BLEDevice::init("GLYPH");
    applyBleSecurity();
    // Without this only 20 bytes per notification are usable and a 40 KB track
    // takes minutes to download. A phone that refuses negotiates down by itself.
    BLEDevice::setMTU(BLE_REQUESTED_MTU);
    pServer = BLEDevice::createServer();
    if (!pServer) return;   // the stack did not come up: GLYPH runs without the phone
    pServer->setCallbacks(&serverCallbacks);
    BLEService *pService = pServer->createService(SERVICE_UUID);
    // The client configuration descriptor is created by NimBLE itself. With
    // pairing on, reading/subscribing and writing need the encrypted,
    // authenticated link: the stack refuses anything else, and the refusal
    // is what makes the phone pair.
    uint32_t secureRead = blePairRequired
        ? (BLECharacteristic::PROPERTY_READ_ENC | BLECharacteristic::PROPERTY_READ_AUTHEN) : 0;
    uint32_t secureWrite = blePairRequired
        ? (BLECharacteristic::PROPERTY_WRITE_ENC | BLECharacteristic::PROPERTY_WRITE_AUTHEN) : 0;
    pTxCharacteristic = pService->createCharacteristic(
                            CHARACTERISTIC_UUID_TX,
                            BLECharacteristic::PROPERTY_NOTIFY | secureRead
                        );
    BLECharacteristic *pRxCharacteristic = pService->createCharacteristic(
                                                CHARACTERISTIC_UUID_RX,
                                                BLECharacteristic::PROPERTY_WRITE | secureWrite
                                            );
    pRxCharacteristic->setCallbacks(&rxCallbacks);
    pService->start();
#if defined(CONFIG_NIMBLE_ENABLED)
    pTxCharacteristic->setCallbacks(&txCallbacks);
    // The watch's pair, under the same rules.
    BLEService *pWatchService = pServer->createService(WATCH_SERVICE_UUID);
    pWatchTx = pWatchService->createCharacteristic(WATCH_UUID_TX,
                   BLECharacteristic::PROPERTY_NOTIFY | secureRead);
    pWatchTx->setCallbacks(&watchTxCallbacks);
    BLECharacteristic *pWatchRx = pWatchService->createCharacteristic(WATCH_UUID_RX,
                   BLECharacteristic::PROPERTY_WRITE | secureWrite);
    pWatchRx->setCallbacks(&watchRxCallbacks);
    pWatchService->start();
#endif
    updateAdvertising();
    startFastAdvertising();
}

// How many RAW bytes of a file the phone may pack into one CMD_PUTD line.
//
// Not a constant: "CMD_PUTD:" + base64(n) + newline has to fit ONE ATT write,
// which is MTU - 3 bytes. A chunk sized for 247 sent over iOS's 185-byte link
// is split by the stack into a long write that this receive path does not
// reassemble, so it arrives cut and base64 decoding fails with DECODE.
// If the stack never reported the MTU we keep the old fixed value.
int bleUploadChunkBytes() {
    uint16_t mtu = negotiatedMTU;
    if (mtu == 0) return SD_UPLOAD_CHUNK_BYTES;

    int budget = (int)mtu - 3 - 10;          // ATT header, "CMD_PUTD:", newline
    int raw = (budget / 4) * 3;              // base64 turns 3 bytes into 4
    if (raw > SD_UPLOAD_CHUNK_BYTES) raw = SD_UPLOAD_CHUNK_BYTES;
    if (raw < 12) raw = 12;
    return raw;
}

void notifyPhone(String msg) { 
    if (deviceConnected && pTxCharacteristic) {
        pTxCharacteristic->setValue(msg.c_str());
        pTxCharacteristic->notify();
    }
    watchHears(msg);   // what the watch wants of it (glyph_watch.ino)
}

void sendTelemetryBLE() {
    static unsigned long lastBleTelemetry = 0;
    
    if (deviceConnected && millis() - lastBleTelemetry > BLE_TELEMETRY_INTERVAL_MS) {
        lastBleTelemetry = millis();

        // Fixed buffers, not String concatenation: this runs every few seconds
        // while the phone is connected and was a main source of heap
        // fragmentation, which showed up as a random reset after hours.
        char buf[112];

        // The gaps are required: the BLE queue is small and back-to-back
        // notifications were lost.
        // While charging this is the charge estimate, which starts at the last
        // resting reading and climbs; otherwise the real level.
        snprintf(buf, sizeof(buf), "SYS_BATT:%d", batteryShownPercent());
        notifyPhone(buf); delay(BLE_NOTIFY_GAP_MS);

        snprintf(buf, sizeof(buf), "SYS_CHG:%d", batteryCharging() ? 1 : 0);
        notifyPhone(buf); delay(BLE_NOTIFY_GAP_MS);

        snprintf(buf, sizeof(buf), "SYS_SATS:%u", (unsigned)(liveGnssFix() ? lastSIV : 0));
        notifyPhone(buf); delay(BLE_NOTIFY_GAP_MS);

        if (liveGnssFix()) {
            double bLat, bLon;
            float altMsl;
            getGpsPosition(bLat, bLon, altMsl);
            // Keep the first four fields stable for earlier phone builds.
            snprintf(buf, sizeof(buf), "SYS_ACC:%.1f|%.1f|%.1f|%.1f|%.1f|%.1f|%.2f|%u", lastAccuracy,
                     gpsCourseValid() ? currentHeading : -1.0f, currentSpeed, courseError,
                     altMsl, gnssVerticalError, gnssPdop * .01, (unsigned)gnssFixType);
            notifyPhone(buf); delay(BLE_NOTIFY_GAP_MS);
            snprintf(buf, sizeof(buf), "SYS_GPS:%.6f,%.6f", bLat, bLon);
        } else {
            snprintf(buf, sizeof(buf), "SYS_GPS:NO FIX");
        }
        notifyPhone(buf); delay(BLE_NOTIFY_GAP_MS);

        sendField(); delay(BLE_NOTIFY_GAP_MS);
        if (envAt && millis()-envAt < 30000UL)
            snprintf(buf, sizeof(buf), "SYS_ENV:%.1f,%.1f", currentTemp, currentHum);
        else strlcpy(buf, "SYS_ENV_NONE", sizeof(buf));
        notifyPhone(buf); delay(BLE_NOTIFY_GAP_MS);

        if (gpsTimeValid) {
            snprintf(buf, sizeof(buf), "SYS_TIME:%s", formatLocalTime().c_str());
            notifyPhone(buf); delay(BLE_NOTIFY_GAP_MS);
        }

        String bad = healthBadge();
        snprintf(buf, sizeof(buf), "SYS_HEALTH:%s", bad.length() ? bad.c_str() : "OK");
        notifyPhone(buf); delay(BLE_NOTIFY_GAP_MS);

        notifyPhone(isRecording ? "SYS_REC:1" : "SYS_REC:0"); delay(BLE_NOTIFY_GAP_MS);

        snprintf(buf, sizeof(buf), "SYS_SD:%d", sdDetected ? 1 : 0);
        notifyPhone(buf); delay(BLE_NOTIFY_GAP_MS);

        // Seconds since the device booted. If this number ever goes DOWN, the
        // device restarted - which looks exactly like a dropped link from the
        // phone, but has a completely different cause. Sending it costs one
        // short notification and removes the guesswork.
        snprintf(buf, sizeof(buf), "SYS_UP:%lu", (unsigned long)(millis() / 1000UL));
        notifyPhone(buf);

        // Age in seconds matters: the app dims a stale position.
        for (int i = 0; i < teammateCount && i < MAX_TEAMMATES; i++) {
            if (teammates[i].name.length() == 0) continue;
            unsigned long ageSec = (millis() - teammates[i].lastSeen) / 1000UL;
            delay(BLE_NOTIFY_GAP_MS);
            notifyPhone("SYS_MATE:" + teammates[i].name + "|"
                        + String(teammates[i].lat, 6) + "|"
                        + String(teammates[i].lon, 6) + "|"
                        + String((unsigned long)ageSec));
        }

        sendTripTelemetry();
    }
}

// The route for the phone: "name|total m|left m|off m|file". Left and off are
// empty until there is a position, so the phone knows the route right after
// a reconnect, fix or not. The file is what CMD_GET fetches it by ("mem:..."
// for the one in GLYPH's own memory): the phone draws it from that.
static bool phoneRouteLine(char *out, size_t size) {
    if (currentKmlOverlay.length() == 0) return false;
    if (kmlCacheFor != currentKmlOverlay) loadKMLCache();
    if (!kmlCacheValid) return false;
    String name = routeDisplayName(currentKmlOverlay);
    if (returningRoute) name = (routeBreaks ? "BACK GAP " : "BACK ") + name;
    name.replace("|", "_");
    if (name.length() > 40) name = name.substring(0, 40);
    String file = isMemRoute(currentKmlOverlay) ? currentKmlOverlay : currentKmlOverlay.substring(1);
    file.replace("|", "_");
    char left[16] = "", off[16] = "";
    double lat, lon, offKm, leftKm;
    if (liveGnssFix() || simActive) {
        getGpsPosition(lat, lon);
        if (routeProgress(lat, lon, offKm, leftKm)) {
            snprintf(left, sizeof(left), "%ld", lround(leftKm * 1000.0));
            snprintf(off, sizeof(off), "%ld", lround(offKm * 1000.0));
        }
    }
    snprintf(out, size, "%s|%ld|%s|%s|%s", name.c_str(), lround(routeTotalKm() * 1000.0),
             left, off, file.c_str());
    return true;
}

// The trip, for the phone's ongoing notification: the recording (distance
// and time) and the route on the map (how much is left, how far off it).
// Sent at the end of each telemetry tick, and once more when either ends.
static void sendTripTelemetry() {
    static bool tripSent = false, routeSent = false;
    char buf[160];

    if (isRecording) {
        unsigned long el = recStartedMs ? (millis() - recStartedMs) / 1000UL : millis() / 1000UL;
        snprintf(buf, sizeof(buf), "SYS_TRIP:1|%lu|%lu",
                 (unsigned long)lround(sessionTotalDistance * 1000.0), el);
        delay(BLE_NOTIFY_GAP_MS); notifyPhone(buf);
        tripSent = true;
    } else if (tripSent) {
        delay(BLE_NOTIFY_GAP_MS); notifyPhone("SYS_TRIP:0|0|0");
        tripSent = false;
    }

    if (currentKmlOverlay.length() == 0) {
        if (routeSent) { delay(BLE_NOTIFY_GAP_MS); notifyPhone("SYS_ROUTE:"); routeSent = false; }
        return;
    }
    char route[144];
    if (!phoneRouteLine(route, sizeof(route))) return;
    snprintf(buf, sizeof(buf), "SYS_ROUTE:%s", route);
    delay(BLE_NOTIFY_GAP_MS); notifyPhone(buf);
    routeSent = true;
}

// The route on the map as "name|total m|left m|off m". False with no route,
// or no position to measure from.
bool routeStatus(char *out, size_t size) {
    if (currentKmlOverlay.length() == 0) return false;
    if (!(liveGnssFix() || simActive)) return false;
    if (kmlCacheFor != currentKmlOverlay) loadKMLCache();   // the map was not opened since boot
    double lat, lon, offKm, leftKm;
    getGpsPosition(lat, lon);
    if (!routeProgress(lat, lon, offKm, leftKm)) return false;
    String name = routeDisplayName(currentKmlOverlay);
    if (returningRoute) name = (routeBreaks ? "BACK GAP " : "BACK ") + name;
    name.replace("|", "_");
    if (name.length() > 40) name = name.substring(0, 40);
    snprintf(out, size, "%s|%ld|%ld|%ld", name.c_str(),
             lround(routeTotalKm() * 1000.0), lround(leftKm * 1000.0), lround(offKm * 1000.0));
    return true;
}

void sendInputPrompt(String msg) { 
    notifyPhone(">> " + msg); 
}

// One line from the phone: a command, or text for the current screen.
static void handleBleLine(char *localBuf) {
    localBuf[BLE_RX_BUF_SIZE - 1] = '\0';
    String btMsg = String(localBuf);
    btMsg.trim();
    if (btMsg.length() == 0) return;

    if (introMode) introMode = false;
    if (btMsg == "INPUT") return;
    
    pingActivity();
    
    if (!processVirtualCommand(btMsg)) {
        // A protocol line this firmware does not know is NOT text from the
        // user. Without this guard it fell through to executeSendMsg() and
        // went out over LoRa: an app newer than the firmware could put a
        // Wi-Fi password on the air (CMD_WOTA:<ssid>|<password>|...).
        if (btMsg.startsWith("CMD_") || btMsg.startsWith("SYS_")) {
            int colon = btMsg.indexOf(':');
            notifyPhone("SYS_UNKNOWN:" + (colon > 0 ? btMsg.substring(0, colon) : btMsg));
            return;
        }

        bool inSetup = inSetupPage();
        
        if (inSetup) {
            processInitInput(btMsg);
        }
        else if (currentState == PAGE_KEYBOARD) { 
            msgDraft = btMsg; 
            msgDraft = fitMessage(msgDraft);
            requestUIUpdate = true; 
            fullRefreshNeeded = false; 
        }
        else if (currentState == PAGE_TEAM_NAME_EDIT) {
            teamDraft = btMsg;
            if(teamDraft.length() > MAX_TEAM_LEN) teamDraft = teamDraft.substring(0, MAX_TEAM_LEN);
            setTeamName(teamDraft);
            currentState = PAGE_MENU_TEAM;
            fullRefreshNeeded = true; 
            requestUIUpdate = true; 
        }
        else if (currentPowerMode != STEALTH_MODE) {
            String tmp = msgDraft;
            msgDraft = btMsg;
            msgDraft = fitMessage(msgDraft);
            executeSendMsg();
            msgDraft = tmp;
        }
    }
}

// Restarts Bluetooth (a pairing setting changed): the links drop and the
// phone and the watch reconnect with the new rules.
static void restartBLE() {
    dropBleLinks();
    BLEDevice::deinit(false);
    bleStackReleased();
    oldDeviceConnected = false;
    introMode = false;
    promptNeedsResend = false;
    initBLE();
}

// Security events from the host task, acted on here in loop().
static void servicePairing() {
    if (bleAuthEvent) {
        bleAuthEvent = false;
        bool wasShown = blePasskeyShown;
        blePasskeyShown = false;
        if (bleAuthOk) {
            bleLinkTrusted = true;
            if (bleAuthBonded) {
                bondPending = true;
                bondPendingPeer = bleAuthPeer;
                bondPendingAt = millis();
            }
            if (wasShown) { blePairNotice = 1; blePairNoticeAt = millis(); }
        } else if (blePairRequired) {
            // A wrong code, a cancel on the phone, or a phone whose old
            // pairing GLYPH no longer has.
            blePairNotice = -1;
            blePairNoticeAt = millis();
        }
        if (wasShown || !bleAuthOk) { requestUIUpdate = true; fullRefreshNeeded = false; }
    }
    if (watchAuthEvent) {
        watchAuthEvent = false;
        bool wasShown = blePasskeyShown;
        blePasskeyShown = false;
        if (watchAuthOk) {
            watchTrusted = true;
            if (watchAuthBonded) keepWatchBond(watchAuthPeer);
            if (wasShown) { blePairNotice = 1; blePairNoticeAt = millis(); }
        } else if (blePairRequired) {
            blePairNotice = -1;
            blePairNoticeAt = millis();
        }
        if (wasShown || !watchAuthOk) { requestUIUpdate = true; fullRefreshNeeded = false; }
    }
    // A pairing made in the phone's place is settled by what the link does
    // next, never by a timer: a watch that took a while to claim its place
    // used to be taken for a new phone, and the real phone's pairing was
    // deleted (it asked for the code again).
    if (watchClaimEvent) {
        watchClaimEvent = false;
        if (bondPending && ble_addr_cmp(&bondPendingPeer, &watchClaimPeer) == 0) bondPending = false;
        // Every paired watch that claims its place is kept as the watch,
        // also when its pairing was made long before.
        if (watchTrusted) keepWatchBond(watchClaimPeer);
    }
    if (phoneProvenEvent) {
        phoneProvenEvent = false;
        if (bondPending && ble_addr_cmp(&bondPendingPeer, &phoneProvenPeer) == 0) {
            bondPending = false;
            keepOnlyBond(bondPendingPeer);   // one phone: an older phone's pairing goes
        }
    }
    if (blePasskeyShown) {
        if (blePasskeyAt == 0) {
            blePasskeyAt = millis();
            requestUIUpdate = true;
            fullRefreshNeeded = false;
        }
        pingActivity();                       // no standby while someone types the code
        if (millis() - blePasskeyAt > PASSKEY_TIMEOUT_MS || (!deviceConnected && watchConn == NO_CONN)) {
            blePasskeyShown = false;
            requestUIUpdate = true;
            fullRefreshNeeded = false;
        }
    } else {
        blePasskeyAt = 0;
    }
    if (blePairNotice != 0 && millis() - blePairNoticeAt > PAIR_NOTICE_MS) {
        blePairNotice = 0;
        requestUIUpdate = true;
        fullRefreshNeeded = false;
    }
    // Let the answer reach the phone before the link goes.
    if ((bleRestartPending || bleForgetPending) && millis() - bleActionAt > 200) {
        if (bleForgetPending) {
            bleForgetPending = false;
            dropBleLinks();
            ble_store_clear();
            bondPending = false;
            watchPeerKnown = false;
            prefs.remove("watch");
            updateAdvertising();
        }
        if (bleRestartPending) {
            bleRestartPending = false;
            restartBLE();
        }
        if (currentState == PAGE_MENU_PHONE) { requestUIUpdate = true; fullRefreshNeeded = false; }
    }
}

void checkBLEInput() {
    servicePairing();
    serviceLinks();
    serviceAdvertising();
    // The link counts as up once it can be used: with pairing on, after
    // encryption. Lines sent before that are dropped by the stack.
    bool linkReady = deviceConnected && (!blePairRequired || bleLinkTrusted);
    if (!deviceConnected) bleLinkTrusted = false;

    if (linkReady && !oldDeviceConnected) {
        oldDeviceConnected = true;
        phoneConnectedTime = millis();
        introMode = true;
        promptNeedsResend = true;

        notifyPhone(isRecording ? "SYS_REC:1" : "SYS_REC:0");
        delay(BLE_NOTIFY_GAP_MS);
        sendPairState();
        if (currentState == PAGE_MENU_PHONE) { requestUIUpdate = true; fullRefreshNeeded = false; }
    }
    
    // Any link that ends, even one that never got as far as encryption (a
    // pairing that failed), stopped advertising: serviceLinks() starts it
    // again, with the "already paired" flag as it is now.
    static bool hadLink = false;
    if (deviceConnected) hadLink = true;
    if (!deviceConnected && hadLink) {
        hadLink = false;
        bleSlotsChanged = true;
        oldDeviceConnected = false;
        introMode = false;
        promptNeedsResend = false;
        phoneHold = false;               // the next link asks again if it wants it
    }

    if (introMode && (millis() - phoneConnectedTime > 10000)) {
        introMode = false;
    }

    serviceSetup(oldDeviceConnected && deviceConnected);

    // Drain everything that arrived since the last pass, oldest first.
    for (int k = 0; k < BLE_RX_SLOTS; k++) {
        char localBuf[BLE_RX_BUF_SIZE];
        bool have = false;
        portENTER_CRITICAL(&bleMux);
        if (bleRxCount > 0) {
            memcpy(localBuf, (const void*)bleRxQueue[bleRxTail], BLE_RX_BUF_SIZE);
            bleRxTail = (bleRxTail + 1) % BLE_RX_SLOTS;
            bleRxCount = bleRxCount - 1;
            have = true;
        }
        portEXIT_CRITICAL(&bleMux);
        if (!have) break;
        handleBleLine(localBuf);
    }

    serviceWatch();
}
