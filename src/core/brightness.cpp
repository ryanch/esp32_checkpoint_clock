#include "brightness.h"

#include "core/display.h"
#include "core/settings.h"

static int applied = -1;  // level last sent to the hardware
static bool previewing;

static void apply(int pct) {
  if (pct == applied) return;
  applied = pct;
  display_set_brightness((uint8_t)pct);
}

void brightness_update(const clock_time_t *now) {
  if (previewing) return;
  const app_settings &s = settings();
  apply(settings_is_night(now->hour) ? s.night_bright : s.day_bright);
}

void brightness_preview(uint8_t pct) {
  previewing = true;
  apply(pct);
}

void brightness_end_preview(void) {
  if (!previewing) return;
  previewing = false;
  clock_time_t now = time_source_now();
  brightness_update(&now);
}
