//file name:glyph_wifi_ota.ino
//
// Firmware updates over Wi-Fi, downloaded by the device itself.
//
// The phone used to carry the image: 1.4 MB in 168-byte pieces, every piece
// acknowledged, which is roughly ten minutes of holding a phone still next to
// the device and losing everything if the link blinked. The device has Wi-Fi.
// Over Wi-Fi the same image lands in well under a minute, and the phone only
// has to say where to get it.
//
// The whole thing is a state machine driven from loop(). Connecting to an
// access point takes seconds and downloading takes tens of them; doing either
// in one blocking call would freeze the buttons and the screen, and trip the
// watchdog.

#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include "mbedtls/sha256.h"
#include "mbedtls/base64.h"

enum WotaState : uint8_t { WOTA_IDLE, WOTA_CONNECTING, WOTA_DOWNLOADING };

static WotaState wotaState = WOTA_IDLE;
static String    wotaUrl;
static uint32_t  wotaStarted   = 0;
static uint32_t  wotaTotal     = 0;
static uint32_t  wotaGot       = 0;
static uint32_t  wotaLastData = 0, wotaLastReport = 0;
static int       wotaLastPct   = -1;

// SHA-256 the phone read from firmware.json, or empty when it sent none.
//
// The download itself is not authenticated: the certificate is not checked
// (see wotaBeginDownload), so on a hostile network anyone in the middle could
// hand the device a different, perfectly valid image. The phone, however,
// fetched firmware.json over a properly verified HTTPS connection in the
// browser. Checking the image against the hash from that file closes the gap:
// a substituted image no longer matches and is never switched to.
static String             wotaExpectSha;
static mbedtls_sha256_context wotaSha;
static bool               wotaShaActive = false;

static WiFiClientSecure *wotaTls    = NULL;
static WiFiClient       *wotaPlain  = NULL;
static HTTPClient       *wotaHttp   = NULL;

static void wotaShaStop() {
    if (wotaShaActive) { mbedtls_sha256_free(&wotaSha); wotaShaActive = false; }
}

static void wotaCleanup() {
    if (wotaHttp)  { wotaHttp->end(); delete wotaHttp;  wotaHttp  = NULL; }
    if (wotaTls)   { delete wotaTls;   wotaTls   = NULL; }
    if (wotaPlain) { delete wotaPlain; wotaPlain = NULL; }
    wotaShaStop();
    // Wi-Fi left on is the most expensive thing this device can do to its
    // battery, so it goes off the moment it is no longer needed.
    WiFi.disconnect(true, true);
    WiFi.mode(WIFI_OFF);
    wotaUrl = "";
    wotaExpectSha = "";
    wotaState = WOTA_IDLE;
}

void abortWifiOta(const char *reason) {
    if (wotaState == WOTA_DOWNLOADING) Update.abort();
    wotaCleanup();
    if (reason) notifyPhone(String("SYS_WOTA_ERR:") + reason);
}

// Is there anywhere to write an update at all? With a single application
// partition the answer is no, and it is worth saying so precisely: the device
// would otherwise fail with a vague error every time, forever.
bool otaPartitionAvailable() {
    return esp_ota_get_next_update_partition(NULL) != NULL;
}

uint32_t otaPartitionBytes() {
    const esp_partition_t *p = esp_ota_get_next_update_partition(NULL);
    return p ? (uint32_t)p->size : 0;
}

static bool isHex64(const String &s) {
    if (s.length() != 64) return false;
    for (size_t i = 0; i < s.length(); i++) {
        if (!isHexadecimalDigit(s[i])) return false;
    }
    return true;
}

// Shared by both command formats once the fields are known.
static void beginWifiOta(const String &ssid, const String &pass,
                         const String &url, const String &sha) {
    if (wotaState != WOTA_IDLE) { notifyPhone("SYS_WOTA_ERR:ALREADY RUNNING"); return; }

    if (!otaPartitionAvailable()) {
        notifyPhone("SYS_WOTA_ERR:NO SECOND SLOT");
        return;
    }
    if (ssid.length() == 0 || ssid.length() > 32 || pass.length() > 64
        || url.length() < 8) {
        notifyPhone("SYS_WOTA_ERR:BAD ARGS");
        return;
    }
    if (sha.length() && !isHex64(sha)) {
        notifyPhone("SYS_WOTA_ERR:BAD HASH");
        return;
    }

    wotaUrl       = url;
    wotaExpectSha = sha;
    wotaExpectSha.toLowerCase();

    WiFi.persistent(false);          // no writing the password into flash
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false); // Wi-Fi is powered off again in wotaCleanup.
    WiFi.begin(ssid.c_str(), pass.length() ? pass.c_str() : NULL);

    wotaState   = WOTA_CONNECTING;
    wotaStarted = millis();
    wotaGot     = 0;
    wotaTotal   = 0;
    wotaLastPct = -1;
    pingActivity();
    notifyPhone("SYS_WOTA_STATE:joining " + ssid);
}

// CMD_WOTA:<ssid>|<password>|<url>
//
// The first format, kept so an app from before CMD_WOTA2 still works. It
// cannot carry a '|' in the network name or password, and the line is trimmed
// on arrival, so a passphrase that starts or ends with a space loses it.
void startWifiOta(const String &arg) {
    int a = arg.indexOf('|');
    int b = arg.indexOf('|', a + 1);
    if (a <= 0 || b <= a) { notifyPhone("SYS_WOTA_ERR:BAD ARGS"); return; }

    String url = arg.substring(b + 1);
    url.trim();
    beginWifiOta(arg.substring(0, a), arg.substring(a + 1, b), url, "");
}

// One base64 field of CMD_WOTA2 into a String. False if it does not decode.
static bool b64Field(const String &in, String &out, size_t maxLen) {
    out = "";
    if (in.length() == 0) return true;
    unsigned char buf[192];
    size_t n = 0;
    if (mbedtls_base64_decode(buf, sizeof(buf), &n,
                              (const unsigned char *)in.c_str(), in.length()) != 0) {
        return false;
    }
    if (n > maxLen) return false;
    for (size_t i = 0; i < n; i++) {
        if (buf[i] == 0) return false;      // would truncate the C string
        out += (char)buf[i];
    }
    return true;
}

// The second format, in two lines, because together the fields do not fit
// one Bluetooth write (iOS allows 182 bytes):
//
//   CMD_WOTA2N:<b64 ssid>|<b64 password>      the network, kept in RAM only
//   CMD_WOTA2:<b64 url>|<sha256 hex, or empty>  start
//
// Every free-text field is base64, so '|', spaces at either end and any other
// byte a passphrase may contain arrive exactly as typed.
static String wotaPendingSsid, wotaPendingPass;
static bool   wotaPendingNet = false;

static void wotaForgetNetwork() {
    wotaPendingSsid = "";
    wotaPendingPass = "";
    wotaPendingNet  = false;
}

void wifiOtaNetwork(const String &arg) {
    wotaForgetNetwork();
    int p = arg.indexOf('|');
    if (p <= 0) { notifyPhone("SYS_WOTA_ERR:BAD ARGS"); return; }
    if (!b64Field(arg.substring(0, p), wotaPendingSsid, 32)
        || !b64Field(arg.substring(p + 1), wotaPendingPass, 64)
        || wotaPendingSsid.length() == 0) {
        wotaForgetNetwork();
        notifyPhone("SYS_WOTA_ERR:BAD ARGS");
        return;
    }
    wotaPendingNet = true;
}

void startWifiOta2(const String &arg) {
    if (!wotaPendingNet) { notifyPhone("SYS_WOTA_ERR:NO NETWORK GIVEN"); return; }
    int p = arg.indexOf('|');
    String url;
    if (p <= 0 || !b64Field(arg.substring(0, p), url, 160)) {
        wotaForgetNetwork();
        notifyPhone("SYS_WOTA_ERR:BAD ARGS");
        return;
    }
    String sha = arg.substring(p + 1);
    sha.trim();
    String ssid = wotaPendingSsid, pass = wotaPendingPass;
    wotaForgetNetwork();            // the password lives no longer than needed
    beginWifiOta(ssid, pass, url, sha);
}

static void wotaBeginDownload() {
    wotaHttp = new HTTPClient();
    bool https = wotaUrl.startsWith("https:");

    if (https) {
        wotaTls = new WiFiClientSecure();
        // The certificate is not checked; the SHA-256 from firmware.json is
        // what proves the image is the published one (see wotaExpectSha).
        // Without a hash only the image's own checksum is verified, which
        // catches corruption but not substitution.
        wotaTls->setInsecure();
        wotaTls->setTimeout(15);
        if (!wotaHttp->begin(*wotaTls, wotaUrl)) { abortWifiOta("BAD URL"); return; }
    } else {
        wotaPlain = new WiFiClient();
        if (!wotaHttp->begin(*wotaPlain, wotaUrl)) { abortWifiOta("BAD URL"); return; }
    }

    wotaHttp->setTimeout(15000);
    wotaHttp->setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    wotaHttp->addHeader("Cache-Control", "no-cache");
    wotaHttp->addHeader("Accept-Encoding", "identity");

    int code = wotaHttp->GET();
    if (code != HTTP_CODE_OK) {
        // A negative code is a connection failure, not an HTTP status; say
        // which one, plus how much memory TLS had to work with, since running
        // short of it next to Bluetooth is the usual reason.
        String why = code < 0
            ? HTTPClient::errorToString(code) + " (free " + String(ESP.getMaxAllocHeap() / 1024) + " KB)"
            : "HTTP " + String(code);
        why.toUpperCase();
        abortWifiOta(why.c_str());
        return;
    }

    int len = wotaHttp->getSize();
    if (len < 0)      { abortWifiOta("SERVER DID NOT SAY THE SIZE"); return; }
    if (len <= 65536) { abortWifiOta("FILE TOO SMALL"); return; }
    if ((uint32_t)len > otaPartitionBytes()) {
        abortWifiOta("IMAGE LARGER THAN THE SLOT");
        return;
    }

    // This erases the spare partition and takes a few seconds.
    notifyPhone("SYS_WOTA_STATE:clearing space");
    if (!Update.begin((size_t)len, U_FLASH)) {
        abortWifiOta(Update.errorString());
        return;
    }

    mbedtls_sha256_init(&wotaSha);
    mbedtls_sha256_starts(&wotaSha, 0);
    wotaShaActive = true;

    wotaTotal = (uint32_t)len;
    wotaGot   = 0;
    wotaLastData = wotaLastReport = millis();
    wotaState = WOTA_DOWNLOADING;
    notifyPhone("SYS_WOTA_SIZE:" + String(wotaTotal));
}

// Lower-case hex of the finished hash.
static String wotaShaHex() {
    unsigned char out[32];
    mbedtls_sha256_finish(&wotaSha, out);
    wotaShaStop();
    static const char *hex = "0123456789abcdef";
    String s;
    s.reserve(64);
    for (int i = 0; i < 32; i++) { s += hex[out[i] >> 4]; s += hex[out[i] & 15]; }
    return s;
}

void serviceWifiOta() {
    if (wotaState == WOTA_IDLE) return;

    if (sosArmed() || safetyOn() || tripAlert || tripImpactPending || isRecording ||
        uploadBusy() || fileTransferBusy()) { abortWifiOta("DEVICE BUSY"); return; }
    if (batteryLow() && !batteryCharging()) { abortWifiOta("LOW POWER"); return; }
    pingActivity();      // no standby and no screen sleep mid-update

    if (wotaState == WOTA_CONNECTING) {
        if (WiFi.status() == WL_CONNECTED) {
            notifyPhone("SYS_WOTA_STATE:downloading");
            wotaBeginDownload();
            return;
        }
        if (millis() - wotaStarted > WOTA_JOIN_TIMEOUT_MS) {
            const auto status = WiFi.status();
            abortWifiOta(status==WL_NO_SSID_AVAIL ? "NETWORK NOT FOUND" :
                         status==WL_CONNECT_FAILED ? "JOIN FAILED" : "COULD NOT JOIN THE NETWORK");
        }
        return;
    }

    // DOWNLOADING: a bounded slice per pass, so the rest of the device keeps
    // running. The stream stays open between passes.
    WiFiClient *stream = wotaHttp->getStreamPtr();
    if (!stream) { abortWifiOta("STREAM LOST"); return; }

    static uint8_t buf[WOTA_READ_CHUNK];
    uint32_t budget = WOTA_BYTES_PER_LOOP;

    while (budget > 0 && wotaGot < wotaTotal) {
        size_t avail = stream->available();
        if (avail == 0) break;
        size_t want = avail;
        if (want > sizeof(buf))            want = sizeof(buf);
        if (want > budget)                 want = budget;
        if (want > wotaTotal - wotaGot)    want = wotaTotal - wotaGot;

        int n = stream->readBytes(buf, want);
        if (n <= 0) break;
        if (Update.write(buf, n) != (size_t)n) { abortWifiOta(Update.errorString()); return; }
        mbedtls_sha256_update(&wotaSha, buf, (size_t)n);
        wotaLastData = millis();
        wotaGot += n;
        budget  -= n;
    }

    const int pct = wotaTotal ? (int)((uint64_t)wotaGot * 100 / wotaTotal) : 0;
    if (wotaLastPct < 0 || pct / 5 > wotaLastPct / 5 || millis()-wotaLastReport >= 10000UL) {
        wotaLastReport = millis();
        wotaLastPct = pct;
        notifyPhone("SYS_WOTA:" + String(pct));
    }

    if (wotaGot >= wotaTotal) {
        String got = wotaShaHex();
        if (wotaExpectSha.length() && got != wotaExpectSha) {
            // Not the image that was published. Nothing is switched.
            abortWifiOta("IMAGE DOES NOT MATCH THE PUBLISHED ONE");
            return;
        }
        if (!Update.end(true)) {
            String why = Update.errorString();
            wotaCleanup();
            notifyPhone("SYS_WOTA_ERR:" + why);
            return;
        }
        wotaCleanup();
        notifyPhone("SYS_WOTA_STATE:verified, restarting");
        delay(BLE_NOTIFY_GAP_MS);
        notifyPhone("SYS_WOTA_DONE");
        // Long enough for the notification to leave before the reset. The app
        // no longer depends on it - it checks the version after reconnecting -
        // but a clean "done" is still the better experience.
        delay(1000);
        ESP.restart();
        return;
    }

    // The connection died mid-file: stop rather than wait forever.
    if (!wotaHttp->connected() && wotaGot < wotaTotal) {
        abortWifiOta("CONNECTION LOST");
        return;
    }
    if (millis()-wotaLastData >= 45000UL) {
        abortWifiOta("WIFI STALLED");
        return;
    }
    if (millis() - wotaStarted > WOTA_TOTAL_TIMEOUT_MS) {
        abortWifiOta("TOOK TOO LONG");
    }
}

bool wifiOtaBusy() { return wotaState != WOTA_IDLE; }
