#pragma once

// Triangle font for the Fractal theme. A glyph is 9 x 7 cells of the face's triangle lattice
// (see tri_clock.h), its top-left cell pointing up. One char per cell: '.' off, '#' the whole
// triangle, '<' / '>' its left / right half (split down the middle, which gives the strokes
// straight vertical edges).
#define TRI_GLYPH_W 9
#define TRI_GLYPH_H 7

// The rows of `c` (digits, and the letters of the month names and TIME / OVER; 'O' is drawn
// as '0'), or NULL for anything else (blank).
const char *const *tri_glyph(char c);
