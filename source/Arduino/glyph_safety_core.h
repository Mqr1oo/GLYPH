// glyph_safety_core.h - the safety timer's state. Pure: no Arduino, so the
// native tests (test/test_main.cpp) run exactly this code.
#pragma once

#include <stdint.h>

enum SafetyPhase : uint8_t { SAFE_OFF, SAFE_RUNNING, SAFE_ASKING, SAFE_ALARM };

static const uint32_t SAFETY_ASK_MS = 3UL * 60UL * 1000UL;      // to answer "are you OK?"
static const uint32_t SAFETY_MAX_MIN = 24UL * 60UL;

// Counts only the time that passed between two looks, never a clock: the GPS
// or the phone setting the time cannot fire it.
struct SafetyTimer {
    uint32_t    magic;
    uint32_t    leftMs;
    SafetyPhase phase;

    void start(uint32_t minutes) {
        if (minutes == 0) { stop(); return; }
        leftMs = (minutes > SAFETY_MAX_MIN ? SAFETY_MAX_MIN : minutes) * 60000UL;
        phase = SAFE_RUNNING;
    }
    void stop() { phase = SAFE_OFF; leftMs = 0; }
    bool on() const { return phase == SAFE_RUNNING || phase == SAFE_ASKING; }

    // True when the phase changed.
    bool pass(uint32_t ms) {
        if (!on()) return false;
        if (ms < leftMs) { leftMs -= ms; return false; }
        if (phase == SAFE_RUNNING) { phase = SAFE_ASKING; leftMs = SAFETY_ASK_MS; }
        else { phase = SAFE_ALARM; leftMs = 0; }
        return true;
    }
};
