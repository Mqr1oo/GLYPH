void acquireSD() { 
    digitalWrite(EDP_CS, HIGH); 
    delay(1); 
}

long long getKmlTimestamp(String fname) {
    String nameLower = fname;
    nameLower.toLowerCase();
    int start = nameLower.indexOf("route_");
    if (start < 0 || fname.length() < (start + 22)) return 0; 
    start += 6; 
    long long d   = fname.substring(start + 0,  start + 2).toInt();  
    long long m   = fname.substring(start + 3,  start + 5).toInt();  
    long long y   = fname.substring(start + 6,  start + 10).toInt(); 
    long long h   = fname.substring(start + 11, start + 13).toInt(); 
    long long min = fname.substring(start + 14, start + 16).toInt(); 
    return (y * 100000000LL) + (m * 1000000LL) + (d * 10000LL) + (h * 100) + min;
}

// The route sent from the phone into GLYPH's own flash: no card needed, and
// it survives sleep, restarts and firmware updates (the "spiffs" partition,
// as LittleFS, which no update writes). One at a time, in /route.kml; its
// name is kept in prefs "kmlmem", and as an overlay it is "mem:<name>.kml".
static const char *MEM_ROUTE_PATH = "/route.kml";

bool routeFlashReady() {
    static int8_t state = -1;
    // Formatted on first use: a new device, or one flashed whole.
    if (state < 0) state = LittleFS.begin(true, "/lfs", 4, "spiffs") ? 1 : 0;
    return state == 1;
}

bool isMemRoute(const String &overlay) { return overlay.startsWith("mem:"); }

// That route as a file, for CMD_GET "mem:<name>": the phone fetches it after a
// reconnect to draw the route GLYPH is following.
File openMemRoute() {
    if (!routeFlashReady() || !LittleFS.exists(MEM_ROUTE_PATH)) return File();
    return LittleFS.open(MEM_ROUTE_PATH, "r");
}

// ---------------------------------------------------------------------------
// Relief: the contour lines the app makes for a route's area and sends right
// after the route (format in glyph_map_core.h). One area at a time, in flash
// beside the route, held in RAM only while it can be drawn. A new route
// removes it: the old relief belongs to somewhere else.
// ---------------------------------------------------------------------------
#include "glyph_map_core.h"

static const char *TERRAIN_PATH = "/terrain.glc";
static uint8_t *terrainBuf = nullptr;
static size_t   terrainLen = 0;
static GlcBox   terrainBox;
static bool     terrainTried = false;   // read once per boot or per new file

void forgetTerrain(bool removeFile) {
    if (terrainBuf) free(terrainBuf);
    terrainBuf = nullptr;
    terrainLen = 0;
    terrainTried = false;
    if (removeFile && routeFlashReady()) LittleFS.remove(TERRAIN_PATH);
}

static void loadTerrain() {
    terrainTried = true;
    if (!routeFlashReady() || !LittleFS.exists(TERRAIN_PATH)) return;
    File f = LittleFS.open(TERRAIN_PATH, "r");
    if (!f) return;
    const size_t n = f.size();
    uint8_t *buf = (n > 0 && n <= TERRAIN_MAX_BYTES) ? (uint8_t *)malloc(n) : nullptr;
    const size_t got = buf ? f.read(buf, n) : 0;
    f.close();
    int lines = 0, points = 0;
    if (!buf || got != n || !glcValidate(buf, n, terrainBox, lines, points)) {
        if (buf) free(buf);
        return;
    }
    terrainBuf = buf;
    terrainLen = n;
}

// Separate SD layer, cached once per card. Never overwrite the flash relief.
static uint8_t *roadBuf = nullptr;
static size_t roadLen = 0;
static GlcBox roadBox;
static bool roadTried = false;

bool sdMapBounds(double &south, double &west, double &north, double &east) {
    if (!sdDetected) return false;
    if (!roadTried) {
        roadTried = true;
        acquireSD();
        File f = SD.open("/map.glc", FILE_READ);
        if (!f) return false;
        size_t n = f.size();
        uint8_t *buf = n && n <= TERRAIN_MAX_BYTES ? (uint8_t*)malloc(n) : nullptr;
        int lines, points;
        bool ok = buf && f.read(buf,n)==n && glcValidate(buf,n,roadBox,lines,points) && lines;
        f.close();
        if (!ok) { free(buf); return false; }
        roadBuf = buf;
        roadLen = n;
    }
    if (!roadBuf) return false;
    south = roadBox.south; west = roadBox.west;
    north = roadBox.north; east = roadBox.east;
    return true;
}

// Dotted contours, every fifth (the index contours) denser so it reads
// darker, with its height written on it the way a paper map has it.
// Returns true when any of it landed inside the w x h map area.
bool drawTerrain(double centerLat, double centerLon, double scale, double cosLat,
                 int cx, int cy, int w, int h, bool roads) {
    if (!roads && !terrainTried) loadTerrain();
    const auto *layer = roads ? roadBuf : terrainBuf;
    if (!layer) return false;
    const GlcBox &terrainBox = roads ? roadBox : ::terrainBox;

    const double kx = scale * cosLat;
    // The whole area off screen: nothing to walk through.
    const double left   = cx + (terrainBox.west  - centerLon) * kx;
    const double right  = cx + (terrainBox.east  - centerLon) * kx;
    const double top    = cy - (terrainBox.north - centerLat) * scale;
    const double bottom = cy - (terrainBox.south - centerLat) * scale;
    if (right < 0 || left >= w || bottom < 0 || top >= h) return false;

    // Where a height may be written: clear of the edges, the header and the
    // altitude (top) and the scale and distance (bottom).
    const int lx0 = 12, lx1 = w - 12, ly0 = 40, ly1 = h - 16;
    struct Label { int16_t x, y, elev; };
    static const int MAX_LABELS = 8;
    Label labels[MAX_LABELS];
    int nLabels = 0;

    bool any = false;
    auto plot = [&](int x, int y) { display.drawPixel(x, y, GxEPD_BLACK); };
    auto project = [&](const uint8_t *pts, int i, float &x, float &y) {
        double lat, lon;
        glcPointLatLon(terrainBox, pts, i, lat, lon);
        x = (float)(cx + (lon - centerLon) * kx);
        y = (float)(cy - (lat - centerLat) * scale);
    };
    glcForEachLine(layer, roads ? roadLen : terrainLen, [&](uint8_t flags, int16_t elev, const uint8_t *pts, int n) {
        const bool index = !roads && (flags & GLC_INDEX);
        // two pixels in three for an index contour, one in three for the rest
        const int on = roads ? (flags == 2 ? 3 : flags == 3 ? 7 : 1) : index ? 2 : 1;
        const int off = roads ? (flags == 1 ? 0 : 2) : index ? 1 : 2;
        int phase = 0;
        float px, py;
        project(pts, 0, px, py);
        for (int i = 1; i < n; i++) {
            float qx, qy;
            project(pts, i, qx, qy);
            float x0 = px, y0 = py, x1 = qx, y1 = qy;
            if (glyphClipSegment(x0, y0, x1, y1, 0, 0, (float)(w - 1), (float)(h - 1))) {
                phase = glyphPatternLine(lroundf(x0), lroundf(y0), lroundf(x1), lroundf(y1),
                                         on, off, phase, plot);
                any = true;
            }
            px = qx; py = qy;
        }

        // Its height: at the middle of the part on screen, apart from the others.
        if (!index || nLabels >= MAX_LABELS) return;
        auto writable = [&](float x, float y) { return x >= lx0 && x <= lx1 && y >= ly0 && y <= ly1; };
        int inside = 0;
        for (int i = 0; i < n; i++) { float x, y; project(pts, i, x, y); if (writable(x, y)) inside++; }
        if (inside < 3) return;
        int k = inside / 2;
        for (int i = 0; i < n; i++) {
            float x, y;
            project(pts, i, x, y);
            if (!writable(x, y) || k-- > 0) continue;
            for (int j = 0; j < nLabels; j++) {
                if (abs(labels[j].x - (int)x) < 34 && abs(labels[j].y - (int)y) < 14) return;
            }
            labels[nLabels++] = { (int16_t)x, (int16_t)y, elev };
            return;
        }
    });

    u8g2Fonts.setFont(u8g2_font_5x7_tr);
    u8g2Fonts.setForegroundColor(GxEPD_BLACK);
    u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
    for (int j = 0; j < nLabels; j++) {
        char t[8];
        snprintf(t, sizeof(t), "%d", (int)labels[j].elev);
        const int tw = u8g2Fonts.getUTF8Width(t);
        const int x = labels[j].x - tw / 2;
        display.fillRect(x - 2, labels[j].y - 5, tw + 4, 10, GxEPD_WHITE);
        u8g2Fonts.setCursor(x, labels[j].y + 3);
        u8g2Fonts.print(t);
    }
    return any;
}

// "Brasov - Sinaia" for "/Brasov_-_Sinaia.kml" and for "mem:Brasov_-_Sinaia.kml":
// without ".kml", and the underscores the file name needed are spaces again.
String routeDisplayName(String overlay) {
    if (isMemRoute(overlay)) overlay = overlay.substring(4);
    if (overlay.startsWith("/")) overlay = overlay.substring(1);
    String lower = overlay; lower.toLowerCase();
    if (lower.endsWith(".kml")) overlay = overlay.substring(0, overlay.length() - 4);
    overlay.replace("_", " ");
    return overlay;
}

void scanKMLFiles() {
    kmlFileCount = 0;
    kmlFiles[kmlFileCount++] = "[ NO OVERLAY ]";
    kmlSelectionIndex = 0;
    if (currentKmlOverlay.length() && kmlCacheValid && kmlCachePointCount > 1)
        kmlFiles[kmlFileCount++] = returningRoute ? "[ FORWARD ]" : "[ RETURN ]";

    // The route in GLYPH's own memory first: it is there with no card too.
    String mem = prefs.getString("kmlmem", "");
    if (mem.length() && routeFlashReady() && LittleFS.exists(MEM_ROUTE_PATH)) {
        kmlFiles[kmlFileCount++] = "mem:" + mem;
    }

    if (!sdDetected) return;
    acquireSD();

    File root = SD.open("/");
    if (!root) return;

    // Planned routes (sent from the phone, or copied onto the card) first, by
    // name; recorded tracks after them, newest first. Both lists are bounded
    // while the card is read. The old limit was simply the first twelve files
    // the card returned, so on a card with many old tracks a route sent from
    // the phone could arrive and never appear in the list.
    const int cap = MAX_KML_FILES - kmlFileCount;
    String planned[MAX_KML_FILES];
    String recorded[MAX_KML_FILES];
    long long recTs[MAX_KML_FILES];
    int nPlanned = 0, nRec = 0;

    root.rewindDirectory();
    while (true) {
        File file = root.openNextFile();
        if (!file) break;
        if (!file.isDirectory()) {
            String fname = String(file.name());
            int slash = fname.lastIndexOf('/');
            if (slash >= 0) fname = fname.substring(slash + 1);
            String lower = fname;
            lower.toLowerCase();
            if (lower.endsWith(".kml") && !fname.startsWith(".")) {
                if (lower.startsWith("route_")) {
                    long long ts = getKmlTimestamp(fname);
                    int pos = nRec;
                    while (pos > 0 && recTs[pos - 1] < ts) pos--;
                    if (pos < cap) {
                        int last = (nRec < cap) ? nRec : cap - 1;
                        for (int q = last; q > pos; q--) {
                            recorded[q] = recorded[q - 1];
                            recTs[q] = recTs[q - 1];
                        }
                        recorded[pos] = fname;
                        recTs[pos] = ts;
                        if (nRec < cap) nRec++;
                    }
                } else if (nPlanned < cap) {
                    planned[nPlanned++] = fname;
                }
            }
        }
        file.close();
    }
    root.close();

    for (int i = 1; i < nPlanned; i++) {
        String tmp = planned[i];
        String tl = tmp; tl.toLowerCase();
        int j = i - 1;
        while (j >= 0) {
            String jl = planned[j]; jl.toLowerCase();
            if (jl <= tl) break;
            planned[j + 1] = planned[j];
            j--;
        }
        planned[j + 1] = tmp;
    }

    for (int i = 0; i < nPlanned && kmlFileCount < MAX_KML_FILES; i++) kmlFiles[kmlFileCount++] = planned[i];
    for (int i = 0; i < nRec && kmlFileCount < MAX_KML_FILES; i++) kmlFiles[kmlFileCount++] = recorded[i];
}

#include "glyph_kml_parser.h"

// The parser template is separate so it can also run on a PC. See test/.
static void forEachKmlPoint(String path, KmlPointFn onPoint) {
    if (path == "" || path == "[ NO OVERLAY ]") return;

    if (isMemRoute(path)) {
        if (!routeFlashReady()) return;
        File f = LittleFS.open(MEM_ROUTE_PATH, "r");
        if (!f) return;
        parseKmlStream(f, onPoint);
        f.close();
        return;
    }
    if (!sdDetected) return;

    acquireSD();
    if (!path.startsWith("/")) path = "/" + path;
    path.replace("//", "/");

    File f = SD.open(path);
    if (!f) return;

    parseKmlStream(f, onPoint);
    f.close();
}

// Overlay held in RAM: the file is read once, at selection. Drawing must not
// touch the card, or every map redraw costs seconds on a long route.
KmlPoint kmlCachePoints[MAX_KML_CACHE_POINTS];


void loadKMLCache() {
    resetMapAudit();
    kmlCacheMinLat = 90;
    kmlCacheMaxLat = -90;
    kmlCacheMinLon = 180;
    kmlCacheMaxLon = -180;
    kmlCacheDistance = 0.0;
    kmlCacheValid = false;
    kmlCachePointCount = 0;
    returningRoute = routeBreaks = false;
    kmlCacheFor = currentKmlOverlay;

    float prevLat = -999, prevLon = -999;

    // A route can have more points than fit. Instead of cutting it short, thin
    // it: when the buffer fills, keep every second point and double the stride.
    int stride = 1;
    int seen   = 0;

    forEachKmlPoint(currentKmlOverlay, [&](float lat, float lon, bool newSegment) {
        if (lat < kmlCacheMinLat) kmlCacheMinLat = lat;
        if (lat > kmlCacheMaxLat) kmlCacheMaxLat = lat;
        if (lon < kmlCacheMinLon) kmlCacheMinLon = lon;
        if (lon > kmlCacheMaxLon) kmlCacheMaxLon = lon;

        if (newSegment) { prevLat = -999; prevLon = -999; }

        if (prevLat != -999 && prevLon != -999) {
            float legDist = calculateDistance(prevLat, prevLon, lat, lon);
            // A jump over 50 km between points is corrupt data, not travel.
            if (legDist < 50.0) kmlCacheDistance += legDist;
            else newSegment = true;
        }
        prevLat = lat;
        prevLon = lon;

        // Segment starts are always kept, or separate tracks get joined by a line.
        if (newSegment && kmlCachePointCount) routeBreaks = true;
        bool mustKeep = newSegment;

        if (!mustKeep && (seen % stride) != 0) { seen++; return; }
        seen++;

        if (kmlCachePointCount >= MAX_KML_CACHE_POINTS) {
            int kept = 0;
            for (int i = 0; i < kmlCachePointCount; i++) {
                if (i % 2 == 0 || kmlCachePoints[i].newSegment) {
                    kmlCachePoints[kept++] = kmlCachePoints[i];
                }
            }
            kmlCachePointCount = kept;
            stride *= 2;

            if (kmlCachePointCount >= MAX_KML_CACHE_POINTS) return; // buffer full of segment starts
        }

        kmlCachePoints[kmlCachePointCount].lat = lat;
        kmlCachePoints[kmlCachePointCount].lon = lon;
        kmlCachePoints[kmlCachePointCount].newSegment = newSegment;
        kmlCachePointCount++;
    });

    if (kmlCacheMinLat != 90 && kmlCacheMaxLat != -90) {
        kmlCacheValid = true;
    }
}

// The route in three passes over the map area (w x h): a white edge first, so
// the contour dots stand clear of it, then the part already walked solid and
// thick (points up to walkedTo; -1 for none) and the part ahead dashed.
void drawKMLOverlay(double centerLat, double centerLon, float scale,
                    float cosLat, int cx, int cy, int walkedTo, int w, int h) {
    if (!kmlCacheValid || kmlCachePointCount == 0) return;

    for (int pass = 0; pass < 3; pass++) {
        // pass 0: the white edge, 1: walked, 2: ahead
        const int size = pass == 0 ? 4 : pass == 1 ? 3 : 2;
        const uint16_t color = pass == 0 ? GxEPD_WHITE : GxEPD_BLACK;
        const int on = pass == 2 ? 6 : 1, off = pass == 2 ? 4 : 0;
        const int lo = -(size - 1) / 2;
        auto plot = [&](int x, int y) { display.fillRect(x + lo, y + lo, size, size, color); };

        int phase = 0;
        float px = 0, py = 0;
        for (int i = 0; i < kmlCachePointCount; i++) {
            const float qx = (float)(cx + (kmlCachePoints[i].lon - centerLon) * scale * cosLat);
            const float qy = (float)(cy - (kmlCachePoints[i].lat - centerLat) * scale);
            const bool walked = i <= walkedTo;
            const bool mine = pass == 0 || (pass == 1 ? walked : !walked);
            if (i > 0 && !kmlCachePoints[i].newSegment && mine) {
                float x0 = px, y0 = py, x1 = qx, y1 = qy;
                if (glyphClipSegment(x0, y0, x1, y1, -4, -4, (float)(w + 3), (float)(h + 3))) {
                    phase = glyphPatternLine(lroundf(x0), lroundf(y0), lroundf(x1), lroundf(y1),
                                             on, off, phase, plot);
                    // the last pixel of a segment is the next one's first
                    if (i == kmlCachePointCount - 1 || kmlCachePoints[i + 1].newSegment)
                        plot(lroundf(x1), lroundf(y1));
                }
            }
            px = qx; py = qy;
        }
    }

    // Start and finish: a ring where the route begins, a block where it ends,
    // so the direction of a route is clear on the map.
    auto toScreen = [&](int i, int &x, int &y) {
        long px = cx + (kmlCachePoints[i].lon - centerLon) * scale * cosLat;
        long py = cy - (kmlCachePoints[i].lat - centerLat) * scale;
        x = (int)constrain(px, -30000L, 30000L);
        y = (int)constrain(py, -30000L, 30000L);
    };
    int sx, sy, ex, ey;
    toScreen(0, sx, sy);
    toScreen(kmlCachePointCount - 1, ex, ey);
    display.fillRect(ex - 3, ey - 3, 7, 7, GxEPD_BLACK);
    display.fillCircle(sx, sy, 4, GxEPD_WHITE);
    display.drawCircle(sx, sy, 4, GxEPD_BLACK);
    display.drawCircle(sx, sy, 3, GxEPD_BLACK);
}

// Where a position stands against the loaded route: distance to the nearest
// route point, and how much route is left from there to the end.
// The route point nearest to a position, and how far it is; -1 with no route.
int routeNearestIndex(double lat, double lon, double &distKm) {
    distKm = 1e9;
    if (!kmlCacheValid || kmlCachePointCount < 2) return -1;
    int best = -1;
    for (int i = 0; i < kmlCachePointCount; i++) {
        double dd = calculateDistance(lat, lon, kmlCachePoints[i].lat, kmlCachePoints[i].lon);
        if (dd < distKm) { distKm = dd; best = i; }
    }
    return best;
}

bool routeProgress(double lat, double lon, double &offKm, double &leftKm) {
    double bestD;
    const int best = routeNearestIndex(lat, lon, bestD);
    if (best < 0) return false;
    double left = 0;
    for (int i = best + 1; i < kmlCachePointCount; i++) {
        if (kmlCachePoints[i].newSegment) {
            if (returningRoute) break;
            continue;
        }
        double leg = calculateDistance(kmlCachePoints[i - 1].lat, kmlCachePoints[i - 1].lon,
                                       kmlCachePoints[i].lat, kmlCachePoints[i].lon);
        if (leg < 50.0) left += leg;
    }
    offKm = bestD;
    leftKm = left;
    return true;
}

// The whole length of the loaded route, worked out once per route.
double routeTotalKm() {
    static String totalFor = "";
    static double total = 0;
    if (totalFor == kmlCacheFor && totalFor.length()) return total;
    total = 0;
    for (int i = 1; i < kmlCachePointCount; i++) {
        if (kmlCachePoints[i].newSegment) continue;
        double leg = calculateDistance(kmlCachePoints[i - 1].lat, kmlCachePoints[i - 1].lon,
                                       kmlCachePoints[i].lat, kmlCachePoints[i].lon);
        if (leg < 50.0) total += leg;      // the same rule as routeProgress()
    }
    totalFor = kmlCacheFor;
    return total;
}

// "Cancel route" on the phone: GLYPH stops following the route and takes it
// off the map. The one in its own memory goes too, with its relief, so the
// next route starts clean; a route on the card stays on the card.
void flipRoute() {
    if (!kmlCacheValid || !currentKmlOverlay.length() || kmlCachePointCount < 2) return;
    resetMapAudit();
    reverseTrail(kmlCachePoints,kmlCachePointCount);
    returningRoute = !returningRoute;
    requestUIUpdate = fullRefreshNeeded = true;
}

void clearActiveRoute() {
    returningRoute = false;
    if (isMemRoute(currentKmlOverlay) && routeFlashReady()) {
        LittleFS.remove(MEM_ROUTE_PATH);
        prefs.remove("kmlmem");
    }
    forgetTerrain(true);
    currentKmlOverlay = "";
    kmlCacheFor = "";
    kmlCacheValid = false;
    prefs.remove("kml");
    scanKMLFiles();
    kmlSelectionIndex = 0;
    if (currentState == PAGE_MAP) { fullRefreshNeeded = true; requestUIUpdate = true; }
    else if (currentState == PAGE_KML_LIST) requestUIUpdate = true;
}

void logSystemData(String sysLog) {
    if (!sdDetected) return;
    acquireSD(); 
    String dateStr = formatLocalDateFile();
    String timeStr = formatLocalTimeSec();
    int batPct = getBatteryPercent();

    String csvPath = "/sys_" + dateStr + ".csv";
    bool isNewFile = !SD.exists(csvPath); 

    File f = SD.open(csvPath, FILE_APPEND);
    if (f) {
        if (isNewFile) {
            f.println("Date,Time,Latitude,Longitude,Temp(C),Humidity(%),Accel_X(m/s2),Accel_Y(m/s2),Accel_Z(m/s2),Speed(km/h),Heading(deg),Battery(%),Log_System");
        }
    
        double cLat, cLon;
        getGpsPosition(cLat, cLon);
        f.printf("%s,%s,%.7f,%.7f,%.1f,%.1f,%.2f,%.2f,%.2f,%.1f,%.1f,%d,%s\n",
            dateStr.c_str(), timeStr.c_str(), cLat, cLon, currentTemp, currentHum,
            currentAx, currentAy, currentAz, currentSpeed, currentHeading, batPct, sysLog.c_str());
        f.flush(); 
        f.close();
    }
}

void logGPS(double lat, double lon, float alt) {
    if (lastAccuracy > GPS_MAX_ACCURACY_M) return;
    if (isRecording) {
        const uint32_t now = millis();
        if (trackSampleAt && now-trackSampleAt > 120000UL) trackGap = true;
        trackSampleAt = now;
    }

    if (lastLoggedLat != 0.0 && lastLoggedLon != 0.0) { 
        double dKm = calculateDistance(lastLoggedLat, lastLoggedLon, lat, lon);
        double dMeters = dKm * 1000.0;
        
        bool imuMoving = (millis() - lastPhysicalMovement < GPS_IMU_MOVING_WINDOW_MS);

        if (imuMoving) {
            if (dMeters < GPS_MOVING_MIN_STEP_M) return;
        } else {
            // Without IMU-confirmed movement the threshold is much larger, or
            // GPS drift gets logged as walking.
            if (dMeters < GPS_STATIC_MIN_STEP_M) return;
        }
        
        if (isRecording) {
            if (dKm > .25) trackGap = true;
            if (!trackGap) sessionTotalDistance += dKm;
        }
        // No redraw from here: every logged step redrew whatever page was
        // up (a menu, a book). loop() redraws the pages that show position.
    }
    
    lastLoggedLat = lat; 
    lastLoggedLon = lon;

    // The trail on the map is the recording's: nothing is kept between
    // sessions (inputs_utils.ino clears it when a recording starts).
    if (isRecording) {
        if (breadcrumbIdx >= MAX_BREADCRUMBS) {
            for (size_t i=0; i<sizeof(trailBreak); ++i)
                trailBreak[i] = (trailBreak[i] >> 1) |
                    (i+1 < sizeof(trailBreak) ? (trailBreak[i+1] << 7) : 0);
        }
        int j = breadcrumbIdx < MAX_BREADCRUMBS ? breadcrumbIdx : MAX_BREADCRUMBS-1;
        const uint8_t mask = 1u << (j%8);
        if (trackGap) trailBreak[j/8] |= mask;
        else trailBreak[j/8] &= ~mask;
        sdGapPending |= trackGap;
        trackGap = false;
    }
    if (!isRecording) {
        // nothing to keep
    } else if (breadcrumbIdx < MAX_BREADCRUMBS) {
        breadcrumbs[breadcrumbIdx++] = {(float)lat, (float)lon};
    } else {
        for (int i = 1; i < MAX_BREADCRUMBS; i++) {
            breadcrumbs[i-1] = breadcrumbs[i];
        }
        breadcrumbs[MAX_BREADCRUMBS - 1] = {(float)lat, (float)lon};
    }

    if (isRecording && sdDetected && strlen(currentRecordDate) > 0) {
        acquireSD(); 
        String kmlPath = "/route_" + String(currentRecordDate) + ".kml";
        File f = SD.open(kmlPath, "r+"); 
        if (f) { 
            String footer = "</coordinates>";
            long fileSize = f.size();
            long searchPos = (fileSize > 256) ? fileSize - 256 : 0;
            f.seek(searchPos);
            
            String tail = "";
            while(f.available()) tail += (char)f.read();
            
            int tagIdx = tail.lastIndexOf(footer);
            if (tagIdx != -1) {
                f.seek(searchPos + tagIdx);
                if (sdGapPending) {
                    f.print("</coordinates></LineString></Placemark>\n<Placemark><LineString><coordinates>\n");
                    sdGapPending = false;
                }
                f.print(String(lon, 7) + "," + String(lat, 7) + "," + String(alt, 1) + "\n"); 
                f.print(KML_CLOSING); 
            }
            f.close(); 
        }
    }
}

void logLoraMessage(String msg, bool isEncrypted) {
    if (!sdDetected) return; 
    acquireSD();
    String dateStr = formatLocalDateFile();
    String path = isEncrypted ? "/sec_" + dateStr + ".txt" : "/pub_" + dateStr + ".txt";
    File f = SD.open(path, FILE_APPEND); 
    if (f) { 
        f.println(msg); 
        f.flush(); 
        f.close(); 
    }
}

void checkSDHotplug() {
    acquireSD();
    if (sdDetected) { 
        File root = SD.open("/"); 
        if (root) { 
            root.close(); 
        } else { 
            free(roadBuf);
            roadBuf = nullptr;
            roadTried = false;
            SD.end(); 
            sdDetected = false; 
            return; 
        } 
    }
    if (!sdDetected) { 
        if (SD.begin(SDCARD_CS, SDSPI, 2000000)) {
            sdDetected = true;
        }
    }
}