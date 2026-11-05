#include "checkpoint_theme.h"

static const theme_palette palette = {
  /* text           */ 0xe8e8e0,
  /* button         */ 0x181818,
  /* button_pressed */ 0x303030,
  /* panel          */ 0x0c0c0c,  // halfway between black and the button colour
  /* dim            */ 0x5a5a5a,
  /* control        */ 0x0c0c0c,  // controls are inset into the card face
  /* flip_style     */ true,
  /* accents        */ NULL,
  /* accent_count   */ 0,
};

const theme checkpoint_theme = {
  "checkpoint",
  "Checkpoint",
  &palette,
  &checkpoint_clock_screen,
  &checkpoint_calendar_screen,
  &checkpoint_timer_screen,
};
