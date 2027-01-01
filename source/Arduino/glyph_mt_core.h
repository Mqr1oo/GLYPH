#pragma once
//file name:glyph_mt_core.h
// Meshtastic on the wire: packet header, the few protobuf messages GLYPH
// needs, and both ciphers (the channel's AES-CTR, and the Curve25519 + AES-CCM
// of direct messages). No hardware, so the PC tests cover all of it.
//
// Written from the published format (firmware 2.7.26 and its .proto files),
// not copied from it. Everything multi-byte on the air is little-endian.

#include <stdint.h>
#include <string.h>

#include "mbedtls/aes.h"
#include "mbedtls/ccm.h"
#include "mbedtls/ecp.h"
#include "mbedtls/md.h"

#include "glyph_mesh_core.h"

// --- The modem: LongFast, what a Meshtastic node uses out of the box ---
static const int     MT_SF            = 11;
static const float   MT_BW_KHZ        = 250.0f;
static const int     MT_CR            = 5;       // 4/5
static const uint8_t MT_SYNC_WORD     = 0x2B;
static const int     MT_PREAMBLE      = 16;
static const float   MT_US915_MHZ     = 906.875f;  // LongFast's slot 20 in the US band

static const uint32_t MT_BROADCAST    = 0xFFFFFFFFu;
static const size_t  MT_HEADER_LEN    = 16;
static const size_t  MT_MAX_PACKET    = 255;
static const size_t  MT_PKC_OVERHEAD  = 12;      // 8 bytes of tag, 4 of nonce
static const size_t  MT_MAX_TEXT      = 190;     // bytes of text in one message

// Port numbers and the error codes GLYPH sends or reads.
enum : uint32_t {
    MT_PORT_TEXT = 1, MT_PORT_POSITION = 3, MT_PORT_NODEINFO = 4, MT_PORT_ROUTING = 5,
    MT_PORT_TELEMETRY = 67, MT_PORT_TRACEROUTE = 70
};
enum : uint32_t { MT_ERR_NONE = 0, MT_ERR_NO_CHANNEL = 6 };

// The default channel: key "AQ==" in the apps stands for these 16 bytes.
// Public by design: everyone on LongFast has it.
static const char    MT_CHANNEL_NAME[] = "LongFast";
static const uint8_t MT_DEFAULT_KEY[16] = {
    0xd4, 0xf1, 0xbb, 0x3a, 0x20, 0x29, 0x07, 0x59,
    0xf0, 0xbc, 0xff, 0xab, 0xcf, 0x4e, 0x69, 0x01
};

inline uint8_t mtChannelHash(const char *name, const uint8_t *key, size_t keyLen) {
    uint8_t h = 0;
    while (*name) h ^= (uint8_t)*name++;
    for (size_t i = 0; i < keyLen; i++) h ^= key[i];
    return h;
}

inline uint32_t mtAirtimeMs(int packetLen) {
    return loraTimeOnAirMs(packetLen, MT_SF, (int)MT_BW_KHZ, MT_CR - 4, MT_PREAMBLE);
}

inline uint32_t mtGet32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
inline void mtPut32(uint8_t *p, uint32_t v) {
    p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF; p[2] = (v >> 16) & 0xFF; p[3] = v >> 24;
}

// ---------------------------------------------------------------- header
struct MtHeader {
    uint32_t to = MT_BROADCAST;
    uint32_t from = 0;
    uint32_t id = 0;
    uint8_t  hopLimit = 3;
    uint8_t  hopStart = 3;
    bool     wantAck = false;
    bool     viaMqtt = false;
    uint8_t  channel = 0;      // channel hash; 0 marks a direct message with a public key
    uint8_t  nextHop = 0;
    uint8_t  relay = 0;        // last byte of whoever sent this copy
};

inline bool mtReadHeader(const uint8_t *p, size_t len, MtHeader &h) {
    if (len < MT_HEADER_LEN) return false;
    h.to   = mtGet32(p);
    h.from = mtGet32(p + 4);
    h.id   = mtGet32(p + 8);
    h.hopLimit = p[12] & 0x07;
    h.wantAck  = p[12] & 0x08;
    h.viaMqtt  = p[12] & 0x10;
    h.hopStart = p[12] >> 5;
    h.channel  = p[13];
    h.nextHop  = p[14];
    h.relay    = p[15];
    return h.from != 0 && h.from != MT_BROADCAST && h.to != 0;
}

inline void mtWriteHeader(uint8_t *p, const MtHeader &h) {
    mtPut32(p, h.to);
    mtPut32(p + 4, h.from);
    mtPut32(p + 8, h.id);
    p[12] = (uint8_t)((h.hopLimit & 7) | (h.wantAck ? 8 : 0) | (h.viaMqtt ? 0x10 : 0) | ((h.hopStart & 7) << 5));
    p[13] = h.channel;
    p[14] = h.nextHop;
    p[15] = h.relay;
}

// ---------------------------------------------------------------- protobuf
// Only what the messages below need: varint, fixed32 and bytes.
struct MtWriter {
    uint8_t *buf;
    size_t   cap;
    size_t   len = 0;
    bool     ok = true;
    MtWriter(uint8_t *b, size_t c) : buf(b), cap(c) {}

    void byte1(uint8_t b) { if (len < cap) buf[len++] = b; else ok = false; }
    void varint(uint32_t v) {
        while (v >= 0x80) { byte1((uint8_t)(v | 0x80)); v >>= 7; }
        byte1((uint8_t)v);
    }
    void u32(uint32_t field, uint32_t v)   { varint(field << 3); varint(v); }
    void fixed(uint32_t field, uint32_t v) {
        varint((field << 3) | 5);
        for (int i = 0; i < 4; i++) byte1((uint8_t)(v >> (8 * i)));
    }
    void bytes(uint32_t field, const void *p, size_t n) {
        varint((field << 3) | 2);
        varint((uint32_t)n);
        for (size_t i = 0; i < n; i++) byte1(((const uint8_t *)p)[i]);
    }
};

struct MtReader {
    const uint8_t *p, *end;
    bool ok = true;
    // The field read by next(): its number, and its value or its bytes.
    uint32_t field = 0, wire = 0, value = 0;
    const uint8_t *data = nullptr;
    size_t size = 0;
    MtReader(const uint8_t *b, size_t n) : p(b), end(b + n) {}

    bool varint(uint32_t &out) {
        uint64_t v = 0;
        for (int shift = 0; shift < 70; shift += 7) {
            if (p >= end) return false;
            const uint8_t b = *p++;
            if (shift < 64) v |= (uint64_t)(b & 0x7F) << shift;
            if (!(b & 0x80)) { out = (uint32_t)v; return true; }
        }
        return false;
    }

    // False at the end, and with ok == false when the bytes make no sense.
    bool next() {
        if (p >= end) return false;
        uint32_t tag;
        if (!varint(tag)) { ok = false; return false; }
        field = tag >> 3;
        wire = tag & 7;
        data = nullptr; size = 0; value = 0;
        bool good = field != 0;
        if (good) switch (wire) {
            case 0: good = varint(value); break;
            case 1: good = (end - p) >= 8; if (good) p += 8; break;
            case 2: {
                uint32_t n;
                good = varint(n) && n <= (uint32_t)(end - p);
                if (good) { data = p; size = n; p += n; }
                break;
            }
            case 5: good = (end - p) >= 4; if (good) { value = mtGet32(p); p += 4; } break;
            default: good = false;
        }
        if (!good) ok = false;
        return good;
    }
};

// The envelope inside every decrypted packet.
struct MtData {
    uint32_t port = 0;
    const uint8_t *payload = nullptr;
    size_t   len = 0;
    bool     wantResponse = false;
    uint32_t requestId = 0;
};

inline bool mtParseData(const uint8_t *buf, size_t len, MtData &d) {
    d = MtData();
    MtReader r(buf, len);
    while (r.next()) {
        if (r.field == 1 && r.wire == 0) d.port = r.value;
        else if (r.field == 2 && r.wire == 2) { d.payload = r.data; d.len = r.size; }
        else if (r.field == 3 && r.wire == 0) d.wantResponse |= r.value != 0;
        else if (r.field == 6 && r.wire == 5) d.requestId = r.value;
        else if (r.field == 9 && r.wire == 0) d.wantResponse |= (r.value & 2) != 0;
    }
    return r.ok && d.port != 0;
}

// 0 when it does not fit. The bitfield's first bit would allow gateways to
// put the message on the internet (MQTT): only when the user said so.
inline size_t mtBuildData(uint8_t *out, size_t cap, uint32_t port, const void *payload, size_t n,
                          bool wantResponse = false, uint32_t requestId = 0, bool okToMqtt = false) {
    MtWriter w(out, cap);
    w.u32(1, port);
    w.bytes(2, payload, n);
    if (wantResponse) w.u32(3, 1);
    if (requestId) w.fixed(6, requestId);
    w.u32(9, (wantResponse ? 2 : 0) | (okToMqtt ? 1 : 0));
    return w.ok ? w.len : 0;
}

// Who a node is: NodeInfo's User.
struct MtUser {
    char    longName[40] = "";
    char    shortName[6] = "";
    bool    hasKey = false;
    uint8_t key[32] = {0};
};

// How much of a UTF-8 text fits in max bytes without cutting a character.
inline size_t mtUtf8Cut(const char *s, size_t len, size_t max) {
    if (len <= max) return len;
    size_t n = max;
    while (n > 0 && ((uint8_t)s[n] & 0xC0) == 0x80) n--;
    return n;
}

inline void mtCopyText(char *out, size_t cap, const uint8_t *in, size_t n) {
    n = mtUtf8Cut((const char *)in, n, cap - 1);
    memcpy(out, in, n);
    out[n] = 0;
}

inline bool mtParseUser(const uint8_t *buf, size_t len, MtUser &u) {
    u = MtUser();
    MtReader r(buf, len);
    while (r.next()) {
        if (r.wire != 2) continue;
        if (r.field == 2) mtCopyText(u.longName, sizeof(u.longName), r.data, r.size);
        else if (r.field == 3) mtCopyText(u.shortName, sizeof(u.shortName), r.data, r.size);
        else if (r.field == 8 && r.size == 32) { memcpy(u.key, r.data, 32); u.hasKey = true; }
    }
    return r.ok;
}

inline size_t mtBuildUser(uint8_t *out, size_t cap, uint32_t num, const char *longName,
                          const char *shortName, const uint8_t *pubKey) {
    char id[12];
    snprintf(id, sizeof(id), "!%08lx", (unsigned long)num);
    MtWriter w(out, cap);
    w.bytes(1, id, strlen(id));
    w.bytes(2, longName, strlen(longName));
    w.bytes(3, shortName, strlen(shortName));
    w.u32(5, 255);                       // PRIVATE_HW: not one of their boards
    if (pubKey) w.bytes(8, pubKey, 32);
    w.u32(9, 0);                         // someone reads the messages sent to it
    return w.ok ? w.len : 0;
}

// Routing: field 3 is the error, 0 for "received".
inline size_t mtBuildRouting(uint8_t *out, size_t cap, uint32_t error) {
    MtWriter w(out, cap);
    w.u32(3, error);
    return w.ok ? w.len : 0;
}
inline uint32_t mtParseRoutingError(const uint8_t *buf, size_t len) {
    uint32_t err = 0;
    MtReader r(buf, len);
    while (r.next()) if (r.field == 3 && r.wire == 0) err = r.value;
    return err;
}

// --- Position ---
struct MtPosition {
    bool    valid = false;
    int32_t lat = 0, lon = 0;            // 1e-7 degrees
};
inline bool mtParsePosition(const uint8_t *buf, size_t len, MtPosition &p) {
    p = MtPosition();
    bool la = false, lo = false;
    MtReader r(buf, len);
    while (r.next()) {
        if (r.wire != 5) continue;
        if (r.field == 1) { p.lat = (int32_t)r.value; la = true; }
        else if (r.field == 2) { p.lon = (int32_t)r.value; lo = true; }
    }
    p.valid = r.ok && la && lo && (p.lat != 0 || p.lon != 0)
           && p.lat >= -900000000 && p.lat <= 900000000 && p.lon >= -1800000000 && p.lon <= 1800000000;
    return p.valid;
}

// A coordinate blurred to its first bits, in the middle of what they cover:
// 13 bits is a square of about 5 km, Meshtastic's own choice for the public
// channel.
inline int32_t mtBlur(int32_t v, int bits) {
    if (bits >= 32) return v;
    uint32_t u = (uint32_t)v & (0xFFFFFFFFu << (32 - bits));
    return (int32_t)(u + (1u << (31 - bits)));
}
inline size_t mtBuildPosition(uint8_t *out, size_t cap, int32_t lat, int32_t lon, uint32_t time, int bits) {
    MtWriter w(out, cap);
    w.fixed(1, (uint32_t)mtBlur(lat, bits));
    w.fixed(2, (uint32_t)mtBlur(lon, bits));
    if (time) w.fixed(4, time);
    w.u32(23, (uint32_t)bits);
    return w.ok ? w.len : 0;
}

// --- Telemetry: the battery and how long it has been on ---
inline size_t mtBuildTelemetry(uint8_t *out, size_t cap, uint32_t time, uint32_t battery,
                               float volts, float airPercent, uint32_t uptimeS) {
    uint8_t dev[32];
    uint32_t v, a;
    memcpy(&v, &volts, 4);
    memcpy(&a, &airPercent, 4);
    MtWriter d(dev, sizeof(dev));
    d.u32(1, battery);
    d.fixed(2, v);
    d.fixed(4, a);
    d.u32(5, uptimeS);
    MtWriter w(out, cap);
    if (time) w.fixed(1, time);
    w.bytes(2, dev, d.len);
    return w.ok && d.ok ? w.len : 0;
}

// --- Traceroute ---
// Every node on the way writes itself and how well it heard the packet into
// the payload. data is the decrypted Data message, grown in place; returns
// the new length, or 0 to leave the packet as it came. back: this is the
// answer on its way home. num 0 writes the signal alone (the destination).
inline size_t mtTraceAdd(uint8_t *data, size_t len, size_t cap, const MtData &d, bool back,
                         uint32_t num, float snr) {
    if (!d.payload || d.payload < data + 2 || d.payload + d.len > data + len) return 0;
    uint8_t add[24];
    MtWriter w(add, sizeof(add));
    if (num) { uint8_t n[4]; mtPut32(n, num); w.bytes(back ? 3 : 1, n, 4); }
    uint8_t s[10];
    size_t sn = 0;
    uint64_t v = (uint64_t)(int64_t)(int)(snr * 4);          // negative: ten bytes, as protobuf has it
    do { s[sn++] = (uint8_t)((v & 0x7F) | (v > 0x7F ? 0x80 : 0)); v >>= 7; } while (v);
    w.bytes(back ? 4 : 2, s, sn);
    const size_t at = (size_t)(d.payload - data);
    // One-byte lengths only: a longer trace has crossed more hops than exist.
    if (!w.ok || d.len + w.len > 127 || data[at - 1] != d.len || len + w.len > cap) return 0;
    memmove(data + at + d.len + w.len, data + at + d.len, len - at - d.len);
    memcpy(data + at + d.len, add, w.len);
    data[at - 1] = (uint8_t)(d.len + w.len);
    return len + w.len;
}

// ---------------------------------------------------------------- ciphers
// Nonce: packet id (8 bytes), sender (4), zeros. A direct message puts four
// random bytes over the upper half of the id.
inline void mtNonce(uint8_t nonce[16], uint32_t from, uint32_t id, uint32_t extra = 0) {
    memset(nonce, 0, 16);
    mtPut32(nonce, id);
    mtPut32(nonce + 4, extra);
    mtPut32(nonce + 8, from);
}

// The channel's cipher, in place; the same call encrypts and decrypts.
inline bool mtCrypt(const uint8_t *key, size_t keyLen, uint32_t from, uint32_t id,
                    uint8_t *buf, size_t len) {
    uint8_t nonce[16], stream[16];
    size_t off = 0;
    mtNonce(nonce, from, id);
    mbedtls_aes_context aes;
    mbedtls_aes_init(&aes);
    int rc = mbedtls_aes_setkey_enc(&aes, key, (unsigned)(keyLen * 8));
    if (rc == 0) rc = mbedtls_aes_crypt_ctr(&aes, len, &off, nonce, stream, buf, buf);
    mbedtls_aes_free(&aes);
    return rc == 0;
}

inline int mtRandom(void *, unsigned char *out, size_t n) {
    for (size_t i = 0; i < n; i++) out[i] = (unsigned char)(esp_random() & 0xFF);
    return 0;
}

// X25519: priv * point, or priv * base when point is null (the public key).
inline bool mtX25519(const uint8_t priv[32], const uint8_t *point, uint8_t out[32]) {
    uint8_t k[32];
    memcpy(k, priv, 32);
    k[0] &= 248; k[31] &= 127; k[31] |= 64;
    uint8_t x[32];
    if (point) { memcpy(x, point, 32); x[31] &= 127; }

    mbedtls_ecp_group grp;
    mbedtls_ecp_point P, R;
    mbedtls_mpi d;
    mbedtls_ecp_group_init(&grp);
    mbedtls_ecp_point_init(&P);
    mbedtls_ecp_point_init(&R);
    mbedtls_mpi_init(&d);
    size_t n = 0;
    int rc = mbedtls_ecp_group_load(&grp, MBEDTLS_ECP_DP_CURVE25519);
    if (rc == 0) rc = mbedtls_mpi_read_binary_le(&d, k, 32);
    if (rc == 0 && point) rc = mbedtls_ecp_point_read_binary(&grp, &P, x, 32);
    if (rc == 0) rc = mbedtls_ecp_mul(&grp, &R, &d, point ? &P : &grp.G, mtRandom, nullptr);
    if (rc == 0) rc = mbedtls_ecp_point_write_binary(&grp, &R, MBEDTLS_ECP_PF_UNCOMPRESSED, &n, out, 32);
    mbedtls_mpi_free(&d);
    mbedtls_ecp_point_free(&R);
    mbedtls_ecp_point_free(&P);
    mbedtls_ecp_group_free(&grp);
    memset(k, 0, sizeof(k));
    if (rc != 0 || n != 32) return false;
    uint8_t any = 0;
    for (int i = 0; i < 32; i++) any |= out[i];
    return any != 0;                     // all zero: a point nobody honest sends
}

// The key two nodes share: SHA-256 of the X25519 secret. About a tenth of a
// second on the ESP32, so the caller keeps it per node.
inline bool mtSharedKey(const uint8_t priv[32], const uint8_t theirPub[32], uint8_t key[32]) {
    uint8_t secret[32];
    if (!mtX25519(priv, theirPub, secret)) return false;
    const int rc = mbedtls_md(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), secret, 32, key);
    memset(secret, 0, sizeof(secret));
    return rc == 0;
}

// out gets len + MT_PKC_OVERHEAD bytes.
inline bool mtSealDirect(const uint8_t shared[32], uint32_t from, uint32_t id, uint32_t extra,
                         const uint8_t *in, size_t len, uint8_t *out) {
    uint8_t nonce[16];
    mtNonce(nonce, from, id, extra);
    mbedtls_ccm_context ccm;
    mbedtls_ccm_init(&ccm);
    int rc = mbedtls_ccm_setkey(&ccm, MBEDTLS_CIPHER_ID_AES, shared, 256);
    if (rc == 0) rc = mbedtls_ccm_encrypt_and_tag(&ccm, len, nonce, 13, nullptr, 0, in, out, out + len, 8);
    mbedtls_ccm_free(&ccm);
    mtPut32(out + len + 8, extra);
    return rc == 0;
}

// out gets len - MT_PKC_OVERHEAD bytes; false when it is not from that node.
inline bool mtOpenDirect(const uint8_t shared[32], uint32_t from, uint32_t id,
                         const uint8_t *in, size_t len, uint8_t *out) {
    if (len <= MT_PKC_OVERHEAD) return false;
    const size_t n = len - MT_PKC_OVERHEAD;
    uint8_t nonce[16];
    mtNonce(nonce, from, id, mtGet32(in + n + 8));
    mbedtls_ccm_context ccm;
    mbedtls_ccm_init(&ccm);
    int rc = mbedtls_ccm_setkey(&ccm, MBEDTLS_CIPHER_ID_AES, shared, 256);
    if (rc == 0) rc = mbedtls_ccm_auth_decrypt(&ccm, n, nonce, 13, nullptr, 0, in, out, in + n, 8);
    mbedtls_ccm_free(&ccm);
    return rc == 0;
}

// ---------------------------------------------------------------- timing
// How long a client waits before it relays: after the routers' window, and
// the better it heard the packet the more slots it draws from.
inline uint32_t mtRelayDelayMs(float snr, uint32_t rnd) {
    const uint32_t SLOT_MS = 28;
    float s = snr < -20.0f ? -20.0f : (snr > 10.0f ? 10.0f : snr);
    const int cw = 3 + (int)((s + 20.0f) * 5.0f / 30.0f);      // 3..8
    return 2 * 8 * SLOT_MS + (rnd % (1u << cw)) * SLOT_MS;
}

// ---------------------------------------------------------------- text
// What the e-paper font can show: ASCII. Romanian and the common Latin
// letters lose their accents, typographic marks become plain ones, and
// anything else (emoji) becomes one '*'. The phone gets the original.
inline char mtFoldChar(uint32_t c) {
    static const struct { uint16_t from, to; char c; } MAP[] = {
        {0xC0,0xC6,'A'},{0xC7,0xC7,'C'},{0xC8,0xCB,'E'},{0xCC,0xCF,'I'},{0xD1,0xD1,'N'},
        {0xD2,0xD6,'O'},{0xD8,0xD8,'O'},{0xD9,0xDC,'U'},{0xDF,0xDF,'s'},
        {0xE0,0xE6,'a'},{0xE7,0xE7,'c'},{0xE8,0xEB,'e'},{0xEC,0xEF,'i'},{0xF1,0xF1,'n'},
        {0xF2,0xF6,'o'},{0xF8,0xF8,'o'},{0xF9,0xFC,'u'},
        {0x102,0x102,'A'},{0x103,0x103,'a'},{0x104,0x104,'A'},{0x105,0x105,'a'},
        {0x106,0x106,'C'},{0x107,0x107,'c'},{0x10C,0x10C,'C'},{0x10D,0x10D,'c'},
        {0x118,0x118,'E'},{0x119,0x119,'e'},{0x141,0x141,'L'},{0x142,0x142,'l'},
        {0x150,0x150,'O'},{0x151,0x151,'o'},{0x15E,0x15E,'S'},{0x15F,0x15F,'s'},
        {0x160,0x160,'S'},{0x161,0x161,'s'},{0x162,0x162,'T'},{0x163,0x163,'t'},
        {0x170,0x170,'U'},{0x171,0x171,'u'},{0x17D,0x17D,'Z'},{0x17E,0x17E,'z'},
        {0x218,0x218,'S'},{0x219,0x219,'s'},{0x21A,0x21A,'T'},{0x21B,0x21B,'t'},
        {0x2010,0x2015,'-'},{0x2018,0x201B,'\''},{0x201C,0x201F,'"'},{0x2026,0x2026,'.'}
    };
    if (c < 0x80) return c >= 0x20 && c != 0x7F ? (char)c : ' ';
    for (const auto &m : MAP) if (c >= m.from && c <= m.to) return m.c;
    return '*';
}

// out never needs more room than in.
inline void mtFoldText(const char *in, char *out, size_t cap) {
    size_t n = 0;
    const uint8_t *p = (const uint8_t *)in;
    while (*p && n + 1 < cap) {
        uint32_t c = *p++;
        int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        if (more) {
            c &= 0x3F >> more;
            while (more-- > 0 && (*p & 0xC0) == 0x80) c = (c << 6) | (*p++ & 0x3F);
        }
        if (c == 0x200D || (c >= 0xFE00 && c <= 0xFE0F)) continue;   // emoji glue
        out[n++] = mtFoldChar(c);
    }
    out[n] = 0;
}
