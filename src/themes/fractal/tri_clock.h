#pragma once

#include <stdint.h>
#include "lvgl.h"

// Fractal face for the Fractal theme: characters made of glowing triangles on the same
// lattice as the background pattern (assets/fractal_bg.c). When a character changes, the
// triangles it no longer needs fold over an edge onto a neighbour that stays lit, the ones
// farthest from what stays first; then the new ones unfold out of lit neighbours, rippling
// outward. A half triangle that moves to the other half of its cell flips across the middle.
//
// The lattice: cell (r, c) is a triangle with its apex or base centre at x = ox + 10 c and
// its rows from y = oy + 17 r to oy + 17 (r + 1); it points up when r + c is even. The face
// covers the 480 x 320 screen.

#define TRI_MAX_SLOTS 5

// Where one character goes: its top-left glyph cell, which must point up ((r + c) even).
struct tri_slot {
  int8_t r, c;
};

struct tri_layout {
  int16_t ox, oy;  // lattice origin in pixels
  int count;       // characters, up to TRI_MAX_SLOTS
  const tri_slot *slots;
  bool colon;              // a down triangle over an up one...
  int8_t colon_r, colon_c; // ...the down one at this cell ((r + c) odd), the up one below it
  int8_t bg_r, bg_c;       // a background hexagon is centred on this cell's apex ((r + c) even)
};

struct tri_clock;

// Creates a full-screen (non-clickable) face in `parent`, paused. `layout` must outlive it.
tri_clock *tri_clock_create(lv_obj_t *parent, const tri_layout *layout);

// Switches to another layout; every slot is cleared.
void tri_clock_set_layout(tri_clock *tc, const tri_layout *layout);

// Shows one character per slot (see tri_glyph; anything unknown is blank). With `animate`
// the triangles fold over into the new characters; otherwise they snap.
void tri_clock_set_text(tri_clock *tc, const char *text, bool animate);

// How long an animated change from what is shown now to `text` would take, in ms (0 if
// nothing would change). Rough while a change is still running.
uint32_t tri_clock_change_ms(tri_clock *tc, const char *text);

// Gives the colon one turn (the clock calls it each second).
void tri_clock_spin_colon(tri_clock *tc);

// Starts or pauses the animation.
void tri_clock_run(tri_clock *tc, bool running);

// True while triangles are moving or waiting to.
bool tri_clock_busy(const tri_clock *tc);
