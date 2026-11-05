#include "blocks_theme.h"

#include "themes/blocks/blocks_colors.h"

// Buttons and cards on the shared screens take the block colours (see
// ui_set_accent), in this order: Timer Selection's X, choices and gear use the first five.
static const uint32_t accents[] = {
  BLOCKS_TEAL, BLOCKS_CORAL, BLOCKS_CRIMSON, BLOCKS_LIME, BLOCKS_VIOLET, BLOCKS_GOLD, BLOCKS_STEEL,
};
#define ACCENT_COUNT ((uint8_t)(sizeof accents / sizeof accents[0]))

static const theme_palette palette = {
  /* text           */ 0xffffff,
  /* button         */ BLOCKS_STEEL,
  /* button_pressed */ 0x7f9fdc,
  /* panel          */ 0x161616,
  /* dim            */ 0x5a5a5a,
  /* control        */ 0x161616,
  /* flip_style     */ false,
  /* accents        */ accents,
  /* accent_count   */ ACCENT_COUNT,
};

const theme blocks_theme = {
  "blocks",
  "Blocks",
  &palette,
  &blocks_clock_screen,
  &blocks_calendar_screen,
  &blocks_timer_screen,
};
