#pragma once
#include <stdint.h>
#include <math.h>

// Reverse only the display cache. A break BEFORE i becomes a break before n-i.
template<class Point>
void reverseTrail(Point *p, int n) {
    for (int i = 0; i < n/2; ++i) {
        Point tmp = p[i]; p[i] = p[n-1-i]; p[n-1-i] = tmp;
    }
    for (int i = n-1; i > 0; --i) p[i].newSegment = p[i-1].newSegment;
    if (n) p[0].newSegment = true;
}

inline float dewPointC(float temp, float rh) {
    if (!isfinite(temp) || temp < -40 || temp > 60 || !(rh > 0 && rh <= 100)) return NAN;
    const float g = logf(rh/100) + 17.62f*temp/(243.12f+temp);
    return 243.12f*g/(17.62f-g);
}

struct FieldDrain {
    int start = -1, prev = -1, mode = -1, minutes = -1;
    uint32_t since = 0, last = 0;
    void sample(uint32_t now, int pct, int power, bool blocked) {
        if (blocked || pct < 0 || pct > 100) { start = minutes = -1; return; }
        if (start < 0 || power != mode || now-last > 180000 || pct > prev+1 ||
            pct < prev-4 || now-since > 21600000) {
            start = pct; since = now; mode = power;
        }
        prev = pct; last = now;
        const int drop = start-pct;
        const int elapsed = (now-since)/60000;
        minutes = elapsed >= 30 && drop >= 4 && pct > 20 ?
            ((pct-20)*elapsed/drop/10)*10 : -1;
    }
};
