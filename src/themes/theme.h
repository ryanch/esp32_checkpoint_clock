#pragma once

#include <stdint.h>
#include "screens/screen.h"

// A theme supplies its own Clock, Calendar and Timer Display screens, plus the colour
// palette the shared utility screens (Timer Selection, Settings) are drawn with. The
// active theme is chosen once at boot from the saved setting; changing it needs a
// restart, so nothing checks the theme while the UI runs.

// Colours (hex RGB) for the shared utility screens.
struct theme_palette {
  uint32_t text;
  uint32_t button;
  uint32_t button_pressed;
  uint32_t panel;    // backing panels behind corner buttons and choices
  uint32_t dim;      // colon dots, unselected options
  uint32_t control;  // buttons inset into a card face
  bool flip_style;   // hinge line across cards and buttons, like the flip clock
  const uint32_t *accents;  // optional per-button colours (see ui_set_accent); NULL = none
  uint8_t accent_count;
};

// Timer Display: the countdown, which turns into the alarm in place when it expires.
struct timer_screen_ops {
  screen_ops base;
  void (*start_alarm)(void);
  bool (*alarm_active)(void);
  int64_t (*alarm_elapsed_ms)(void);  // since the alarm started; 0 when inactive
};

struct theme {
  const char *id;    // saved in settings, e.g. "checkpoint"
  const char *name;  // shown in Settings
  const theme_palette *palette;
  const screen_ops *clock;
  const screen_ops *calendar;
  const timer_screen_ops *timer;
};

// Makes the theme with `id` active; an unknown or empty id selects the first theme.
void theme_init(const char *id);

const theme &theme_active(void);
const theme_palette &theme_palette_active(void);

int theme_count(void);
const theme &theme_at(int i);
int theme_index(const char *id);  // -1 if unknown
