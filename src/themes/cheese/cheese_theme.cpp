#include "cheese_theme.h"

#include "themes/cheese/cheese_colors.h"

static const theme_palette palette = {
  /* text           */ 0xffffff,
  /* button         */ CHEESE_BRICK,
  /* button_pressed */ CHEESE_BRICK_EDGE,
  /* panel          */ 0x2c1410,
  /* dim            */ 0x7a5a52,
  /* control        */ 0x2c1410,
  /* flip_style     */ false,
  /* accents        */ NULL,
  /* accent_count   */ 0,
};

const theme cheese_theme = {
  "cheese",
  "Cheese Chase",
  &palette,
  &cheese_clock_screen,
  &cheese_calendar_screen,
  &cheese_timer_screen,
};
