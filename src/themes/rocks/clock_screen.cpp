// Rocks Clock: HH:MM in rock segments, reshaped by the ship as the minutes change.
#include "rocks_theme.h"

#include "core/app_state.h"
#include "core/time_format.h"
#include "screens/ui_style.h"
#include "themes/rocks/rock_clock.h"

// Seconds before the minute changes that the ship starts on the new digits, per changed
// digit (plus a base), so they're finished close to :00.
#define LEAD_BASE_S 2
#define LEAD_PER_DIGIT_S 3

// HH:MM across the middle, the colon between; the ship has the bands above and below.
static const rock_slot slots[4] = {
  {29, 85, 82, 150, false}, {133, 85, 82, 150, false}, {265, 85, 82, 150, false}, {369, 85, 82, 150, false},
};
static const rock_layout layout = {4, slots, true};

static rock_clock *face;

// Digits for hour:min, always with a leading zero (06:45).
static void digits_for(int hour, int min, char d[4]) {
  int h = display_hour(hour);
  d[0] = (char)('0' + h / 10);
  d[1] = (char)('0' + h % 10);
  d[2] = (char)('0' + min / 10);
  d[3] = (char)('0' + min % 10);
}

// The digits to show at `now`: the next minute's once the ship should be working on them.
static void target_digits(const clock_time_t *now, char d[4]) {
  char cur[4], next[4];
  digits_for(now->hour, now->min, cur);
  digits_for(now->min == 59 ? now->hour + 1 : now->hour, (now->min + 1) % 60, next);
  int changed = 0;
  for (int i = 0; i < 4; i++) changed += cur[i] != next[i];
  const bool early = now->sec >= 60 - (LEAD_BASE_S + LEAD_PER_DIGIT_S * changed);
  for (int i = 0; i < 4; i++) d[i] = early ? next[i] : cur[i];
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
  face = rock_clock_create(scr, &layout);
  rock_clock_set_spawn_eights(face, true);
  return scr;
}

static void on_time(const clock_time_t *now) {
  char d[4];
  target_digits(now, d);
  rock_clock_set_text(face, d, true);
  rock_clock_set_colon(face, now->sec % 2 == 0);
}

static void enter(const clock_time_t *now) {
  char d[4];
  target_digits(now, d);
  rock_clock_set_text(face, d, false);
  rock_clock_set_colon(face, now->sec % 2 == 0);
  rock_clock_run(face, true);
}

static void leave(void) {
  rock_clock_run(face, false);
}

const screen_ops rocks_clock_screen = {
  "TIME_DISPLAY",
  create,
  enter,
  leave,
  on_time,
};
