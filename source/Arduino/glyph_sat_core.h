// glyph_sat_core.h - the 16-byte report GLYPH sends through a satellite modem
// (an SOS, an "I'm OK", a check-in), and the key that seals it. Pure: no
// Arduino, so the native tests (test/test_main.cpp) run exactly this code, and
// sos-worker/ opens the same bytes on the other side.
//
// A report is 12 bytes (SatReport, little-endian) followed by the 4 check
// bytes "GLY1", encrypted as one AES-128 block. Changing any bit of the 16
// bytes scrambles the whole block on decryption, so a report whose check bytes
// don't come back is rejected: a forged or damaged one passes once in 4
// billion. Satellite data is paid by the message (Iridium: per 50 bytes), so
// one block is all a report costs.
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include "mbedtls/aes.h"
#include "mbedtls/md.h"

enum SatReportType : uint8_t {
    SAT_SOS     = 1,
    SAT_OK      = 2,   // "I'm OK", after an SOS or on its own
    SAT_CANCEL  = 3,   // the SOS was a mistake
    SAT_CHECKIN = 4,   // routine position
};

struct __attribute__((packed)) SatReport {
    int32_t  lat_e6;    // degrees x 1,000,000
    int32_t  lon_e6;
    uint16_t counter;   // one more for every report, so repeats show
    uint8_t  type;      // SatReportType
    uint8_t  battery;   // bits 0-6: percent; bit 7: lat/lon are from a GPS fix
};
static_assert(sizeof(SatReport) == 12, "a report must stay 12 bytes");

static const size_t  SAT_BLOCK_LEN = 16;
static const uint8_t SAT_CHECK[4] = { 'G', 'L', 'Y', '1' };
static const uint8_t SAT_FIX_BIT = 0x80;

// fix: the position is from a GPS fix now, not the last one known.
inline SatReport satMakeReport(uint8_t type, double lat, double lon, bool fix,
                               int batteryPct, uint16_t counter) {
    SatReport r;
    r.lat_e6 = (int32_t)lround(lat * 1e6);
    r.lon_e6 = (int32_t)lround(lon * 1e6);
    r.counter = counter;
    r.type = type;
    if (batteryPct < 0) batteryPct = 0;
    if (batteryPct > 100) batteryPct = 100;
    r.battery = (uint8_t)batteryPct | (fix ? SAT_FIX_BIT : 0);
    return r;
}

// The satellite key is made from the team key (getAESKey), so a GLYPH needs no
// extra setup; it stays separate so the server that opens reports never holds
// the key that reads the team's radio messages. sos-worker/key.mjs prints it.
inline bool satDeriveKey(const uint8_t teamKey[32], uint8_t out[16]) {
    const mbedtls_md_info_t* info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if (!info) return false;
    static const char LABEL[] = "GLYPH-SAT-1";
    uint8_t full[32];
    if (mbedtls_md_hmac(info, teamKey, 32, (const uint8_t*)LABEL, sizeof(LABEL) - 1, full) != 0) return false;
    memcpy(out, full, 16);
    return true;
}

inline bool satSeal(const SatReport& r, const uint8_t key[16], uint8_t out[SAT_BLOCK_LEN]) {
    uint8_t block[SAT_BLOCK_LEN];
    memcpy(block, &r, sizeof(r));
    memcpy(block + sizeof(r), SAT_CHECK, sizeof(SAT_CHECK));
    mbedtls_aes_context aes;
    mbedtls_aes_init(&aes);
    int rc = mbedtls_aes_setkey_enc(&aes, key, 128);
    if (rc == 0) rc = mbedtls_aes_crypt_ecb(&aes, MBEDTLS_AES_ENCRYPT, block, out);
    mbedtls_aes_free(&aes);
    return rc == 0;
}

// False when the block wasn't sealed with this key, or was changed on the way.
inline bool satOpen(const uint8_t in[SAT_BLOCK_LEN], const uint8_t key[16], SatReport& r) {
    uint8_t block[SAT_BLOCK_LEN];
    mbedtls_aes_context aes;
    mbedtls_aes_init(&aes);
    int rc = mbedtls_aes_setkey_dec(&aes, key, 128);
    if (rc == 0) rc = mbedtls_aes_crypt_ecb(&aes, MBEDTLS_AES_DECRYPT, in, block);
    mbedtls_aes_free(&aes);
    if (rc != 0 || memcmp(block + sizeof(SatReport), SAT_CHECK, sizeof(SAT_CHECK)) != 0) return false;
    memcpy(&r, block, sizeof(r));
    return true;
}
