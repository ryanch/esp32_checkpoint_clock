// Fractal Clock: HH:MM in triangles, folding over into the new digits as the minutes change,
// the colon turning once a second.
#include "fractal_theme.h"

#include <string.h>
#include "core/app_state.h"
#include "core/time_format.h"
#include "screens/ui_style.h"
#include "themes/fractal/tri_clock.h"

// HH:MM across the middle, the colon between; the background's hexagons centred across the
// screen, a band line through the lower half of the digits.
static const tri_slot slots[4] = {{1, 1}, {1, 11}, {1, 23}, {1, 33}};
static const tri_layout layout = {30, 83, 4, slots, true, 4, 21, 1, 21};

static tri_clock *face;
static char change_to[4];      // the next minute's digits...
static uint32_t change_ms;     // ...and how long folding into them takes

// Digits for hour:min, always with a leading zero (06:45).
static void digits_for(int hour, int min, char d[4]) {
  int h = display_hour(hour);
  d[0] = (char)('0' + h / 10);
  d[1] = (char)('0' + h % 10);
  d[2] = (char)('0' + min / 10);
  d[3] = (char)('0' + min % 10);
}

// The digits to show at `now`: the next minute's once there's just time to fold into them
// before :00.
static void target_digits(const clock_time_t *now, char d[4]) {
  char next[4];
  digits_for(now->hour, now->min, d);
  digits_for(now->min == 59 ? now->hour + 1 : now->hour, (now->min + 1) % 60, next);
  if (memcmp(next, change_to, 4) != 0) {
    memcpy(change_to, next, 4);
    change_ms = tri_clock_change_ms(face, next);
  }
  if ((60 - now->sec) * 1000 <= (int)change_ms + 500) memcpy(d, next, 4);
}

// Left half opens Timer Selection, right half shows the date.
static void on_clicked(lv_event_t *) {
  lv_point_t p = {0, 0};
  lv_indev_t *indev = lv_indev_get_act();
  if (indev) lv_indev_get_point(indev, &p);
  app_state_post(p.x < lv_disp_get_hor_res(NULL) / 2 ? EV_TOUCH_LEFT : EV_TOUCH_RIGHT);
}

static lv_obj_t *create(void) {
  lv_obj_t *scr = ui_screen_create(on_clicked);
  face = tri_clock_create(scr, &layout);
  return scr;
}

static void on_time(const clock_time_t *now) {
  char d[4];
  target_digits(now, d);
  tri_clock_set_text(face, d, true);
  tri_clock_spin_colon(face);
}

static void enter(const clock_time_t *now) {
  char d[4];
  digits_for(now->hour, now->min, d);
  memset(change_to, 0, sizeof change_to);  // what's shown changed, so the next change will too
  tri_clock_set_text(face, d, false);
  target_digits(now, d);
  tri_clock_set_text(face, d, true);
  tri_clock_run(face, true);
}

static void leave(void) {
  tri_clock_run(face, false);
}

const screen_ops fractal_clock_screen = {
  "TIME_DISPLAY",
  create,
  enter,
  leave,
  on_time,
};
