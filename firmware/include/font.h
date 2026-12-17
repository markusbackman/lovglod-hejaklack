#pragma once
#include <stdint.h>

// One glyph in a 4-bit anti-aliased font table (tools/make_fonts.py).
// Bitmaps are row-major, two pixels per byte (high nibble first), each row
// padded to a whole byte. Offsets are relative to the baseline origin.
struct Glyph {
    uint16_t cp;        // Unicode code point
    int8_t   x;         // left edge relative to the pen
    int8_t   y;         // top edge relative to the baseline (negative = above)
    uint8_t  w, h;
    uint8_t  adv;       // pen advance
    uint32_t off;       // into Font::bits
};

struct Font {
    const Glyph   *glyphs;      // sorted by code point
    uint16_t       count;
    const uint8_t *bits;
    uint8_t        px;          // em size in physical pixels
    int8_t         midToBase;   // baseline sits this far below the em middle
};

// Order matches FONTS in tools/make_fonts.py.
enum FontId : uint8_t { F_A30, F_A34, F_A40, F_A56, F_A64, F_A96, F_A120, F_B18, F_B20 };
