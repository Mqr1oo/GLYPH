// Suita de teste native pentru GLYPH.
//
// Ce testeaza: exact codul care ruleaza pe aparat. Fisierele .ino cu logica
// pura sunt incluse direct - nu sunt copii, nu sunt reimplementari.
//
// Ruleaza cu:  cd test && ./run.sh
//
// Nu ai nevoie de aparat, de card SD sau de radio. Dureaza cateva secunde.

#include "arduino_shim.h"
typedef uint32_t TickType_t;      // FreeRTOS, pentru glyph_config.h
#include "../Arduino/glyph_config.h"
#include "../Arduino/glyph_field_core.h"
#include "../Arduino/glyph_trip_core.h"
#include "../Arduino/glyph_atlas_core.h"

#include <cassert>
#include <iostream>
#include <vector>
#include <string>

// ---------------------------------------------------------------------------
// Globalele de care are nevoie codul testat.
// Pe aparat sunt definite in GLYPH_.ino; aici le declaram noi, ca sa nu tragem
// dupa noi tot firmware-ul cu tot cu drivere.
// ---------------------------------------------------------------------------
unsigned long g_fakeMillis = 100000;

String myTeam = "ALPHA";
bool   simActive = false;
bool   gps_ok = true;
bool   gpsTimeValid = true;
bool   useAmPmFormat = false;
int    timeOffset = 2;
int    timeOffsetMin = 0;

uint16_t gpsYear = 2026;
uint8_t  gpsMonth = 8, gpsDay = 28, gpsHour = 12, gpsMinute = 30, gpsSecond = 15;

struct Teammate {
    String name;
    double lat = 0, lon = 0;
    unsigned long lastSeen = 0;
};
Teammate teammates[MAX_TEAMMATES];
int teammateCount = 0;

// Tipurile de mesaje, identice cu cele din glyph_types.h (care trage dupa el
// FreeRTOS si nu poate fi inclus aici).
enum MsgType : uint8_t { MSG_TEXT = 1, MSG_SOS = 2, MSG_ACK = 3, MSG_PING = 4, MSG_PONG = 5 };

struct GlyphMessage {
    bool     valid       = false;
    uint8_t  type        = MSG_TEXT;
    uint32_t counter     = 0;
    String   sender;
    String   body;
    bool     hasCoords   = false;
    double   lat = 0.0, lon = 0.0;
};

// ---------------------------------------------------------------------------
// Codul real, inclus ca sursa.
// ---------------------------------------------------------------------------
#include "../Arduino/glyph_pure.ino"
#include "../Arduino/glyph_crypto.ino"
#include "../Arduino/glyph_mt_core.h"
#include "../Arduino/glyph_protocol.ino"
#include "../Arduino/glyph_kml_parser.h"
#include "../Arduino/glyph_map_core.h"
#include "../Arduino/glyph_medical_core.h"
#include "../Arduino/glyph_safety_core.h"
#include "../Arduino/glyph_sat_core.h"
#include "mbedtls/base64.h"

// ---------------------------------------------------------------------------
// Micro-framework: fara dependinte, doar numaratoare.
// ---------------------------------------------------------------------------
static int g_checks = 0, g_failures = 0;
static const char* g_group = "";

#define GROUP(name) do { g_group = name; std::cout << "\n== " << name << "\n"; } while (0)

#define CHECK(cond, what) do {                                                  \
    g_checks++;                                                                 \
    if (!(cond)) {                                                              \
        g_failures++;                                                           \
        std::cout << "  FAIL  " << what << "   [" << __FILE__ << ":"            \
                  << __LINE__ << "]\n";                                         \
    }                                                                           \
} while (0)

#define CHECK_EQ_STR(a, b, what) do {                                           \
    g_checks++;                                                                 \
    std::string A = std::string((a).c_str()), B = std::string(b);               \
    if (A != B) {                                                               \
        g_failures++;                                                           \
        std::cout << "  FAIL  " << what << "\n         got: \"" << A            \
                  << "\"\n         want: \"" << B << "\"\n";                    \
    }                                                                           \
} while (0)

// ---------------------------------------------------------------------------
// 1. Conversia UTC -> ora locala
//
// Verificata contra bibliotecii standard pe toate combinatiile de ora si offset,
// pe date de granita: sfarsit de an, sfarsit de luna, 28 si 29 februarie in an
// bisect si nebisect.
// ---------------------------------------------------------------------------
static void expectLocal(int Y, int Mo, int D, int H, int Mi, int off,
                        int& gy, int& gmo, int& gd, int& gh) {
    struct tm t = {};
    t.tm_year = Y - 1900; t.tm_mon = Mo - 1; t.tm_mday = D;
    t.tm_hour = H; t.tm_min = Mi; t.tm_sec = 0;
    time_t base = timegm(&t) + (time_t)off * 3600;
    struct tm out;
    gmtime_r(&base, &out);
    gy = out.tm_year + 1900; gmo = out.tm_mon + 1; gd = out.tm_mday; gh = out.tm_hour;
}

static void testLocalTime() {
    GROUP("Conversia UTC -> ora locala");

    struct { int y, mo, d; } dates[] = {
        {2026, 8, 28}, {2026, 12, 31}, {2026, 1, 1},
        {2024, 2, 28}, {2024, 2, 29}, {2024, 3, 1},
        {2025, 2, 28}, {2025, 3, 1},  {2100, 2, 28},
        {2026, 4, 30}, {2026, 5, 1},
    };

    int mismatches = 0, total = 0;
    for (auto& dt : dates) {
        for (int h = 0; h < 24; h++) {
            for (int off = -12; off <= 14; off++) {
                gpsYear = (uint16_t)dt.y; gpsMonth = (uint8_t)dt.mo; gpsDay = (uint8_t)dt.d;
                gpsHour = (uint8_t)h; gpsMinute = 30; gpsSecond = 0;
                timeOffset = off;

                int y, mo, d, hh, mi, ss;
                getLocalDateTime(y, mo, d, hh, mi, ss);

                int ey, emo, ed, eh;
                expectLocal(dt.y, dt.mo, dt.d, h, 30, off, ey, emo, ed, eh);

                total++;
                if (y != ey || mo != emo || d != ed || hh != eh) {
                    if (mismatches < 3) {
                        std::cout << "  FAIL  " << dt.y << "-" << dt.mo << "-" << dt.d
                                  << " " << h << ":30 UTC" << (off >= 0 ? "+" : "") << off
                                  << "  got " << y << "-" << mo << "-" << d << " " << hh
                                  << "  want " << ey << "-" << emo << "-" << ed << " " << eh << "\n";
                    }
                    mismatches++;
                }
            }
        }
    }
    g_checks++;
    if (mismatches) { g_failures++; std::cout << "  " << mismatches << "/" << total << " nepotriviri\n"; }
    else std::cout << "  " << total << " combinatii de data/ora/offset, toate corecte\n";

    // Cazul concret care era gresit inainte: UTC+2, dupa ora 22:00 fisierul
    // primea data de ieri.
    gpsYear = 2026; gpsMonth = 8; gpsDay = 28; gpsHour = 23; gpsMinute = 30; gpsSecond = 0;
    timeOffset = 2;
    CHECK_EQ_STR(formatLocalDateFile(), "29_08_2026", "trecerea peste miezul noptii schimba data");
    CHECK_EQ_STR(formatLocalTime(), "01:30", "ora locala dupa miezul noptii");

    // Offset negativ, inapoi peste inceputul de an.
    gpsYear = 2026; gpsMonth = 1; gpsDay = 1; gpsHour = 2; gpsMinute = 0;
    timeOffset = -5;
    CHECK_EQ_STR(formatLocalDateFile(), "31_12_2025", "offset negativ trece inapoi in anul precedent");

    // Format AM/PM.
    gpsYear = 2026; gpsMonth = 8; gpsDay = 28; gpsHour = 13; gpsMinute = 5;
    timeOffset = 0; useAmPmFormat = true;
    CHECK_EQ_STR(formatLocalTime(), "01:05PM", "format AM/PM dupa-amiaza");
    gpsHour = 0; gpsMinute = 5;
    CHECK_EQ_STR(formatLocalTime(), "12:05AM", "miezul noptii e 12 AM, nu 00 AM");
    useAmPmFormat = false;

    // Zones with minutes: India +5:30, Newfoundland -3:30, Nepal +5:45.
    useAmPmFormat = false;
    gpsYear = 2026; gpsMonth = 8; gpsDay = 28; gpsHour = 20; gpsMinute = 40;
    timeOffset = 5; timeOffsetMin = 30;
    CHECK_EQ_STR(formatLocalTime(), "02:10", "UTC+5:30 carries the minutes into the hour");
    CHECK_EQ_STR(formatLocalDateFile(), "29_08_2026", "UTC+5:30 past midnight is the next day");
    gpsHour = 1; gpsMinute = 10;
    timeOffset = -3; timeOffsetMin = -30;
    CHECK_EQ_STR(formatLocalTime(), "21:40", "UTC-3:30 borrows an hour");
    CHECK_EQ_STR(formatLocalDateFile(), "27_08_2026", "UTC-3:30 before midnight is the day before");
    gpsHour = 12; gpsMinute = 0;
    timeOffset = 5; timeOffsetMin = 45;
    CHECK_EQ_STR(formatLocalTime(), "17:45", "UTC+5:45");
    timeOffsetMin = 0;

    CHECK(epochFromUtc(1970, 1, 1, 0, 0, 0) == 0, "epoch of 1970-01-01");
    CHECK(epochFromUtc(2000, 3, 1, 0, 0, 0) == 951868800LL, "epoch across a leap day");
    CHECK(epochFromUtc(2026, 10, 2, 19, 23, 43) == 1790969023LL, "epoch of a 2026 date");

    // Fara ora valida de la GPS nu inventam nimic.
    gpsTimeValid = false; simActive = false;
    CHECK_EQ_STR(formatLocalTime(), "--:--", "fara fix, ceasul arata --:--");
    gpsTimeValid = true;

    timeOffset = 2;
}

// ---------------------------------------------------------------------------
// 2. Distanta geografica
// ---------------------------------------------------------------------------
static void testDistance() {
    GROUP("Calculul distantei");

    CHECK(calculateDistance(44.4268, 26.1025, 44.4268, 26.1025) == 0.0,
          "distanta de la un punct la el insusi e zero");

    // Bucuresti - Cluj, aproximativ 325 km in linie dreapta.
    double d = calculateDistance(44.4268, 26.1025, 46.7712, 23.6236);
    CHECK(d > 315.0 && d < 335.0, "Bucuresti-Cluj este in intervalul asteptat");

    // Simetrie.
    double a = calculateDistance(44.0, 26.0, 45.0, 27.0);
    double b = calculateDistance(45.0, 27.0, 44.0, 26.0);
    CHECK(std::fabs(a - b) < 1e-9, "distanta e simetrica");

    // Un grad de latitudine este ~111 km oriunde pe glob.
    double oneDeg = calculateDistance(0.0, 0.0, 1.0, 0.0);
    CHECK(oneDeg > 110.0 && oneDeg < 112.0, "un grad de latitudine ~111 km");

    // Peste antimeridian nu trebuie sa dea jumatate de planeta.
    double meridian = calculateDistance(0.0, 179.9, 0.0, -179.9);
    CHECK(meridian < 30.0, "traversarea antimeridianului nu explodeaza");

    // Directia spre un coechipier, pentru sageata de pe ceas.
    CHECK(std::fabs(calculateBearing(45.0, 25.0, 46.0, 25.0) - 0.0) < 0.01, "spre nord: 0 grade");
    CHECK(std::fabs(calculateBearing(45.0, 25.0, 44.0, 25.0) - 180.0) < 0.01, "spre sud: 180 de grade");
    CHECK(std::fabs(calculateBearing(0.0, 25.0, 0.0, 26.0) - 90.0) < 0.01, "spre est, pe ecuator: 90 de grade");
    CHECK(std::fabs(calculateBearing(0.0, 26.0, 0.0, 25.0) - 270.0) < 0.01, "spre vest, pe ecuator: 270 de grade");
    double ne = calculateBearing(45.0, 25.0, 45.01, 25.01);
    CHECK(ne > 30.0 && ne < 60.0, "spre nord-est, aproape: intre 30 si 60 de grade");
    double over = calculateBearing(0.0, 179.9, 0.0, -179.9);
    CHECK(std::fabs(over - 90.0) < 0.01, "peste antimeridian, spre est ramane est");
    double same = calculateBearing(45.0, 25.0, 45.0, 25.0);
    CHECK(same >= 0.0 && same < 360.0, "acelasi punct: un unghi valid, nu NaN");
}

// ---------------------------------------------------------------------------
// Mesajele pentru ceas: liniile din istoric, ca "tip|ora|text"
// ---------------------------------------------------------------------------
static void testWatchHistory() {
    GROUP("Istoricul trimis ceasului");

    CHECK_EQ_STR(watchHistoryLine("[12:05] LEO: ok"), "in|12:05|LEO: ok", "un mesaj primit");
    CHECK_EQ_STR(watchHistoryLine(">> [12:06] ANA: on my way"), "out|12:06|ANA: on my way", "un mesaj trimis");
    CHECK_EQ_STR(watchHistoryLine("!! [12:07] NOT SENT: hello"), "err|12:07|NOT SENT: hello", "un mesaj netrimis");
    CHECK_EQ_STR(watchHistoryLine("[12:08] SOS LEO SOS! LAT:1.00000 LON:2.00000"),
                 "sos|12:08|LEO SOS! LAT:1.00000 LON:2.00000", "un SOS primit");
    CHECK_EQ_STR(watchHistoryLine(">> [12:09] ANA SOS! LAT:1 LON:2 (x40)"),
                 "out|12:09|ANA SOS! LAT:1 LON:2 (x40)", "un SOS trimis ramane trimis");
    CHECK_EQ_STR(watchHistoryLine("[--:--] LEO: a|b"), "in|--:--|LEO: a|b", "fara ora, cu bara in text");
    CHECK_EQ_STR(watchHistoryLine("plain text"), "in||plain text", "o linie fara ora nu se pierde");
}

// ---------------------------------------------------------------------------
// 3. Meshtastic: canal, mesaje directe, protobuf
// ---------------------------------------------------------------------------
static std::vector<uint8_t> unhex(const char *h) {
    std::vector<uint8_t> v;
    for (; h[0] && h[1]; h += 2) { char b[3] = { h[0], h[1], 0 }; v.push_back((uint8_t)strtoul(b, nullptr, 16)); }
    return v;
}
static bool same(const uint8_t *a, const std::vector<uint8_t> &b) { return memcmp(a, b.data(), b.size()) == 0; }

// Octetii asteptati de mai jos NU vin din codul testat: sunt calculati cu
// biblioteca "cryptography" din Python, dupa formatul publicat de Meshtastic.
static void testMeshtastic() {
    GROUP("Meshtastic: canalul public");

    const uint32_t FROM = 0x4a26e210, ID = 0x12345678;
    CHECK(mtChannelHash(MT_CHANNEL_NAME, MT_DEFAULT_KEY, 16) == 0x08, "LongFast cu cheia implicita are amprenta 0x08");

    const auto air = unhex("ffffffff10e2264a785634126b080010be2f817f849007ad1da70ef7");
    MtHeader h;
    CHECK(mtReadHeader(air.data(), air.size(), h), "antetul se citeste");
    CHECK(h.to == MT_BROADCAST && h.from == FROM && h.id == ID, "destinatar, expeditor si numar");
    CHECK(h.hopLimit == 3 && h.hopStart == 3 && h.wantAck && !h.viaMqtt, "salturi si cerere de confirmare");
    CHECK(h.channel == 0x08 && h.relay == 0x10, "canalul si cine a emis copia");

    uint8_t buf[255];
    const size_t n = air.size() - 16;
    memcpy(buf, air.data() + 16, n);
    CHECK(mtCrypt(MT_DEFAULT_KEY, 16, FROM, ID, buf, n), "pachetul se decripteaza");
    MtData d;
    CHECK(mtParseData(buf, n, d) && d.port == MT_PORT_TEXT, "inauntru e un mesaj text");
    CHECK(std::string((const char *)d.payload, d.len) == "Bună!", "textul, cu diacritice");

    // Si invers: GLYPH scrie exact aceiasi octeti.
    uint8_t out[255];
    mtWriteHeader(out, h);
    const size_t m = mtBuildData(out + 16, sizeof(out) - 16, MT_PORT_TEXT, "Bună!", strlen("Bună!"));
    CHECK(mtCrypt(MT_DEFAULT_KEY, 16, FROM, ID, out + 16, m), "pachetul se cripteaza");
    CHECK(m + 16 == air.size() && same(out, air), "octet cu octet ce ar trimite un nod Meshtastic");

    GROUP("Meshtastic: mesaje directe (Curve25519)");
    uint8_t a[32], b[32], pub[32], ka[32], kb[32];
    for (int i = 0; i < 32; i++) { a[i] = 1 + i; b[i] = 101 + i; }
    const auto pubA = unhex("07a37cbc142093c8b755dc1b10e86cb426374ad16aa853ed0bdfc0b2b86d1c7c");
    const auto pubB = unhex("5714769d116bf76436ae74bc793d2c30ad1903c59ac5273805c7e2698b410c36");
    CHECK(mtX25519(a, nullptr, pub) && same(pub, pubA), "cheia publica a lui A");
    CHECK(mtX25519(b, nullptr, pub) && same(pub, pubB), "cheia publica a lui B");
    CHECK(mtSharedKey(a, pubB.data(), ka), "A calculeaza cheia comuna");
    CHECK(mtSharedKey(b, pubA.data(), kb) && memcmp(ka, kb, 32) == 0, "B ajunge la aceeasi cheie");
    CHECK(same(ka, unhex("f260a8a0779be4cca2374f946500397453f229afa7fb5ee11f878c4f625ab4b1")), "si e cea corecta");
    uint8_t zero[32] = {0};
    CHECK(!mtSharedKey(a, zero, kb), "o cheie publica nula e refuzata");

    const auto direct = unhex("07b81631900d75d77d65680498e65a796c7c241dd4c3b2a1");
    uint8_t plain[255];
    const size_t dn = mtBuildData(plain, sizeof(plain), MT_PORT_TEXT, "Bună!", strlen("Bună!"));
    CHECK(mtSealDirect(ka, FROM, ID, 0xA1B2C3D4, plain, dn, out), "mesajul direct se sigileaza");
    CHECK(dn + MT_PKC_OVERHEAD == direct.size() && same(out, direct), "octet cu octet");
    CHECK(mtOpenDirect(ka, FROM, ID, out, direct.size(), buf) && memcmp(buf, plain, dn) == 0, "si se deschide");
    CHECK(!mtOpenDirect(ka, FROM + 1, ID, out, direct.size(), buf), "alt expeditor: respins");
    out[3] ^= 1;
    CHECK(!mtOpenDirect(ka, FROM, ID, out, direct.size(), buf), "un bit schimbat: respins");

    GROUP("Meshtastic: cine e fiecare, confirmari, pachete stricate");
    size_t un = mtBuildUser(buf, sizeof(buf), FROM, "Mario", "Mari", pubA.data());
    MtUser u;
    CHECK(un > 0 && mtParseUser(buf, un, u), "NodeInfo se scrie si se citeste");
    CHECK_EQ_STR(String(u.longName), "Mario", "numele");
    CHECK_EQ_STR(String(u.shortName), "Mari", "numele scurt");
    CHECK(u.hasKey && same(u.key, pubA), "cheia publica");
    CHECK(mtParseRoutingError(buf, mtBuildRouting(buf, sizeof(buf), 0)) == 0, "confirmare");
    CHECK(mtParseRoutingError(buf, mtBuildRouting(buf, sizeof(buf), 6)) == 6, "eroare");

    un = mtBuildData(buf, sizeof(buf), MT_PORT_ROUTING, "\x18\x00", 2, true, 0xCAFEBABE);
    CHECK(mtParseData(buf, un, d) && d.requestId == 0xCAFEBABE && d.wantResponse, "raspunsul spune la ce raspunde");
    const size_t off = mtBuildData(buf, sizeof(buf), MT_PORT_TEXT, "a", 1);
    CHECK(off >= 2 && buf[off - 2] == 0x48 && buf[off - 1] == 0, "fara voie, mesajul nu pleaca pe internet");
    const size_t on = mtBuildData(buf, sizeof(buf), MT_PORT_TEXT, "a", 1, false, 0, true);
    CHECK(on == off && buf[on - 2] == 0x48 && buf[on - 1] == 1, "cu voie, bitul OK to MQTT e pus");
    CHECK(mtBuildData(buf, 4, MT_PORT_TEXT, "prea lung", 9) == 0, "ce nu incape nu se scrie pe jumatate");

    CHECK(!mtReadHeader(air.data(), 15, h), "pachet prea scurt");
    srand(7);
    bool safe = true;
    for (int k = 0; k < 20000; k++) {       // gunoi de pe radio: fara citiri in afara
        const size_t len = (size_t)rand() % 64;
        std::vector<uint8_t> junk(len);
        for (auto &x : junk) x = (uint8_t)rand();
        MtData jd;
        if (mtParseData(junk.data(), len, jd) && jd.payload
            && (jd.payload < junk.data() || jd.payload + jd.len > junk.data() + len)) safe = false;
        mtParseUser(junk.data(), len, u);
        if (strlen(u.longName) >= sizeof(u.longName)) safe = false;
    }
    CHECK(safe, "20000 de pachete aleatoare, nimic citit in afara");

    // Octetii de aici vin din biblioteca oficiala Meshtastic pentru Python.
    GROUP("Meshtastic: pozitie, telemetrie, traceroute");
    MtPosition pos;
    const auto posIn = unhex("0d074be51a155c6ac6f018ac062590b45669b80120");
    CHECK(mtParsePosition(posIn.data(), posIn.size(), pos) && pos.lat == 451234567 && pos.lon == -255432100, "pozitia unui nod");
    CHECK(!mtParsePosition(posIn.data(), 5, pos), "latitudine fara longitudine: nimic");
    size_t k = mtBuildPosition(buf, sizeof(buf), 451234567, -255432100, 1767290000, 13);
    const auto posOut = unhex("0d0000e41a150000c4f02590b45669b8010d");
    CHECK(k == posOut.size() && same(buf, posOut), "pozitia proprie, estompata, octet cu octet");
    k = mtBuildTelemetry(buf, sizeof(buf), 1767290000, 87, 3.875f, 0.5f, 3600);
    const auto tel = unhex("0d90b45669120f08571500007840250000003f28901c");
    CHECK(k == tel.size() && same(buf, tel), "telemetria, octet cu octet");

    const auto trIn = unhex("084612090a041111111112011418014802");
    memcpy(buf, trIn.data(), trIn.size());
    CHECK(mtParseData(buf, trIn.size(), d) && d.port == MT_PORT_TRACEROUTE, "traceroute");
    k = mtTraceAdd(buf, trIn.size(), sizeof(buf), d, false, FROM, -7.5f);
    CHECK(k > 0 && mtParseData(buf, k, d) && d.wantResponse, "GLYPH se adauga, restul ramane");
    const auto trWant = unhex("0a04111111111201140a0410e2264a120ae2ffffffffffffffff01");
    CHECK(d.len == trWant.size() && same(d.payload, trWant), "ruta citita la fel de biblioteca oficiala");
    CHECK(mtTraceAdd(buf, k, k + 3, d, false, FROM, 1) == 0, "fara loc: pachetul pleaca neschimbat");

    GROUP("Meshtastic: text si timp pe aer");
    char scr[64];
    mtFoldText("Bună, ești? Ță „hei” 😀 ok", scr, sizeof(scr));
    CHECK_EQ_STR(String(scr), "Buna, esti? Ta \"hei\" * ok", "ecranul primeste ASCII");
    CHECK(mtUtf8Cut("aăb", 4, 2) == 1, "taierea nu rupe o litera");
    CHECK(mtUtf8Cut("aăb", 4, 3) == 3, "litera intreaga ramane");
    const uint32_t ms = mtAirtimeMs(16 + 20);
    CHECK(ms > 400 && ms < 700, "un mesaj scurt ocupa cam jumatate de secunda");
    for (int snr = -25; snr <= 15; snr += 5)
        CHECK(mtRelayDelayMs((float)snr, 0xFFFFFFFF) >= 448 && mtRelayDelayMs((float)snr, 0xFFFFFFFF) <= 448 + 255 * 28,
              "releul asteapta in fereastra clientilor");
}

// ---------------------------------------------------------------------------
// 4. Derivarea cheii
// ---------------------------------------------------------------------------
static void testKeyDerivation() {
    GROUP("Derivarea cheii (PBKDF2)");

    byte k1[32], k2[32], k3[32];

    myTeam = "ALPHA"; invalidateTeamKey(); getAESKey(k1);
    myTeam = "ALPHA"; invalidateTeamKey(); getAESKey(k2);
    CHECK(memcmp(k1, k2, 32) == 0, "aceeasi echipa da aceeasi cheie");

    myTeam = "ALPHB"; invalidateTeamKey(); getAESKey(k3);
    CHECK(memcmp(k1, k3, 32) != 0, "un singur caracter diferit schimba cheia complet");

    // Cheia nu trebuie sa fie nici pe departe simplul SHA-256 al numelui,
    // ceea ce era problema originala.
    bool allZero = true;
    for (int i = 0; i < 32; i++) if (k1[i] != 0) allZero = false;
    CHECK(!allZero, "cheia nu e zero");

    // Numele gol cade pe valoarea implicita, nu pe o cheie nula.
    myTeam = ""; invalidateTeamKey();
    byte k4[32]; getAESKey(k4);
    myTeam = "ALPHA"; invalidateTeamKey();
    byte k5[32]; getAESKey(k5);
    CHECK(memcmp(k4, k5, 32) == 0, "echipa goala inseamna ALPHA");
}

// ---------------------------------------------------------------------------
// 5. Formatul pachetului
// ---------------------------------------------------------------------------
static void testPacketFormat() {
    GROUP("Pachetul echipei");

    const String body = "mario: test";
    uint8_t p[227];
    size_t n = buildTeamPlain(p, sizeof(p), MSG_TEXT, 7, body, 45.12345, -25.54321);
    CHECK(n == 13 + body.length(), "13 octeti in fata textului");
    GlyphMessage m = parseTeamPlain(p, n);
    CHECK(m.valid && m.type == MSG_TEXT && m.counter == 7, "tipul si contorul");
    CHECK_EQ_STR(m.sender, "mario", "expeditorul e extras");
    CHECK_EQ_STR(m.body, "mario: test", "textul");
    CHECK(m.hasCoords && std::fabs(m.lat - 45.12345) < 1e-6 && std::fabs(m.lon + 25.54321) < 1e-6, "pozitia");

    n = buildTeamPlain(p, sizeof(p), MSG_SOS, 0xFFFFFFFE, body, 0, 0);
    m = parseTeamPlain(p, n);
    CHECK(n == 5 + body.length() && !m.hasCoords, "fara pozitie nu se trimite 0,0");
    CHECK(m.type == MSG_SOS && m.counter == 0xFFFFFFFE, "SOS, contor mare");

    String lung = "mario: ";
    while (lung.length() < 400) lung += "ă";
    n = buildTeamPlain(p, sizeof(p), MSG_TEXT, 1, lung, 45, 25);
    CHECK(n <= sizeof(p) && n >= sizeof(p) - 1, "textul prea lung se taie la cat incape");
    CHECK(parseTeamPlain(p, n).body.length() % 2 == 1, "intre doua litere");

    CHECK(buildTeamPlain(p, sizeof(p), MSG_TEXT, 1, "", 45, 25) == 0, "mesaj gol, nimic de trimis");
    for (size_t k = 0; k < 6; k++) CHECK(!parseTeamPlain(p, k).valid, "pachet ciuntit");
    CHECK(!parseTeamPlain(p, 13).valid, "pozitie fara text");

    // Sigilat cu cheia echipei, ca pe radio.
    byte key[32], other[32];
    myTeam = "BRAVO"; invalidateTeamKey(); getAESKey(other);
    myTeam = "ALPHA"; invalidateTeamKey(); getAESKey(key);
    n = buildTeamPlain(p, sizeof(p), MSG_TEXT, 7, body, 45.1, 25.5);
    uint8_t air[255], back[255];
    CHECK(mtSealDirect(key, 1, 2, 3, p, n, air), "se sigileaza");
    CHECK(mtOpenDirect(key, 1, 2, air, n + MT_PKC_OVERHEAD, back) && memcmp(p, back, n) == 0, "echipa il citeste");
    CHECK(!mtOpenDirect(other, 1, 2, air, n + MT_PKC_OVERHEAD, back), "alta echipa nu");
    CHECK(mtAirtimeMs((int)(16 + n + MT_PKC_OVERHEAD)) < 800, "sub 0,8 s pe aer");
}

static void testSender() {
    GROUP("Expeditorul");
    CHECK_EQ_STR(extractSender("mario: salut"), "mario", "expeditor simplu");
    CHECK_EQ_STR(extractSender("fara doua puncte"), "", "fara expeditor");
    CHECK_EQ_STR(extractSender(": gol"), "", "expeditor gol");
}

// ---------------------------------------------------------------------------
// 7. Contorul si anti-reluarea
// ---------------------------------------------------------------------------
static void testReplayProtection() {
    GROUP("Protectia la reluare");

    CHECK(takeCounter("ana", 100), "primul mesaj al cuiva");
    CHECK(!takeCounter("ana", 100), "acelasi contor inca o data: reluare");
    CHECK(takeCounter("ana", 103), "unul mai nou");
    CHECK(takeCounter("ana", 101), "ajuns tarziu, printr-un releu: tot nou");
    CHECK(!takeCounter("ana", 101), "dar o singura data");
    CHECK(!takeCounter("ana", 103), "cel mai nou, repetat");
    CHECK(takeCounter("ana", 102), "golul se umple");
    CHECK(!takeCounter("ana", 60), "prea vechi: refuzat");
    CHECK(takeCounter("ana", 5000), "salt mare (baterie schimbata)");
    CHECK(!takeCounter("ana", 103) && takeCounter("ana", 4999), "fereastra s-a mutat cu el");
    CHECK(takeCounter("leo", 100), "fiecare are contorul lui");
}

// ---------------------------------------------------------------------------
// 8. Parserul KML
// ---------------------------------------------------------------------------
struct FakeStream {
    std::string data;
    size_t pos = 0;
    explicit FakeStream(const std::string& d) : data(d) {}
    bool available() const { return pos < data.size(); }
    int  read() { return pos < data.size() ? (unsigned char)data[pos++] : -1; }
};

static void testKmlParser() {
    GROUP("Parserul KML");

    struct P { float lat, lon; bool seg; };

    {
        FakeStream f(
            "<?xml version=\"1.0\"?><kml><Document><Placemark><LineString>"
            "<coordinates>\n"
            "25.1,45.1,300\n25.2,45.2,310\n25.3,45.3,320\n"
            "</coordinates></LineString></Placemark></Document></kml>");
        std::vector<P> pts;
        parseKmlStream(f, [&](float lat, float lon, bool seg) { pts.push_back({lat, lon, seg}); });

        CHECK(pts.size() == 3, "trei puncte citite");
        if (pts.size() == 3) {
            CHECK(std::fabs(pts[0].lat - 45.1f) < 1e-4, "latitudinea primului punct");
            CHECK(std::fabs(pts[0].lon - 25.1f) < 1e-4, "longitudinea primului punct (KML e lon,lat)");
            CHECK(pts[0].seg, "primul punct incepe un segment");
            CHECK(!pts[1].seg, "al doilea punct continua segmentul");
        }
    }

    {
        // Doua trasee separate: al doilea trebuie sa inceapa un segment nou,
        // altfel apar unite printr-o linie dreapta peste toata harta.
        FakeStream f(
            "<coordinates>25.1,45.1 25.2,45.2</coordinates>"
            "<coordinates>26.1,46.1 26.2,46.2</coordinates>");
        std::vector<P> pts;
        parseKmlStream(f, [&](float lat, float lon, bool seg) { pts.push_back({lat, lon, seg}); });

        CHECK(pts.size() == 4, "patru puncte din doua segmente");
        if (pts.size() == 4) {
            CHECK(pts[0].seg && !pts[1].seg, "primul segment");
            CHECK(pts[2].seg && !pts[3].seg, "al doilea segment porneste separat");
        }
    }

    {
        // Text in afara blocului <coordinates> nu trebuie interpretat.
        FakeStream f("<name>99.9,99.9</name><coordinates>25.1,45.1</coordinates>");
        std::vector<P> pts;
        parseKmlStream(f, [&](float lat, float lon, bool seg) { pts.push_back({lat, lon, seg}); });
        CHECK(pts.size() == 1, "doar coordonatele din blocul corect sunt luate");
    }

    {
        FakeStream f("");
        int n = 0;
        parseKmlStream(f, [&](float, float, bool) { n++; });
        CHECK(n == 0, "fisier gol");
    }

    {
        // Fisier trunchiat la mijloc - nu trebuie sa duca la bucla infinita.
        FakeStream f("<coordinates>25.1,45.1 25.2,4");
        int n = 0;
        parseKmlStream(f, [&](float, float, bool) { n++; });
        CHECK(n >= 1, "fisier trunchiat: se citeste ce se poate");
    }

    {
        // Coordonate cu zero: sarite intentionat (0,0 e in ocean, langa Africa,
        // si aproape intotdeauna inseamna date lipsa).
        FakeStream f("<coordinates>0,0 25.1,45.1</coordinates>");
        int n = 0;
        parseKmlStream(f, [&](float, float, bool) { n++; });
        CHECK(n == 1, "punctul 0,0 e ignorat");
    }
}

// ---------------------------------------------------------------------------
// Harta: fisierul cu relief (curbe de nivel) si liniile punctate/intrerupte.
//
// Fisierul il face aplicatia; aici construim unul la fel, octet cu octet, si
// verificam ca aparatul il citeste si ca refuza unul stricat in loc sa
// citeasca dincolo de buffer.
// ---------------------------------------------------------------------------
static void putU16(std::vector<uint8_t> &b, uint16_t v) { b.push_back(v & 0xFF); b.push_back(v >> 8); }
static void putF32(std::vector<uint8_t> &b, float f) {
    uint32_t u; memcpy(&u, &f, 4);
    for (int i = 0; i < 4; i++) b.push_back((u >> (8 * i)) & 0xFF);
}

static std::vector<uint8_t> makeGlc() {
    std::vector<uint8_t> b = { 'G', 'L', 'C', '1' };
    putF32(b, 46.50f); putF32(b, 12.20f); putF32(b, 46.70f); putF32(b, 12.40f);
    putU16(b, 2);
    // linia 1: curba index la 2100 m, 3 puncte
    b.push_back(GLC_INDEX); putU16(b, (uint16_t)2100); putU16(b, 3);
    putU16(b, 0);     putU16(b, 0);
    putU16(b, 32768); putU16(b, 65535);
    putU16(b, 65535); putU16(b, 32768);
    // linia 2: curba simpla la 2050 m, 2 puncte
    b.push_back(0); putU16(b, (uint16_t)2050); putU16(b, 2);
    putU16(b, 100); putU16(b, 200);
    putU16(b, 300); putU16(b, 400);
    return b;
}

static void testMapCore() {
    GROUP("Harta: relief si linii");

    std::vector<uint8_t> b = makeGlc();
    GlcBox box; int lines = 0, points = 0;
    CHECK(glcValidate(b.data(), b.size(), box, lines, points), "un fisier corect e acceptat");
    auto emptyLine = b;
    emptyLine.resize(27);
    emptyLine[20] = 1;
    emptyLine[25] = 0;
    CHECK(!glcValidate(emptyLine.data(), emptyLine.size(), box, lines, points), "no empty polylines");
    CHECK(glcValidate(b.data(), b.size(), box, lines, points), "reload valid layer");
    CHECK(lines == 2 && points == 5, "doua linii, cinci puncte");
    CHECK(std::fabs(box.south - 46.50f) < 1e-6 && std::fabs(box.east - 12.40f) < 1e-6, "cutia citita corect");

    int seen = 0, idx = 0, firstElev = 0;
    double lat = 0, lon = 0, lat2 = 0, lon2 = 0;
    glcForEachLine(b.data(), b.size(), [&](uint8_t flags, int16_t elev, const uint8_t *pts, int n) {
        if (seen == 0) {
            firstElev = elev;
            if (flags & GLC_INDEX) idx++;
            glcPointLatLon(box, pts, 0, lat, lon);
            glcPointLatLon(box, pts, 1, lat2, lon2);
        }
        seen++;
    });
    CHECK(seen == 2, "ambele linii parcurse");
    CHECK(idx == 1 && firstElev == 2100, "prima linie e curba index la 2100 m");
    CHECK(std::fabs(lat - 46.50) < 1e-6 && std::fabs(lon - 12.20) < 1e-6, "punctul (0,0) e coltul sud-vest");
    CHECK(std::fabs(lat2 - 46.70) < 1e-5 && std::fabs(lon2 - 12.30) < 1e-4, "punctul de sus din mijloc");

    // Fisiere stricate: refuzate, nimic citit dincolo de capat.
    std::vector<uint8_t> bad = b; bad[3] = '2';
    CHECK(!glcValidate(bad.data(), bad.size(), box, lines, points), "alta versiune e refuzata");
    bad = b; bad.pop_back();
    CHECK(!glcValidate(bad.data(), bad.size(), box, lines, points), "un fisier taiat e refuzat");
    bad = b; bad.push_back(0);
    CHECK(!glcValidate(bad.data(), bad.size(), box, lines, points), "octeti in plus sunt refuzati");
    bad = b; bad[GLC_HEADER_BYTES + 3] = 0xFF;   // prima linie pretinde 255+ puncte
    CHECK(!glcValidate(bad.data(), bad.size(), box, lines, points), "o linie mai lunga decat fisierul e refuzata");
    bad = b; { std::vector<uint8_t> nb = { 'G','L','C','1' }; putF32(nb, 46.7f); putF32(nb, 12.2f); putF32(nb, 46.5f); putF32(nb, 12.4f); putU16(nb, 0); bad = nb; }
    CHECK(!glcValidate(bad.data(), bad.size(), box, lines, points), "o cutie intoarsa e refuzata");
    CHECK(!glcValidate(b.data(), 10, box, lines, points), "un antet incomplet e refuzat");

    // Linii punctate: 1 aprins, 2 stinse => un pixel din trei.
    int lit = 0;
    int phase = glyphPatternLine(0, 0, 30, 0, 1, 2, 0, [&](int, int) { lit++; });
    CHECK(lit == 10, "punctat 1/2 pe 30 de pixeli aprinde 10");
    // Faza continua pe segmentul urmator: ritmul nu se rupe la colt.
    int lit2 = 0;
    glyphPatternLine(30, 0, 30, 3, 1, 2, phase, [&](int, int) { lit2++; });
    CHECK(lit2 == 1, "faza trece de la un segment la altul");
    // Linie plina, diagonala: fiecare pas un pixel, fara ultimul.
    std::vector<std::pair<int,int>> px;
    glyphPatternLine(0, 0, 4, 4, 1, 0, 0, [&](int x, int y) { px.push_back({x, y}); });
    CHECK(px.size() == 4 && px[3].first == 3 && px[3].second == 3, "diagonala: 4 pixeli, ultimul lasat urmatorului segment");

    // Taierea la marginea ecranului.
    float x0 = -100, y0 = 50, x1 = 300, y1 = 50;
    CHECK(glyphClipSegment(x0, y0, x1, y1, 0, 0, 219, 121), "o linie peste ecran ramane");
    CHECK(std::fabs(x0) < 1e-3 && std::fabs(x1 - 219) < 1e-3 && std::fabs(y0 - 50) < 1e-3, "taiata exact la margini");
    x0 = -100; y0 = -10; x1 = 300; y1 = -5;
    CHECK(!glyphClipSegment(x0, y0, x1, y1, 0, 0, 219, 121), "o linie deasupra ecranului dispare");
    x0 = 10; y0 = 10; x1 = 20; y1 = 20;
    CHECK(glyphClipSegment(x0, y0, x1, y1, 0, 0, 219, 121) && std::fabs(x0 - 10) < 1e-4 && std::fabs(y1 - 20) < 1e-4, "o linie inauntru ramane neatinsa");
}

// ---------------------------------------------------------------------------
// Raportul prin satelit (glyph_sat_core.h)
//
// Valorile asteptate sunt calculate separat, cu crypto din Node (aceleasi ca in
// sos-worker/test/sat.test.mjs): daca aparatul si serverul ar intelege altfel
// cei 16 octeti, unul dintre teste pica.
// ---------------------------------------------------------------------------
static std::string toHex(const uint8_t* b, size_t n) {
    static const char* d = "0123456789abcdef";
    std::string s;
    for (size_t i = 0; i < n; i++) { s += d[b[i] >> 4]; s += d[b[i] & 15]; }
    return s;
}

static void testSatReport() {
    GROUP("Raportul prin satelit");

    byte team[32];
    myTeam = "ALPHA"; invalidateTeamKey(); getAESKey(team);
    uint8_t key[16];
    CHECK(satDeriveKey(team, key), "cheia de satelit se poate face");
    CHECK(toHex(key, 16) == "b9fd66a3c3f8e7e9cee6890cd0dec318", "cheia de satelit e cea pe care o calculeaza si serverul");

    SatReport r = satMakeReport(SAT_SOS, 45.123456, -73.654321, true, 87, 7);
    uint8_t plain[12];
    memcpy(plain, &r, 12);
    CHECK(toHex(plain, 12) == "8087b002cf1f9cfb070001d7", "12 octeti, little-endian, in ordinea stiuta de server");

    uint8_t sealed[16];
    CHECK(satSeal(r, key, sealed), "raportul se cripteaza");
    CHECK(toHex(sealed, 16) == "a53958aa36da41d1b248470d064e4439", "blocul criptat e exact cel asteptat de server");

    SatReport back;
    CHECK(satOpen(sealed, key, back), "se deschide cu aceeasi cheie");
    CHECK(back.lat_e6 == 45123456 && back.lon_e6 == -73654321, "pozitia ramane exacta la a sasea zecimala");
    CHECK(back.counter == 7 && back.type == SAT_SOS && back.battery == (SAT_FIX_BIT | 87), "contorul, tipul si bateria raman");

    uint8_t bent[16];
    for (int bit = 0; bit < 128; bit += 13) {
        memcpy(bent, sealed, 16);
        bent[bit / 8] ^= (uint8_t)(1 << (bit % 8));
        CHECK(!satOpen(bent, key, back), "un singur bit schimbat strica raportul");
    }

    uint8_t other[16];
    memcpy(other, key, 16);
    other[0] ^= 1;
    CHECK(!satOpen(sealed, other, back), "alta cheie nu-l deschide");

    SatReport low = satMakeReport(SAT_OK, -90.0, 180.0, false, 140, 65535);
    CHECK(low.lat_e6 == -90000000 && low.lon_e6 == 180000000, "capetele lumii incap");
    CHECK(low.battery == 100, "bateria se opreste la 100 si fara GPS bitul 7 e 0");
}

// ---------------------------------------------------------------------------
static void testMedical() {
    std::cout << "\nFisa medicala\n";
    size_t next;
    CHECK(medLineLength("Penicilina", 32, next) == 10 && next == 10, "textul scurt incape pe un rand");
    CHECK(medLineLength("Penicilina si nuci", 12, next) == 10 && next == 11, "randul se rupe intre cuvinte");
    CHECK(medLineLength("Penicilina si", 10, next) == 10 && next == 11, "spatiul de la capat nu trece pe randul urmator");
    CHECK(medLineLength("Acetilsalicilic", 6, next) == 6 && next == 6, "un cuvant prea lung se taie");
    // Cel mai lung text permis incape in randurile desenate (32 de caractere, 3 randuri).
    std::string longest(MED_MAX[MED_ALLERGY], 'x');
    size_t lines = 0;
    for (const char *s = longest.c_str(); *s; s += next, lines++) medLineLength(s, 32, next);
    CHECK(lines <= 3, "cel mai lung text permis incape in trei randuri");
    CHECK(MED_MAX[MED_CONTACT] <= 32, "contactul incape pe un rand, cu tot cu numar");
    CHECK(MED_MAX[MED_ALLERGY] < 96 && MED_MAX[MED_CONDITION] < 96, "incape in tamponul din firmware");
}

static void testSafety() {
    std::cout << "\nCronometrul de siguranta\n";
    SafetyTimer s;
    s.stop();
    CHECK(!s.pass(1000) && s.phase == SAFE_OFF, "oprit, nu se intampla nimic");
    s.start(30);
    CHECK(s.phase == SAFE_RUNNING && s.leftMs == 30u * 60000u, "porneste cu timpul cerut");
    CHECK(!s.pass(30u * 60000u - 1) && s.phase == SAFE_RUNNING, "nu intreaba mai devreme");
    CHECK(s.pass(1) && s.phase == SAFE_ASKING && s.leftMs == SAFETY_ASK_MS, "la timp, intreaba daca esti bine");
    CHECK(!s.pass(SAFETY_ASK_MS - 1) && s.on(), "asteapta tot timpul de raspuns");
    CHECK(s.pass(1) && s.phase == SAFE_ALARM && !s.on(), "fara raspuns, alarma");
    CHECK(!s.pass(1000), "alarma vine o singura data");
    s.start(30);
    s.pass(4000000000u);
    CHECK(s.phase == SAFE_ASKING, "un salt mare intreaba intai, nu trimite direct SOS");
    s.start(0);
    CHECK(s.phase == SAFE_OFF, "zero minute il opreste");
    s.start(1000000);
    CHECK(s.leftMs == SAFETY_MAX_MIN * 60000u, "cel mult 24 de ore");
}

static void testGroupChannel() {
    std::cout << "\nGrup privat Meshtastic\n";
    uint8_t key[32];
    for (int i = 0; i < 32; i++) key[i] = (uint8_t)(i * 7 + 1);
    // Valorile vin din biblioteca oficiala Meshtastic (Python).
    CHECK(mtChannelHash("Brasov", key, 32) == 187, "numarul canalului e cel calculat de Meshtastic");
    static const uint8_t WANT[] = { 0x6c,0xcb,0xb8,0x6d,0x45,0x22,0x1f,0x9e,0x08,0x6c,0xa8 };
    uint8_t buf[32];
    const size_t n = mtBuildData(buf, sizeof(buf), MT_PORT_TEXT, "Salut", 5);
    CHECK(n == sizeof(WANT), "lungimea e cea a unui mesaj Meshtastic");
    CHECK(mtCrypt(key, 32, 0x11223344, 0x55667788, buf, n) && memcmp(buf, WANT, n) == 0, "octet cu octet ce ar trimite un aparat Meshtastic");
    uint8_t other[32];
    memcpy(other, key, 32);
    other[31] ^= 1;
    MtData d;
    uint8_t wrong[32];
    memcpy(wrong, buf, n);
    mtCrypt(other, 32, 0x11223344, 0x55667788, wrong, n);
    CHECK(!mtParseData(wrong, n, d) || d.len != 5 || memcmp(d.payload, "Salut", 5) != 0, "alta cheie nu citeste mesajul");
}

static void testFieldTools() {
    struct Pt { int id; bool newSegment; };
    Pt path[] = {{1,true},{2,false},{3,true},{4,false},{5,false}};
    reverseTrail(path,5);
    CHECK(path[0].id==5 && path[4].id==1 && path[0].newSegment, "return starts at finish");
    CHECK(path[3].newSegment && !path[2].newSegment, "gap preserved in reverse");
    reverseTrail(path,5);
    CHECK(path[2].newSegment && path[2].id==3 && !path[3].newSegment, "double reverse");
    CHECK(fabs(dewPointC(20,50)-9.26)<0.1, "dew reference");
    CHECK(!isfinite(dewPointC(15,0)) && !isfinite(dewPointC(15,101)), "invalid humidity");
    FieldDrain b;
    for (int i=0;i<30;i++) b.sample(60000*i,80-i/5,0,false);
    CHECK(b.minutes<0, "no premature estimate");
    b.sample(1800000,74,0,false);
    CHECK(b.minutes==270, "time to reserve rounded down");
    b.sample(1810000,74,1,false);
    CHECK(b.minutes<0 && b.start==74, "mode change resets trend");
    b.sample(1820000,71,1,true);
    CHECK(b.start<0 && b.minutes<0, "charging resets trend");
    b.sample(1830000,70,1,false);
    b.sample(3630000,66,1,false);
    CHECK(b.minutes<0, "no estimate across deep sleep");
}

static void testTrips() {
    GROUP("Trip checks");
    int n = tripLight(2027,3,20,12,0,0,0);
    CHECK(n>350 && n<380,"equinox daylight");
    CHECK(tripLight(2027,3,20,0,0,0,0)==-1,"night");
    CHECK(tripLight(2027,2,29,12,0,45,25)==-2,"invalid date");
    CHECK(tripLight(2028,2,29,12,0,45,25)>0,"leap year");
    CHECK(tripLight(2027,6,21,12,0,80,0)==-2,"midnight sun");
    CHECK(tripLight(2027,3,20,23,0,-10,-170)>0,"across UTC date boundary");
    CHECK(tripTurn(60,30,-1) && !tripTurn(61,30,-1),"turn threshold");
    CHECK(!tripTurn(-2,50,-1) && tripTurn(-2,50,60),"unknown sun and reserve");
    TripImpact d;
    auto run=[&](uint32_t t, float shock, bool move, bool enabled,int gap){
        d=TripImpact{};
        d.sample(t,0,0,shock,enabled);
        int alerts=0;
        for(int i=1;i<=200;i++)
            alerts+=d.sample(t+100*i+gap,move && i%2?4:0,0,9.81f,enabled);
        return alerts;
    };
    CHECK(run(1000,20,false,true,0)==1,"one prompt after impact and quiet");
    CHECK(run(1000,20,true,true,0)==0,"activity cancels");
    CHECK(run(1000,10,false,true,0)==0,"quiet alone");
    CHECK(run(1000,20,false,false,0)==0,"opt out");
    CHECK(run(1000,20,false,true,900)==0,"missing samples");
    CHECK(run(0xfffffe00u,20,false,true,0)==1,"millis rollover");
}

int main() {
    std::cout << "GLYPH - teste native\n";

    testFieldTools();
    testLocalTime();
    testDistance();
    testWatchHistory();
    testKeyDerivation();
    testMeshtastic();
    testPacketFormat();
    testSender();
    testReplayProtection();
    testKmlParser();
    testMapCore();
    testTrips();
    CHECK(atlasRange(6412,13854,13854),"first DEM cell");
    CHECK(!atlasRange(6411,13853,13854) && !atlasRange(6412,13855,13854),"atlas bounds");
    CHECK(!atlasRange(6412,13855,14000) && !atlasRange(8000,4000,16000),"partial or inverted cell");
    int segments=0;
    atlasCell(0,100,100,0,50,[&](int z,float x,float y,float X,float Y){
        CHECK(fabsf(x-z/100.f)<.001f && x==X && y!=Y,"linear contour"); segments++;
    });
    CHECK(segments==2,"two contours");
    atlasCell(10,10,10,10,50,[&](int,float,float,float,float){segments++;});
    CHECK(segments==2,"flat area");
    atlasCell(0,100,0,100,50,[&](int,float,float,float,float){segments++;});
    CHECK(segments==6,"saddle");
    testSatReport();
    testMedical();
    testSafety();
    testGroupChannel();

    std::cout << "\n----------------------------------------\n";
    if (g_failures == 0) {
        std::cout << "TOATE TESTELE AU TRECUT  (" << g_checks << " verificari)\n";
        return 0;
    }
    std::cout << g_failures << " ESECURI din " << g_checks << " verificari\n";
    return 1;
}
