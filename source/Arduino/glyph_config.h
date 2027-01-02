#pragma once

// --- Power and sleep ---

static const unsigned long STANDBY_AFTER_MS = 240000;   // 4 min

// How long after the last IMU-detected motion the device counts as in use.
static const unsigned long MOVEMENT_KEEPALIVE_MS = 30000;

static const unsigned long STANDBY_WAKE_MOVEMENT_MS = 2000;

static const uint32_t DEEP_SLEEP_INTERVAL_MS = 8UL * 60UL * 1000UL;
// Long enough to catch a button held or the device picked up; every
// millisecond of it repeats every 8 minutes of deep sleep.
static const unsigned long WAKE_CHECK_WINDOW_MS = 2000;

// The e-paper buffer is 128 rows (in the rotation used), but the glass shows
// 122 of them. Everything is laid out in these 122: the scale bar, the REC
// pill and the last line of a book page sat in the hidden rows before.
static const int GLASS_H = 122;

static const uint32_t CPU_MHZ_NORMAL  = 80;
static const uint32_t CPU_MHZ_SAVING  = 40;
static const uint32_t CPU_MHZ_STANDBY = 20;

// --- Battery ---
// An 18650 counts as empty around 3.0-3.2 V, but voltage sags hard under load.
// Cutoff at 3.40 V leaves reserve to close files cleanly: an interrupted SD
// write can leave the track truncated or the FAT corrupt.
static const float BATTERY_WARN_V     = 3.55f;   // on-screen warning
static const float BATTERY_CUTOFF_V   = 3.40f;   // controlled shutdown

// Voltage must hold below the threshold this long, so a transmit current spike
// does not shut the device down for nothing.
static const unsigned long BATTERY_CUTOFF_HOLD_MS = 30000;

// After a low-battery shutdown the "battery empty" notice stays on the e-paper,
// which keeps its image with no power. Once the pack reads above this on a
// timer wake (a charger is in, or it has been charged), the notice is
// replaced. Well above the cutoff, so a pack that only rebounds after the
// load is gone does not count as charged.
static const float BATTERY_RECOVER_V  = 3.70f;

// ADC samples averaged. The ESP32 ADC is noisy; one reading can be off 100 mV.
static const int BATTERY_ADC_SAMPLES = 16;

// --- charge detection -------------------------------------------------------
// The board has no charge-status line, so charging is inferred from the
// voltage itself. A pack that is discharging never rises; a charger holds the
// terminal above the cell's true resting voltage, which is why a 40% pack
// reads like 80% while plugged in.
//
// A step up this large between two samples means a cable was just connected.
static const float BATTERY_CHARGE_STEP_V   = 0.08f;

// A slow rise of at least this much over the window below also means charging,
// for the case where the cable was already in at power-on.
static const float BATTERY_CHARGE_TREND_V  = 0.03f;
static const unsigned long BATTERY_TREND_MS = 120000;

// A step down this large means the cable came out; readings are trustworthy
// again after the pack settles.
static const float BATTERY_UNPLUG_STEP_V   = 0.06f;

// After unplugging, the cell relaxes downward for a while. Percentages during
// this window are still inflated, so they are reported as recovering.
static const unsigned long BATTERY_SETTLE_MS = 90000;

// Board resistor divider. Vbat = Vadc * BATTERY_DIVIDER.
static const float BATTERY_DIVIDER = 2.0f;

// --- GPS and track logging ---

static const float GPS_MAX_ACCURACY_M = 100.0f;

// Minimum step to log a new point while the IMU confirms movement.
static const double GPS_MOVING_MIN_STEP_M = 2.0;

// Same while still: much larger, so GPS drift is not logged as a walk.
static const double GPS_STATIC_MIN_STEP_M = 25.0;

static const unsigned long GPS_IMU_MOVING_WINDOW_MS = 5000;

static const double UI_POSITION_REDRAW_DEG = 0.0001;

static const uint16_t GPS_RATE_NORMAL_MS  = 1000;
static const uint16_t GPS_RATE_SAVING_MS  = 10000;
static const uint16_t GPS_RATE_STANDBY_MS = 60000;

// --- Radio ---
// The modem is Meshtastic's LongFast: glyph_mt_core.h.
static const int   LORA_OUTPUT_POWER_DBM = 22;

// The "868" band is Europe's, and GLYPH sends on 869.525 MHz: the one sub-band
// (869.40-869.65 MHz, ERC 70-03 h1.6) that allows 500 mW ERP and a 10% duty
// cycle. At 868.0 MHz the limit is 25 mW and 1%, which 22 dBm and an SOS burst
// both exceed. It is also Meshtastic's EU_868 channel, whose 250 kHz fill it.
static const float EU868_CHANNEL_MHZ     = 869.525f;

// --- Mesh network ---
// SOS gets one extra hop: the only message worth paying extra airtime for.
static const uint8_t MESH_HOPS_SOS     = 4;

// Ack jitter. If three units hear the same message and answer in the same
// millisecond, none is heard.
static const unsigned long ACK_DELAY_MIN_MS    = 250;
static const unsigned long ACK_DELAY_SPREAD_MS = 900;

// --- SOS ---
// Initial burst. After it the SOS repeats at growing intervals until cancelled:
// a 10-second SOS that hits a moment when nobody listens is lost.
static const unsigned long SOS_BROADCAST_MS   = 10000;

// Retry intervals in seconds; the last value repeats forever.
static const uint16_t SOS_REPEAT_SECONDS[] = { 60, 60, 120, 120, 300, 300, 600, 900 };
static const int SOS_REPEAT_STEPS = sizeof(SOS_REPEAT_SECONDS) / sizeof(SOS_REPEAT_SECONDS[0]);
// Long enough for the relays to pass a packet on before the next one.
static const unsigned long SOS_PACKET_GAP_MS  = 1500;

// --- UI and storage ---

// E-ink accumulates ghosting on partial refresh; force a full one this often.
static const unsigned long FULL_REFRESH_INTERVAL_MS = 900000;   // 15 min

static const unsigned long TELEMETRY_LOG_INTERVAL_MS = 60000;

// A card that is in is checked rarely; an empty slot a little more often,
// so a card pushed in shows up soon. Each check with no card is a slow
// SD.begin() attempt on the shared SPI bus.
static const unsigned long SD_HOTPLUG_CHECK_MS = 30000;
static const unsigned long SD_HOTPLUG_EMPTY_MS = 10000;

static const unsigned long BLE_TELEMETRY_INTERVAL_MS = 5000;

// Gap between consecutive BLE notifications, to stay inside the stack queue.
static const unsigned long BLE_NOTIFY_GAP_MS = 15;

// --- SD card access from the phone ---
// Chunk of file per notification. Base64 grows it by a third (160 -> 216 bytes);
// with the prefix and the 3-byte ATT header it fits the requested MTU of 247.
static const int SD_XFER_CHUNK_BYTES     = 160;

// Chunks per loop() pass. More is faster but buttons lag; 4 keeps presses
// under ~80 ms.
static const int SD_XFER_CHUNKS_PER_LOOP = 4;

static const int SD_LIST_MAX_FILES       = 60;

// MTU requested at BLE init. Without it only 20 bytes per notification are
// usable and a 40 KB track takes minutes instead of seconds.
static const int BLE_REQUESTED_MTU       = 247;

// ---- Actualizarea prin Wi-Fi ----
// Cat asteptam sa intre in retea. Un router raspunde in 3-5 secunde; peste 25
// inseamna parola gresita sau retea in alta parte.
static const unsigned long WOTA_JOIN_TIMEOUT_MS  = 25000;

// Cat poate tine tot transferul. 1,4 MB pe un Wi-Fi slab, cu Bluetooth pornit
// in paralel, poate cere un minut si ceva; trei minute e limita de siguranta.
static const unsigned long WOTA_TOTAL_TIMEOUT_MS = 180000;

// Cat se citeste intr-o singura trecere prin loop(). Fara plafon, descarcarea
// ar tine bucla ocupata zeci de secunde: butoanele nu ar mai raspunde si
// watchdog-ul ar reporni aparatul chiar in mijlocul scrierii in flash.
static const size_t   WOTA_READ_CHUNK     = 1024;
static const uint32_t WOTA_BYTES_PER_LOOP = 8192;

// --- Route upload from the phone ---
// Chunk size BEFORE base64. Encoded plus the "CMD_OTAD:" prefix it reaches 233,
// which fits both the receive buffer (BLE_RX_BUF_SIZE = 256) and a SINGLE BLE
// write at MTU 247, avoiding the long-write mechanism, unreliable on some
// phones. Raising this without raising the buffer truncates chunks silently.
static const int SD_UPLOAD_CHUNK_BYTES = 168;

static const uint32_t SD_UPLOAD_MAX_BYTES = 262144;
// A route kept in GLYPH's own flash (the 128 KB "spiffs" partition): the new
// copy is written beside the old one before replacing it, so each may take
// at most a third of it. The app sends at most 600 points, about 15 KB.
static const uint32_t ROUTE_MEM_MAX_BYTES = 40960;
// The relief for the route's area (contour lines, glyph_map_core.h), in the
// same flash: 4 bytes a point, so about 4,000 points. It is removed when a new
// route arrives, before its own relief is written, so with the route and its
// copy in progress the partition never holds more than 2 x 40 + 16 KB.
static const uint32_t TERRAIN_MAX_BYTES = 16384;

// Track points kept in RTC memory, so they survive sleep.
static const int MAX_BREADCRUMBS = 350;

// KML overlay points kept in RAM. Past this the track is resampled evenly.
static const int MAX_KML_CACHE_POINTS = 600;

static const int MAX_TEAMMATES = 5;

static const int MAX_LORA_MSGS = 5;

// Routes listed on the device. Planned routes come first, then the newest
// recorded tracks; at twelve, a card full of old tracks hid new routes.
static const int MAX_KML_FILES = 24;

static const unsigned int MAX_MESSAGE_LEN = 120;   // typed with the three buttons; the phone may send MT_MAX_TEXT
static const unsigned int MAX_NAME_LEN    = 16;
static const unsigned int MAX_TEAM_LEN    = 16;

// --- Map zoom (mapZoomLevel) ---
static const int ZOOM_FIT   = 0;   // track, position and route together
static const int ZOOM_NEAR  = 1;   // about 200 m top to bottom, around the position
static const int ZOOM_ROUTE = 2;   // the loaded route, whole
static const int ZOOM_EUROPE = 6;
static const int ZOOM_NATIONS = 7;
static const int ZOOM_CITIES = 8;
static const int ZOOM_HILLS = 4;
static const int ZOOM_REGION = 5;
static const int ZOOM_MID   = 3;   // about 1 km
static const double MAP_SPAN_NEAR_DEG = 0.0018;
static const double MAP_SPAN_MID_DEG  = 0.009;
// Further than this from every point of the loaded route counts as off route.
static const double ROUTE_OFF_KM = 0.15;
// Faster than this (km/h) the position shows as an arrow the way you are
// heading; slower, the GPS heading is noise and it shows as a dot.
static const float MAP_ARROW_MIN_KMH = 2.0f;

// --- Books (glyph_books.ino) ---
#define BOOKS_DIR "/books"
static const int      MAX_BOOK_FILES          = 24;
static const uint32_t SD_BOOK_MAX_BYTES       = 3145728;  // 3 MB of text, a long novel
static const int      BOOK_READ_BYTES         = 2048;     // read per page; a page holds far less
static const int      BOOK_TEXT_TOP           = 14;       // below the slim header
static const int      BOOK_HISTORY            = 64;       // page starts kept for going back
static const uint32_t BOOK_BACK_SCAN          = 2600;     // re-laid out to find a previous page
static const int      BOOK_FULL_REFRESH_EVERY = 8;        // page turns between full refreshes

// --- Buttons ---
static const unsigned long BTN_COMBO_HOLD_MS   = 1000;   // A+B, B+C, A+C
static const unsigned long BTN_LONG_PRESS_MS   = 800;    // long press A / C
static const unsigned long BTN_DELETE_HOLD_MS  = 600;    // B held = delete
static const unsigned long BTN_DELETE_REPEAT_MS = 150;   // delete repeat rate
static const unsigned long BTN_KML_EXIT_HOLD_MS = 5000;  // A held in the KML list
static const TickType_t    BTN_POLL_PERIOD_MS  = 15;
static const TickType_t    SENSOR_POLL_PERIOD_MS = 100;
