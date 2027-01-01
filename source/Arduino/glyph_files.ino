//file name:glyph_files.ino
//
// SD card access from the phone: listing, download, upload, OTA.
//
// Download is a state machine serviced from loop(), not a loop that runs to
// completion. A route KML is tens of kilobytes and a BLE notification carries
// about 180 bytes; sending hundreds of notifications in one pass would block
// loop() for seconds, freezing the buttons and tripping the watchdog. Each
// pass sends a few chunks and returns. Payloads are base64 because the phone
// protocol is line based.

#include "mbedtls/base64.h"

static File     xferFile;
static bool     xferActive = false;
static uint32_t xferSent   = 0;
static uint32_t xferTotal  = 0;
static String   xferName   = "";

// The name comes from the phone. It must not escape the card root; the one
// folder it may name is books/, where the reader looks.
static bool isBookPath(const String &name) { return name.startsWith("books/"); }

static bool isSafeFileName(const String &fullName) {
    String name = isBookPath(fullName) ? fullName.substring(6) : fullName;
    if (name.length() == 0 || name.length() > 64) return false;
    if (name.indexOf("..") >= 0) return false;
    for (size_t i = 0; i < name.length(); i++) {
        char c = name[i];
        if (c == '/' || c == '\\' || c < 32) return false;
    }
    return true;
}

void abortFileTransfer(const char *reason) {
    if (xferFile) xferFile.close();
    xferActive = false;
    xferName = "";
    if (reason) notifyPhone(String("SYS_FILE_ERR:") + reason);
}

void sendSDListing() {
    if (!sdDetected) { notifyPhone("SYS_LS_ERR:NO CARD"); return; }

    acquireSD();
    File root = SD.open("/");
    if (!root) { notifyPhone("SYS_LS_ERR:CANNOT OPEN"); return; }

    notifyPhone("SYS_LS_BEGIN"); delay(BLE_NOTIFY_GAP_MS);

    int sent = 0;
    root.rewindDirectory();
    while (sent < SD_LIST_MAX_FILES) {
        File f = root.openNextFile();
        if (!f) break;
        if (!f.isDirectory()) {
            String line = "SYS_LS:" + String(f.name()) + "|" + String((uint32_t)f.size());
            notifyPhone(line);
            delay(BLE_NOTIFY_GAP_MS);
            sent++;
        }
        f.close();
    }
    root.close();

    // Books, listed with their folder so the phone can tell them apart.
    File books = SD.open(BOOKS_DIR);
    if (books && books.isDirectory()) {
        while (sent < SD_LIST_MAX_FILES) {
            File f = books.openNextFile();
            if (!f) break;
            String name = String(f.name());
            int slash = name.lastIndexOf('/');
            if (slash >= 0) name = name.substring(slash + 1);
            if (!f.isDirectory() && !name.startsWith(".")) {
                notifyPhone("SYS_LS:books/" + name + "|" + String((uint32_t)f.size()));
                delay(BLE_NOTIFY_GAP_MS);
                sent++;
            }
            f.close();
        }
    }
    if (books) books.close();

    notifyPhone("SYS_LS_END");
}

void startFileTransfer(const String &rawName) {
    if (xferActive) { abortFileTransfer("BUSY"); }

    if (isMemRoute(rawName)) {
        // "mem:<name>": the route in GLYPH's own memory, no card needed.
        xferFile = openMemRoute();
    } else {
        if (!sdDetected)            { notifyPhone("SYS_FILE_ERR:NO CARD");  return; }
        if (!isSafeFileName(rawName)) { notifyPhone("SYS_FILE_ERR:BAD NAME"); return; }
        acquireSD();
        xferFile = SD.open("/" + rawName, FILE_READ);
    }
    if (!xferFile) { notifyPhone("SYS_FILE_ERR:NOT FOUND"); return; }

    xferTotal = (uint32_t)xferFile.size();
    xferSent  = 0;
    xferName  = rawName;
    xferActive = true;

    notifyPhone("SYS_FILE_BEGIN:" + rawName + "|" + String(xferTotal));
}

void serviceFileTransfer() {
    if (!xferActive) return;

    if (!deviceConnected) { abortFileTransfer(NULL); return; }

    for (int i = 0; i < SD_XFER_CHUNKS_PER_LOOP; i++) {
        if (!xferFile || !xferFile.available()) {
            xferFile.close();
            xferActive = false;
            xferName = "";
            notifyPhone("SYS_FILE_END");
            return;
        }

        acquireSD();
        uint8_t raw[SD_XFER_CHUNK_BYTES];
        int n = xferFile.read(raw, SD_XFER_CHUNK_BYTES);
        if (n <= 0) {
            xferFile.close();
            xferActive = false;
            xferName = "";
            notifyPhone("SYS_FILE_END");
            return;
        }

        // base64 grows the data by a third, plus the string terminator.
        unsigned char b64[((SD_XFER_CHUNK_BYTES + 2) / 3) * 4 + 4];
        size_t written = 0;
        if (mbedtls_base64_encode(b64, sizeof(b64), &written,
                                  raw, (size_t)n) != 0) {
            abortFileTransfer("ENCODE");
            return;
        }
        b64[written] = '\0';

        xferSent += n;
        notifyPhone(String("SYS_FILE_DATA:") + (const char*)b64);
        delay(BLE_NOTIFY_GAP_MS);
    }
}

bool fileTransferBusy() { return xferActive; }

// Upload: every chunk is acknowledged before the phone sends the next one. The
// BLE receive queue has only a few slots (bleRxQueue); in a burst chunks would
// overwrite another before loop() reads it and the file would be corrupt with
// nothing reporting it. One chunk in flight makes that impossible.

static File     upFile;
static bool     upActive   = false;
static uint32_t upExpected = 0;
static uint32_t upGot      = 0;
static String   upName     = "";

// Where an upload goes. CMD_PUT:<name>|<size> (the app before 04.10.26) puts
// a route on the card and shows it; "|mem" puts it in GLYPH's own flash and
// shows it; "|sd" puts it on the card and opens nothing. Old firmware reads
// "1234|mem" as 1234 and does what it always did. A ".glc" file is the
// relief for the route just sent (glyph_map_core.h) and always goes to flash.
// (UploadTarget is in glyph_types.h.)
static UploadTarget upTarget = UP_CARD_SHOW;
static const char *MEM_ROUTE_TMP = "/route.tmp";   // beside MEM_ROUTE_PATH (sd_kml.ino)
static const char *TERRAIN_TMP   = "/terrain.tmp"; // beside TERRAIN_PATH (sd_kml.ino)

static bool uploadToFlash(UploadTarget t) { return t == UP_MEMORY || t == UP_TERRAIN; }
static const char *flashTmpPath(UploadTarget t) { return t == UP_TERRAIN ? TERRAIN_TMP : MEM_ROUTE_TMP; }

void abortUpload(const char *reason) {
    if (upFile) upFile.close();
    // A half written file is worse than none: it lists as valid and opens empty.
    if (upActive && uploadToFlash(upTarget)) LittleFS.remove(flashTmpPath(upTarget));
    else if (upActive && upName.length()) SD.remove("/" + upName);
    upActive = false;
    upName = "";
    if (reason) notifyPhone(String("SYS_PUT_ERR:") + reason);
}

void startUpload(const String &arg) {
    if (upActive) abortUpload(NULL);

    int bar = arg.indexOf('|');
    if (bar <= 0) { notifyPhone("SYS_PUT_ERR:BAD ARGS"); return; }
    String name = arg.substring(0, bar);
    String rest = arg.substring(bar + 1);
    uint32_t size = (uint32_t)rest.toInt();
    int bar2 = rest.indexOf('|');
    String mode = bar2 >= 0 ? rest.substring(bar2 + 1) : "";
    String lower = name; lower.toLowerCase();
    const bool route = lower.endsWith(".kml") && !isBookPath(name);
    const bool relief = lower.endsWith(".glc") && !isBookPath(name);
    UploadTarget target = relief ? UP_TERRAIN
                        : (route && mode == "mem") ? UP_MEMORY
                        : (route && mode == "sd")  ? UP_CARD_ONLY : UP_CARD_SHOW;

    if (!isSafeFileName(name))    { notifyPhone("SYS_PUT_ERR:BAD NAME"); return; }
    const uint32_t limit = target == UP_MEMORY  ? ROUTE_MEM_MAX_BYTES
                         : target == UP_TERRAIN ? TERRAIN_MAX_BYTES
                         : isBookPath(name)     ? SD_BOOK_MAX_BYTES : SD_UPLOAD_MAX_BYTES;
    if (size == 0 || size > limit) {
        notifyPhone("SYS_PUT_ERR:TOO BIG"); return;
    }

    if (uploadToFlash(target)) {
        // Written beside the file there now, which stays until this one is whole.
        if (!routeFlashReady()) { notifyPhone("SYS_PUT_ERR:NO MEMORY"); return; }
        upFile = LittleFS.open(flashTmpPath(target), "w");
    } else {
        if (!sdDetected) { notifyPhone("SYS_PUT_ERR:NO CARD"); return; }
        acquireSD();
        if (isBookPath(name) && !SD.exists(BOOKS_DIR)) SD.mkdir(BOOKS_DIR);
        // "w" truncates: re-uploading a route replaces it instead of appending.
        upFile = SD.open("/" + name, FILE_WRITE);
    }
    if (!upFile) { notifyPhone("SYS_PUT_ERR:CANNOT WRITE"); return; }

    upTarget = target;
    upExpected = size;
    upGot = 0;
    upName = name;
    upActive = true;
    notifyPhone("SYS_PUT_READY");
}

void uploadChunk(const String &b64) {
    if (!upActive) { notifyPhone("SYS_PUT_ERR:NOT STARTED"); return; }

    unsigned char raw[SD_UPLOAD_CHUNK_BYTES + 8];
    size_t written = 0;
    if (mbedtls_base64_decode(raw, sizeof(raw), &written,
                              (const unsigned char*)b64.c_str(), b64.length()) != 0) {
        abortUpload("DECODE");
        return;
    }

    if (!uploadToFlash(upTarget)) acquireSD();
    if (upFile.write(raw, written) != written) { abortUpload("WRITE"); return; }
    upGot += written;

    if (upGot > upExpected) { abortUpload("OVERRUN"); return; }

    notifyPhone("SYS_PUT_ACK:" + String(upGot));
}

void finishUpload() {
    if (!upActive) { notifyPhone("SYS_PUT_ERR:NOT STARTED"); return; }

    upFile.flush();
    upFile.close();

    if (upGot != upExpected) {
        // Something was lost. No file is better than a truncated one.
        if (uploadToFlash(upTarget)) LittleFS.remove(flashTmpPath(upTarget));
        else SD.remove("/" + upName);
        upActive = false;
        notifyPhone("SYS_PUT_ERR:SHORT");
        return;
    }

    String name = upName;
    upActive = false;
    upName = "";

    if (uploadToFlash(upTarget)) {
        // The whole new file is in; only now does it replace the old one.
        const char *path = upTarget == UP_TERRAIN ? "/terrain.glc" : "/route.kml";
        LittleFS.remove(path);
        if (!LittleFS.rename(flashTmpPath(upTarget), path)) {
            LittleFS.remove(flashTmpPath(upTarget));
            notifyPhone("SYS_PUT_ERR:CANNOT WRITE");
            return;
        }
    }

    // Answer FIRST. Re-reading the card and parsing a few thousand KML points
    // takes seconds; the phone gives up after nine and reported a route that
    // had arrived intact as a failed upload.
    notifyPhone("SYS_PUT_DONE:" + name);

    if (upTarget == UP_TERRAIN) {
        // Read again on the next map draw; the map redraws now if it is open.
        forgetTerrain(false);
        if (currentState == PAGE_MAP) { fullRefreshNeeded = true; requestUIUpdate = true; }
        return;
    }

    if (upTarget == UP_MEMORY) {
        forgetTerrain(true);                 // the relief of the old route's area
        // Shown at once, whole, and it stays the route on the map after sleep
        // or a restart, with or without a card.
        prefs.putString("kmlmem", name);
        currentKmlOverlay = "mem:" + name;
        prefs.putString("kml", currentKmlOverlay);
        scanKMLFiles();
        loadKMLCache();
        mapZoomLevel = ZOOM_ROUTE;
        currentState = PAGE_MAP;
        fullRefreshNeeded = true;
        requestUIUpdate = true;
        return;
    }
    if (upTarget == UP_CARD_ONLY) {
        // Kept on the card for later; the screen stays where it is. A route
        // on the map that was just replaced is read again.
        scanKMLFiles();
        if (currentKmlOverlay == "/" + name) loadKMLCache();
        if (currentState == PAGE_KML_LIST) requestUIUpdate = true;
        return;
    }

    if (isBookPath(name)) {
        // A new copy of a book starts from its first page.
        forgetBookmark(name.substring(6));
        if (currentState == PAGE_BOOK_LIST) { scanBooks(); requestUIUpdate = true; }
        return;
    }

    scanKMLFiles();

    String lower = name; lower.toLowerCase();
    if (lower.endsWith(".kml")) {
        // A route sent from the phone is shown at once, whole, and stays the
        // route on the map after sleep or a restart.
        forgetTerrain(true);
        currentKmlOverlay = "/" + name;
        prefs.putString("kml", currentKmlOverlay);
        loadKMLCache();
        mapZoomLevel = ZOOM_ROUTE;
        currentState = PAGE_MAP;
        fullRefreshNeeded = true;
        requestUIUpdate = true;
    }
}

// Deleting a file from the phone. The track being recorded cannot go.
void removeCardFile(const String &name) {
    if (!sdDetected)           { notifyPhone("SYS_RM_ERR:NO CARD");  return; }
    if (!isSafeFileName(name)) { notifyPhone("SYS_RM_ERR:BAD NAME"); return; }

    const String path = "/" + name;
    if (isRecording && strlen(currentRecordDate) > 0
        && path == "/route_" + String(currentRecordDate) + ".kml") {
        notifyPhone("SYS_RM_ERR:RECORDING");
        return;
    }
    if (xferActive && xferName == name) abortFileTransfer(NULL);

    acquireSD();
    if (!SD.exists(path))  { notifyPhone("SYS_RM_ERR:NOT FOUND"); return; }
    if (!SD.remove(path))  { notifyPhone("SYS_RM_ERR:FAILED");    return; }

    if (currentKmlOverlay == path) {
        currentKmlOverlay = "";
        kmlCacheValid = false;
        prefs.remove("kml");
        if (currentState == PAGE_MAP) requestUIUpdate = true;
    }
    if (isBookPath(name)) {
        forgetBookmark(name.substring(6));
        if (currentState == PAGE_BOOK_LIST) { scanBooks(); bookSelectionIndex = 0; requestUIUpdate = true; }
    }
    notifyPhone("SYS_RM_DONE:" + name);
}

bool uploadBusy() { return upActive; }
