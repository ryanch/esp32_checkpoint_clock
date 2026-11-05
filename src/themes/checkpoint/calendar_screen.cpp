// Checkpoint Calendar: flip-card day of the month and a month board.
#include "checkpoint_theme.h"

#include "assets/digit_glyphs.h"
#include "assets/month_glyphs.h"
#include "core/app_state.h"
#include "screens/ui_style.h"
#include "widgets/flip_card.h"

// Layout for a 480x320 display. Day cards match the Time Display's hour cards so the
// two cube faces line up; glyph sizes come from tools/gen_digit_glyphs.py.
#define DAY_W 94
#define DAY_H 260
#define PAIR_GAP 6        // between the two day digits
#define MONTH_GAP 10      // between the day and the month board
#define BOARD_W 258
#define TOTAL_W (2 * DAY_W + PAIR_GAP + MONTH_GAP + BOARD_W)

static const flip_glyphs day_glyphs = {&digit_big_a8[0][0], DIGIT_BIG_W, DIGIT_BIG_H};
static const flip_glyphs month_glyphs = {&month_a8[0][0], MONTH_W, MONTH_H};

static flip_card *day_tens, *day_ones, *month;

static void on_clicked(lv_event_t *) {
  app_state_post(EV_TOUCH);
}

static lv_obj_t *create(void) {
  lv_obj_t *scr = ui_screen_create(on_clicked);

  const lv_coord_t x0 = (lv_disp_get_hor_res(NULL) - TOTAL_W) / 2;
  const lv_coord_t y0 = (lv_disp_get_ver_res(NULL) - DAY_H) / 2;

  lv_coord_t x = x0;
  day_tens = flip_card_create(scr, x, y0, DAY_W, DAY_H, &day_glyphs, 0, true);
  x += DAY_W + PAIR_GAP;
  day_ones = flip_card_create(scr, x, y0, DAY_W, DAY_H, &day_glyphs, 0, true);
  x += DAY_W + MONTH_GAP;
  // The month never changes while this screen is visible, so the board doesn't flip.
  month = flip_card_create(scr, x, y0, BOARD_W, DAY_H, &month_glyphs, 0, false);
  return scr;
}

static void on_time(const clock_time_t *now) {
  // No animation: the date only changes at midnight, and is set fresh on enter().
  flip_card_set(day_tens, now->mday / 10, false);
  flip_card_set(day_ones, now->mday % 10, false);
  flip_card_set(month, now->mon - 1, false);
}

static void enter(const clock_time_t *now) {
  on_time(now);
}

static void leave(void) {}

const screen_ops checkpoint_calendar_screen = {
  "DATE_DISPLAY",
  create,
  enter,
  leave,
  on_time,
};
