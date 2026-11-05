#include "fractal_theme.h"

#include "themes/fractal/fractal_colors.h"

static const theme_palette palette = {
  /* text           */ 0xffe2c0,
  /* button         */ 0x8a360a,
  /* button_pressed */ FRACTAL_ORANGE,
  /* panel          */ 0x2a1408,
  /* dim            */ 0x7a5238,
  /* control        */ 0x2a1408,
  /* flip_style     */ false,
  /* accents        */ NULL,
  /* accent_count   */ 0,
};

const theme fractal_theme = {
  "fractal",
  "Fractal",
  &palette,
  &fractal_clock_screen,
  &fractal_calendar_screen,
  &fractal_timer_screen,
};
