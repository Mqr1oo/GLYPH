#pragma once
// Project types live in a header, not in a .ino: the Arduino builder inserts
// generated prototypes right after the sketch include block, so a function
// taking an enum defined later in the .ino would fail to compile.

#include <Arduino.h>
#include <functional>

#include "glyph_config.h"
#include "glyph_mt_core.h"

enum SystemState {
    PAGE_INIT_LANG,
    PAGE_INIT_FREQ,
    PAGE_INIT_NAME,
    PAGE_INIT_TIME,
    PAGE_MAP,
    PAGE_KML_LIST,
    PAGE_CLOCK,
    PAGE_LORA,
    PAGE_KEYBOARD,
    PAGE_MENU_MAIN,
    PAGE_MENU_TEAM,
    PAGE_TEAM_NAME_EDIT,
    PAGE_MENU_POWER,
    PAGE_MENU_LANG,
    PAGE_MENU_TIME,
    PAGE_BOOK_LIST,
    PAGE_READER,
    PAGE_MENU_PHONE,
    STANDBY_MODE,
    PAGE_MEDICAL = STANDBY_MODE + 2,        // the medical card (glyph_medical.ino)
    PAGE_SAFETY,         // the safety timer (glyph_safety.ino)
    PAGE_PEOPLE,         // people on Meshtastic (glyph_people.ino)
    PAGE_COMPASS,
    PAGE_TRIP,
    PAGE_RESCUE
};

// Every mode but STEALTH relays every mesh packet it hears (glyph_mesh.ino):
// there is no separate repeater mode.
enum PowerMode { NORMAL_MODE, ECO_MODE, STEALTH_MODE };
static const int POWER_MODE_COUNT = 3;

// Where a file sent from the phone goes (glyph_files.ino, startUpload).
enum UploadTarget { UP_CARD_SHOW, UP_CARD_ONLY, UP_MEMORY, UP_TERRAIN };

struct GeoPoint { float lat; float lon; };

// newSegment marks the start of a new line, so two separate tracks are not
// joined by a straight line across the map.
struct KmlPoint { float lat; float lon; bool newSegment; };

struct Teammate {
    String name;
    double lat;
    double lon;
    unsigned long lastSeen;
};

// newSegment is true on the first point of each new <coordinates> block.
typedef std::function<void(float lat, float lon, bool newSegment)> KmlPointFn;

// --- What a team packet holds (glyph_protocol.ino) ---
enum MsgType : uint8_t {
    MSG_TEXT = 1,
    MSG_SOS  = 2,
    // Delivery confirmation, body "name: <counter in hex>". Never relayed.
    MSG_ACK  = 3,
    // Range ping; the reply carries the RSSI and SNR it was heard at.
    MSG_PING = 4,
    MSG_PONG = 5
};

struct GlyphMessage {
    bool     valid       = false;
    uint8_t  type        = MSG_TEXT;
    uint32_t counter     = 0;
    String   sender;                // part before the ':'
    String   body;                  // "name: text", as displayed
    bool     hasCoords   = false;
    double   lat         = 0.0;
    double   lon         = 0.0;
};

// --- Meshtastic (glyph_mt.ino) ---
struct MtNode {
    uint32_t num = 0;
    uint32_t heardAt = 0;
    float    snr = 0;
    uint8_t  hops = 0;                  // how many relays away
    bool     hasPos = false;
    int32_t  lat = 0, lon = 0;          // 1e-7 degrees
    bool     asked = false;             // asked once who it is
    bool     hasShared = false;
    uint8_t  shared[32];                // derived from user.key on first use
    MtUser   user;
};

// Packets waiting for their moment: this GLYPH's own and the relays.
struct MtTx {
    String phoneRef; // Local only, never sent over LoRa
    bool     used = false;
    bool     relay = false;
    bool     text = false;              // a message of the user's: report what happens to it
    bool     direct = false;
    bool     team = false;
    uint32_t counter = 0;               // a team message's: its ack names it
    bool     onAir = false;             // sent at least once
    uint8_t  tries = 0;                 // how many more times to send it
    uint8_t  len = 0;
    uint32_t dueAt = 0;
    uint32_t to = 0, from = 0, id = 0;
    String   echo;
    uint8_t  buf[MT_MAX_PACKET];
};

// Peripheral status. A radio that fails to init leaves the device looking
// normal while transmitting nothing, so the state is tracked and shown.
struct DeviceHealth {
    bool radioOk = false;
    bool gpsOk   = false;
    bool sdOk    = false;
    bool imuOk   = false;
    bool shtOk   = false;
    bool buttonsOk = false;
    int  radioError = 0;    // RadioLib return code, if init failed

    // What must work for the device to do its job.
    bool critical() const { return !radioOk || !buttonsOk; }
};
