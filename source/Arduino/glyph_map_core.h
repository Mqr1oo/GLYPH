#pragma once
//file name:glyph_map_core.h
// Tactical map pieces with no hardware dependencies: the relief file the app
// sends (contour lines) and patterned lines (dotted, dashed). Separate header
// so the PC tests can compile it.

#include <stdint.h>
#include <stddef.h>
#include <string.h>

// ---------------------------------------------------------------------------
// Relief: contour lines for the area of a route, made by the app from public
// elevation tiles when the route is sent, kept in flash as /terrain.glc.
//
// Little endian:
//   "GLC1"
//   float32 south, west, north, east     the box the points are spread over
//   uint16  number of lines
//   per line:
//     uint8   flags (bit 0: index contour, every 5th, drawn darker)
//     int16   elevation in metres
//     uint16  number of points
//     points, 4 bytes each: uint16 x (west 0 .. east 65535),
//                           uint16 y (south 0 .. north 65535)
//
// The file is kept in RAM as it is and drawn straight from it: nothing to
// convert, and RAM used is exactly the file size (16 KB at most).
// ---------------------------------------------------------------------------

static const uint8_t GLC_INDEX = 0x01;
static const size_t  GLC_HEADER_BYTES = 4 + 16 + 2;
static const size_t  GLC_LINE_BYTES = 5;

struct GlcBox { float south, west, north, east; };

inline uint16_t glcU16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
inline int16_t  glcI16(const uint8_t *p) { return (int16_t)glcU16(p); }
inline float    glcF32(const uint8_t *p) {
    uint32_t u = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    float f;
    memcpy(&f, &u, 4);
    return f;
}

// Checks the whole file before anything is drawn from it: a line that claims
// more points than the file holds would read past the buffer.
inline bool glcValidate(const uint8_t *buf, size_t len, GlcBox &box, int &lines, int &points) {
    lines = points = 0;
    if (!buf || len < GLC_HEADER_BYTES) return false;
    if (buf[0] != 'G' || buf[1] != 'L' || buf[2] != 'C' || buf[3] != '1') return false;
    box.south = glcF32(buf + 4);
    box.west  = glcF32(buf + 8);
    box.north = glcF32(buf + 12);
    box.east  = glcF32(buf + 16);
    // NaN fails every comparison, so it fails here too.
    if (!(box.south >= -90.0f && box.north <= 90.0f && box.south < box.north)) return false;
    if (!(box.west >= -180.0f && box.east <= 180.0f && box.west < box.east)) return false;

    const int n = glcU16(buf + 20);
    size_t at = GLC_HEADER_BYTES;
    for (int i = 0; i < n; i++) {
        if (at + GLC_LINE_BYTES > len) return false;
        const int count = glcU16(buf + at + 3);
        at += GLC_LINE_BYTES;
        if (count < 2 || (size_t)count * 4 > len - at) return false;
        at += (size_t)count * 4;
        points += count;
    }
    if (at != len) return false;       // trailing bytes: not a file we wrote
    lines = n;
    return true;
}

// fn(flags, elevationM, const uint8_t *pts, count); point i is at pts + 4*i.
// Only call on a buffer glcValidate accepted.
template <typename Fn>
void glcForEachLine(const uint8_t *buf, size_t len, Fn fn) {
    const int n = glcU16(buf + 20);
    size_t at = GLC_HEADER_BYTES;
    for (int i = 0; i < n && at + GLC_LINE_BYTES <= len; i++) {
        const uint8_t flags = buf[at];
        const int16_t elev = glcI16(buf + at + 1);
        const int count = glcU16(buf + at + 3);
        at += GLC_LINE_BYTES;
        fn(flags, elev, buf + at, count);
        at += (size_t)count * 4;
    }
}

inline void glcPointLatLon(const GlcBox &b, const uint8_t *pts, int i, double &lat, double &lon) {
    const uint8_t *p = pts + 4 * i;
    lon = b.west  + (double)glcU16(p)     / 65535.0 * ((double)b.east  - b.west);
    lat = b.south + (double)glcU16(p + 2) / 65535.0 * ((double)b.north - b.south);
}

// ---------------------------------------------------------------------------
// Patterned lines. The map draws three kinds of line on a one-bit screen:
// contours dotted (they read as a light grey), the route still ahead dashed,
// the part already walked solid. A pattern is `on` pixels drawn, `off` skipped;
// the phase carries from one segment to the next so a polyline keeps an even
// rhythm through its corners.
// ---------------------------------------------------------------------------

// Liang-Barsky: cuts the segment to the box. False when none of it is inside.
// Without it a contour from a far corner of a 10 km area, seen at the 200 m
// zoom, would be walked pixel by pixel across thousands of off-screen pixels.
inline bool glyphClipSegment(float &x0, float &y0, float &x1, float &y1,
                             float xmin, float ymin, float xmax, float ymax) {
    float t0 = 0.0f, t1 = 1.0f;
    const float dx = x1 - x0, dy = y1 - y0;
    const float p[4] = { -dx, dx, -dy, dy };
    const float q[4] = { x0 - xmin, xmax - x0, y0 - ymin, ymax - y0 };
    for (int i = 0; i < 4; i++) {
        if (p[i] == 0.0f) {
            if (q[i] < 0.0f) return false;          // parallel and outside
        } else {
            const float t = q[i] / p[i];
            if (p[i] < 0.0f) { if (t > t1) return false; if (t > t0) t0 = t; }
            else             { if (t < t0) return false; if (t < t1) t1 = t; }
        }
    }
    const float nx0 = x0 + t0 * dx, ny0 = y0 + t0 * dy;
    const float nx1 = x0 + t1 * dx, ny1 = y0 + t1 * dy;
    x0 = nx0; y0 = ny0; x1 = nx1; y1 = ny1;
    return true;
}

// Bresenham from (x0,y0) to (x1,y1), plot(x, y) on the "on" pixels. The last
// pixel is left out: it is the first of the next segment, and drawing it twice
// would break the pattern at every corner. Returns the phase to carry on with.
template <typename Plot>
int glyphPatternLine(int x0, int y0, int x1, int y1, int on, int off, int phase, Plot plot) {
    const int period = on + off;
    if (period <= 0 || on <= 0) return phase;
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0;          // negative
    const int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    while (!(x0 == x1 && y0 == y1)) {
        if (phase % period < on) plot(x0, y0);
        phase = (phase + 1) % period;
        const int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
    return phase;
}
