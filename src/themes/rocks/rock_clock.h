#pragma once

#include <stdint.h>
#include "lvgl.h"

// Rock-field face for the Rocks theme: characters drawn as segment displays built from
// angular rock shards, with rocks drifting through and a ship flying around shooting
// them, keeping them off the characters (they bounce gently off if they get there). When
// a character changes, the ship shoots off the segments it no longer needs; if losing
// segments can't make the new character, one hit shatters the whole thing and the new
// one pops in (a blank slot just pops in). A rock that hits the ship blows it up;
// it warps back in somewhere safe.
//
// The face covers the 480 x 320 screen; slots are placed in pixels.

#define ROCK_MAX_SLOTS 5

// Where one character goes, and whether it is 14-segment (letters and digits) or
// 7-segment (digits only).
struct rock_slot {
  int16_t x, y, w, h;
  bool letters;
};

struct rock_layout {
  int count;  // characters, up to ROCK_MAX_SLOTS
  const rock_slot *slots;
  bool colon;  // two rocks between slots 1 and 2
};

struct rock_clock;

// Creates a full-screen (non-clickable) face in `parent`, paused. `layout` must outlive it.
rock_clock *rock_clock_create(lv_obj_t *parent, const rock_layout *layout);

// Switches to another layout; every slot is cleared.
void rock_clock_set_layout(rock_clock *rc, const rock_layout *layout);

// Shows one character per slot (see seg_mask; anything unknown is blank). With
// `animate`, the ship works changed slots into their new characters; otherwise they snap.
void rock_clock_set_text(rock_clock *rc, const char *text, bool animate);

// When on, new digits pop in as 8s and the ship shoots them down to the real digit.
void rock_clock_set_spawn_eights(rock_clock *rc, bool on);

// Shows or hides the colon.
void rock_clock_set_colon(rock_clock *rc, bool on);

// Starts or pauses the animation.
void rock_clock_run(rock_clock *rc, bool running);

// True while a character is being shot at or popping in, or waits to be.
bool rock_clock_busy(const rock_clock *rc);
