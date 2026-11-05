#pragma once

#include <stdint.h>
#include "lvgl.h"

// The Cheese Chase face: a maze of brick walls on a 40 x 26 grid of 12 px tiles, with
// characters spelled out in cheese wedges. A glyph slot is a 5 x 7 dot-matrix letter or
// digit on open floor in a walled box; a 7-segment digit is a 10 x 9 tile cell: two
// stacked wall blocks (always there, like an 8) with the lit segments' wedges running
// round them. Everywhere else the corridors hold crumbs that the mouse eats as it roams,
// and that grow back. Cats chase it; a water drop in each corner soaks them for a while,
// so they run from it and it can tag them, sending them dazed back to their basket.
//
// When a character changes, the mouse eats the wedges it no longer needs, then the new
// character's wedges fade in. Nothing waits on the mouse for long: a character that isn't
// done a few seconds after it changed swaps by itself, so getting caught, a hard path
// or a big change never leaves the wrong time up.

#define CHEESE_COLS 40
#define CHEESE_ROWS 26
#define CHEESE_MAX_SLOTS 5

// Where one character goes (top-left tile), and whether it's a 5 x 7 dot-matrix glyph
// (a letter or digit) or a 7-segment digit.
struct cheese_slot {
  int8_t col, row;
  bool letter;
};

// The maze is CHEESE_ROWS strings of CHEESE_COLS characters:
//   '#' wall           '.' crumb            ' ' empty floor      'o' water drop
//   'H' cat basket     '=' cat flap         'P' the mouse's start
//   'D' / 'L'          inside a digit / letter slot (filled in from `slots`)
// An open tile on the edge leads round to the opposite edge.
struct cheese_layout {
  int count;  // characters, up to CHEESE_MAX_SLOTS
  const cheese_slot *slots;
  const char *const *maze;
};

struct cheese_clock;

// Creates a full-screen (non-clickable) face in `parent`, paused. `layout` must outlive it.
cheese_clock *cheese_clock_create(lv_obj_t *parent, const cheese_layout *layout);

// Shows one character per slot ('0'-'9' in 7-segment slots, '0'-'9' and 'A'-'Z' in glyph
// slots; anything else is blank). With `animate`, the mouse eats changed characters away
// and the new ones fade in; otherwise they snap.
void cheese_clock_set_text(cheese_clock *pc, const char *text, bool animate);

// Flashes up to two lines of block letters (e.g. "TIME", "OVER") over the middle of the
// maze while the game goes on; NULL `line1` removes it. The strings must outlive it.
void cheese_clock_set_banner(cheese_clock *pc, const char *line1, const char *line2);

// How many cats are in play (1-4, default 4); set before running.
void cheese_clock_set_cats(cheese_clock *pc, int count);

// Puts the mouse and the cats back at their starts, except that the mouse begins on the
// water drop at (col, row) and takes it, so the cats start soaked.
void cheese_clock_spawn_on_drop(cheese_clock *pc, int col, int row);

// Starts or pauses the animation.
void cheese_clock_run(cheese_clock *pc, bool running);

// True while a character is being eaten away or filled in.
bool cheese_clock_busy(const cheese_clock *pc);
