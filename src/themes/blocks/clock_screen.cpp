// Blocks Clock: HH:MM in blocks, with pieces falling and stacking up in front.
#include "blocks_theme.h"

#include "core/app_state.h"
#include "core/time_format.h"
#include "screens/ui_style.h"
#include "themes/blocks/blocks_colors.h"
#include "themes/blocks/block_clock.h"

// Seconds before the minute changes that the rebuild starts, per changed digit (plus a
// base), so the new digits are finished close to :00. One digit starts at :55.
#define LEAD_BASE_S 2
#define LEAD_PER_DIGIT_S 3

// HH:MM near the top, colon between, the well below.
static const block_slot slots[4] = {
  {2, 3, BLOCKS_TEAL}, {8, 3, BLOCKS_CORAL}, {16, 3, BLOCKS_LIME}, {22, 3, BLOCKS_VIOLET},
};
static const block_layout layout = {4, slots, 14, true, 2};

static block_clock *face;

// Digits for hour:min, always with a leading zero (06:13).
static void digits_for(int hour, int min, char d[4]) {
  int h = display_hour(hour);
  d[0] = (char)('0' + h / 10);
  d[1] = (char)('0' + h % 10);
  d[2] = (char)('0' + min / 10);
  d[3] = (char)('0' + min % 10);
}

// The digits to show at `now`: the next minute's once its rebuild should be under way.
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
  face = block_clock_create(scr, &layout);
  return scr;
}

static void on_time(const clock_time_t *now) {
  char d[4];
  target_digits(now, d);
  block_clock_set_text(face, d, true);
  block_clock_set_colon(face, now->sec % 2 == 0);
}

static void enter(const clock_time_t *now) {
  char d[4];
  target_digits(now, d);
  block_clock_set_text(face, d, false);
  block_clock_set_colon(face, now->sec % 2 == 0);
  block_clock_run(face, true);
}

static void leave(void) {
  block_clock_run(face, false);
}

const screen_ops blocks_clock_screen = {
  "TIME_DISPLAY",
  create,
  enter,
  leave,
  on_time,
};
