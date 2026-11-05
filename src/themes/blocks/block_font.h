#pragma once

#include <stdint.h>

// Block font for the Blocks theme: each glyph is 5 x 7 cells, one byte per row with
// the low 5 bits used (bit 4 = left column).
#define BLOCK_FONT_W 5
#define BLOCK_FONT_H 7

extern const uint8_t block_digits[10][BLOCK_FONT_H];
extern const uint8_t block_letters[26][BLOCK_FONT_H];

// Rows of the glyph for '0'-'9' or 'A'-'Z'; NULL for anything else (blank).
const uint8_t *block_glyph(char c);
