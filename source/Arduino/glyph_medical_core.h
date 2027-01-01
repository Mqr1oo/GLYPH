// glyph_medical_core.h - the medical card's text layout. Pure: no Arduino, so
// the native tests (test/test_main.cpp) run exactly this code.
#pragma once

#include <stddef.h>
#include <string.h>

enum MedField { MED_NAME, MED_BLOOD, MED_ALLERGY, MED_CONDITION, MED_CONTACT, MED_FIELDS };

// The longest text kept for each field; the app uses the same limits.
static const size_t MED_MAX[MED_FIELDS] = { 24, 8, 76, 76, 32 };

// How many characters of s go on a line of `width`: whole words when one
// fits, else the word is cut. `next` is where the following line starts.
inline size_t medLineLength(const char *s, size_t width, size_t &next) {
    const size_t len = strlen(s);
    if (len <= width) { next = len; return len; }
    size_t cut = width;
    while (cut > 0 && s[cut] != ' ') cut--;
    if (cut == 0) { next = width; return width; }
    next = cut + 1;
    return cut;
}
