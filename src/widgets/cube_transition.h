#pragma once

#include "lvgl.h"

enum cube_dir {
  CUBE_LEFT,   // current face swings away to the left; new face comes in from the right
  CUBE_RIGHT,  // current face swings away to the right; new face comes in from the left
};

// How long a turn takes.
#define CUBE_TIME_MS 800

// Animates from screen `from` (currently loaded) to screen `to` as if they were adjacent
// faces of a rotating cube, then loads `to` and calls `done`.
void cube_transition_start(lv_obj_t *from, lv_obj_t *to, cube_dir dir, void (*done)(void));
