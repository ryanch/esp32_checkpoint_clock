#pragma once

#include <stdint.h>

// Segment font for the Rocks theme. Digits are 7-segment (a-g = bits 0-6); letters are
// 14-segment (bits: 0 A top, 1 B upper right, 2 C lower right, 3 D bottom, 4 E lower left,
// 5 F upper left, 6 G1 middle left, 7 G2 middle right, 8 H upper-left diagonal, 9 I upper
// middle, 10 J upper-right diagonal, 11 K lower-left diagonal, 12 L lower middle, 13 M
// lower-right diagonal). The first six bits mean the same in both.
#define SEG7_COUNT 7
#define SEG14_COUNT 14
#define SEG_MAX SEG14_COUNT

// A segment's centreline in the unit box (0,0 top left to 1,1 bottom right, inset by half
// a bar), and how far each end is pulled back, in half bar widths.
struct seg_bar {
  float x0, y0, x1, y1;
  float pad;
  bool diag;
};

extern const seg_bar seg7_bars[SEG7_COUNT];
extern const seg_bar seg14_bars[SEG14_COUNT];

// Segments lit for `c` in a 7-segment (digits only) or 14-segment (digits and 'A'-'Z')
// character; 0 for anything else (blank).
uint16_t seg_mask(char c, bool letters);
