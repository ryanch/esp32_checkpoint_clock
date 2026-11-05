#include "seg_font.h"

#define A (1 << 0)
#define B (1 << 1)
#define C (1 << 2)
#define D (1 << 3)
#define E (1 << 4)
#define F (1 << 5)
#define G1 (1 << 6)
#define G2 (1 << 7)
#define H (1 << 8)
#define I (1 << 9)
#define J (1 << 10)
#define K (1 << 11)
#define L (1 << 12)
#define M (1 << 13)
#define G G1  // 7-segment middle bar

const seg_bar seg7_bars[SEG7_COUNT] = {
  {0, 0, 1, 0, 1.15f, false},      // a
  {1, 0, 1, 0.5f, 1.15f, false},   // b
  {1, 0.5f, 1, 1, 1.15f, false},   // c
  {0, 1, 1, 1, 1.15f, false},      // d
  {0, 0.5f, 0, 1, 1.15f, false},   // e
  {0, 0, 0, 0.5f, 1.15f, false},   // f
  {0, 0.5f, 1, 0.5f, 1.15f, false},  // g
};

const seg_bar seg14_bars[SEG14_COUNT] = {
  {0, 0, 1, 0, 1.15f, false},            // A
  {1, 0, 1, 0.5f, 1.15f, false},         // B
  {1, 0.5f, 1, 1, 1.15f, false},         // C
  {0, 1, 1, 1, 1.15f, false},            // D
  {0, 0.5f, 0, 1, 1.15f, false},         // E
  {0, 0, 0, 0.5f, 1.15f, false},         // F
  {0, 0.5f, 0.5f, 0.5f, 1.15f, false},   // G1
  {0.5f, 0.5f, 1, 0.5f, 1.15f, false},   // G2
  {0, 0, 0.5f, 0.5f, 2.4f, true},        // H
  {0.5f, 0, 0.5f, 0.5f, 2.0f, false},    // I
  {1, 0, 0.5f, 0.5f, 2.4f, true},        // J
  {0.5f, 0.5f, 0, 1, 2.4f, true},        // K
  {0.5f, 0.5f, 0.5f, 1, 2.0f, false},    // L
  {0.5f, 0.5f, 1, 1, 2.4f, true},        // M
};

static const uint8_t digits7[10] = {
  A | B | C | D | E | F,      // 0
  B | C,                      // 1
  A | B | D | E | G,          // 2
  A | B | C | D | G,          // 3
  B | C | F | G,              // 4
  A | C | D | F | G,          // 5
  A | C | D | E | F | G,      // 6
  A | B | C,                  // 7
  A | B | C | D | E | F | G,  // 8
  A | B | C | D | F | G,      // 9
};

static const uint16_t letters14[26] = {
  A | B | C | E | F | G1 | G2,  // A
  A | B | C | D | G2 | I | L,   // B
  A | D | E | F,                // C
  A | B | C | D | I | L,        // D
  A | D | E | F | G1,           // E
  A | E | F | G1,               // F
  A | C | D | E | F | G2,       // G
  B | C | E | F | G1 | G2,      // H
  A | D | I | L,                // I
  B | C | D | E,                // J
  E | F | G1 | J | M,           // K
  D | E | F,                    // L
  B | C | E | F | H | J,        // M
  B | C | E | F | H | M,        // N
  A | B | C | D | E | F,        // O
  A | B | E | F | G1 | G2,      // P
  A | B | C | D | E | F | M,    // Q
  A | B | E | F | G1 | G2 | M,  // R
  A | C | D | F | G1 | G2,      // S
  A | I | L,                    // T
  B | C | D | E | F,            // U
  E | F | K | J,                // V
  B | C | E | F | K | M,        // W
  H | J | K | M,                // X
  H | J | L,                    // Y
  A | D | J | K,                // Z
};

uint16_t seg_mask(char c, bool letters) {
  if (c >= '0' && c <= '9') {
    const uint16_t m = digits7[c - '0'];
    // In 14 segments the middle bar is two halves.
    return letters && (m & G) ? (uint16_t)(m | G2) : m;
  }
  if (letters && c >= 'A' && c <= 'Z') return letters14[c - 'A'];
  return 0;
}
