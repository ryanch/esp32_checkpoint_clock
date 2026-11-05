#pragma once

#include <stdint.h>
#include "lvgl.h"

// Falling-block face for the Blocks theme: characters drawn in square blocks, with
// pieces falling in front and stacking up in a well at the bottom. When a
// character changes, a falling piece knocks the old one out and single blocks rain
// down to build the new one (a blank slot skips the knock-out and just rains in).
//
// The screen is a 30 x 20 grid of 16 px cells; each glyph is 5 x 7 cells.

#define BLOCK_MAX_SLOTS 5

// Where one character goes: its top-left grid cell and its colour.
struct block_slot {
  int8_t col, top;
  uint32_t color;
};

struct block_layout {
  int count;                  // characters, up to BLOCK_MAX_SLOTS
  const block_slot *slots;
  int8_t colon_col;           // column of the colon (next to slot 0's rows); -1 = none
  bool well;                  // idle pieces stacking up in the bottom rows
  uint8_t rain_gap;           // ticks (40 ms) between rain blocks; lower is faster
};

struct block_clock;

// Creates a full-screen (non-clickable) face in `parent`, paused. `layout` must outlive it.
block_clock *block_clock_create(lv_obj_t *parent, const block_layout *layout);

// Switches to another layout; every slot is cleared.
void block_clock_set_layout(block_clock *tc, const block_layout *layout);

// Shows one character per slot ('0'-'9', 'A'-'Z', anything else is blank). With
// `animate`, changed slots are knocked out and rebuilt one at a time; otherwise they snap.
void block_clock_set_text(block_clock *tc, const char *text, bool animate);

// Shows or hides the colon.
void block_clock_set_colon(block_clock *tc, bool on);

// Starts or pauses the animation.
void block_clock_run(block_clock *tc, bool running);

// True while a character is being knocked out or rebuilt, or waits to be.
bool block_clock_busy(const block_clock *tc);
