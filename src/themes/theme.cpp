#include "theme.h"

#include <string.h>
#include "core/log.h"
#include "themes/blocks/blocks_theme.h"
#include "themes/checkpoint/checkpoint_theme.h"
#include "themes/fractal/fractal_theme.h"
#include "themes/cheese/cheese_theme.h"
#include "themes/rocks/rocks_theme.h"

// Every available theme; the first is the default. To add a theme, give it a palette
// and the three screens (see themes/blocks/) and list it here.
static const theme *const themes[] = {
  &checkpoint_theme,
  &blocks_theme,
  &rocks_theme,
  &cheese_theme,
  &fractal_theme,
};
#define THEME_COUNT ((int)(sizeof themes / sizeof themes[0]))

static const theme *active = themes[0];

void theme_init(const char *id) {
  const int i = theme_index(id);
  active = themes[i < 0 ? 0 : i];
  APP_LOG("theme: %s", active->name);
}

const theme &theme_active(void) {
  return *active;
}

const theme_palette &theme_palette_active(void) {
  return *active->palette;
}

int theme_count(void) {
  return THEME_COUNT;
}

const theme &theme_at(int i) {
  return *themes[i];
}

int theme_index(const char *id) {
  if (!id) return -1;
  if (strcmp(id, "pieman") == 0) id = "cheese";  // the theme's old id, still saved on some devices
  for (int i = 0; i < THEME_COUNT; i++) {
    if (strcmp(themes[i]->id, id) == 0) return i;
  }
  return -1;
}
