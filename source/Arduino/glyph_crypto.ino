//file name:glyph_crypto.ino
// The team key, from the team name. The ciphers are in glyph_mt_core.h.
// No hardware. It includes its
// own headers so it also builds outside the sketch, against the mbedtls the tests use.
#include <string.h>
#include "mbedtls/md.h"

// Fixed public salt, not a secret: it binds derivation to this application so
// generic precomputed tables do not apply. The 20000 iterations set the guess cost.
static const char* GLYPH_KDF_SALT = "GLYPH-LoRa-KDF-v2";
static const int   GLYPH_KDF_ITERATIONS = 20000;

// PBKDF2 takes ~0.3 s at 80 MHz, so the key is cached until the team name changes.
static byte  cachedKey[32];
static String cachedKeyTeam = "";
static bool   cachedKeyValid = false;

void invalidateTeamKey() {
    cachedKeyValid = false;
}

// Hand-written PBKDF2-HMAC-SHA256, one 32-byte output. mbedtls_pkcs5_pbkdf2_hmac
// is deprecated in mbedtls 3.x and may be missing depending on the ESP32 core.
static int pbkdf2Sha256(const uint8_t* password, size_t passLen,
                        const uint8_t* salt, size_t saltLen,
                        uint32_t iterations, uint8_t* out32) {
    const mbedtls_md_info_t* info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if (!info) return -1;

    mbedtls_md_context_t ctx;
    mbedtls_md_init(&ctx);
    if (mbedtls_md_setup(&ctx, info, 1) != 0) {   // 1 = HMAC mode
        mbedtls_md_free(&ctx);
        return -1;
    }

    uint8_t block[32];
    uint8_t work[32];
    int rc = 0;

    const uint8_t counter[4] = { 0, 0, 0, 1 };
    rc |= mbedtls_md_hmac_starts(&ctx, password, passLen);
    rc |= mbedtls_md_hmac_update(&ctx, salt, saltLen);
    rc |= mbedtls_md_hmac_update(&ctx, counter, 4);
    rc |= mbedtls_md_hmac_finish(&ctx, work);
    memcpy(block, work, 32);

    for (uint32_t i = 1; i < iterations && rc == 0; i++) {
        rc |= mbedtls_md_hmac_reset(&ctx);
        rc |= mbedtls_md_hmac_update(&ctx, work, 32);
        rc |= mbedtls_md_hmac_finish(&ctx, work);
        for (int j = 0; j < 32; j++) block[j] ^= work[j];
    }

    mbedtls_md_free(&ctx);
    if (rc != 0) return -1;

    memcpy(out32, block, 32);
    return 0;
}

void getAESKey(byte* key) {
    String k = (myTeam.length() > 0) ? myTeam : "ALPHA";

    if (cachedKeyValid && cachedKeyTeam == k) {
        memcpy(key, cachedKey, 32);
        return;
    }

    int rc = pbkdf2Sha256((const uint8_t*)k.c_str(), k.length(),
                          (const uint8_t*)GLYPH_KDF_SALT, strlen(GLYPH_KDF_SALT),
                          GLYPH_KDF_ITERATIONS, key);

    if (rc == 0) {
        memcpy(cachedKey, key, 32);
        cachedKeyTeam = k;
        cachedKeyValid = true;
    } else {
        memset(key, 0, 32);
    }
}
