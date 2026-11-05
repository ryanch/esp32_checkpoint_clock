#include "rocks_theme.h"

// Shared screens (settings, timer selection, alarm) in the same browns as the faces.
static const theme_palette palette = {
  /* text           */ 0xdcd2c4,
  /* button         */ 0x5c4632,
  /* button_pressed */ 0x8a6f55,
  /* panel          */ 0x1c1510,
  /* dim            */ 0x6e5843,
  /* control        */ 0x2a2018,
  /* flip_style     */ false,
  /* accents        */ NULL,
  /* accent_count   */ 0,
};

const theme rocks_theme = {
  "rocks",
  "Rocks",
  &palette,
  &rocks_clock_screen,
  &rocks_calendar_screen,
  &rocks_timer_screen,
};
