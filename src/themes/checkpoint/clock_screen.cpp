// Checkpoint Clock: flip-clock hours/minutes with small seconds (updated every 5 s).
#include "checkpoint_theme.h"

#include "assets/digit_glyphs.h"
#include "core/app_state.h"
#include "core/time_format.h"
#include "screens/ui_style.h"
#include "widgets/flip_card.h"

// Layout for a 480x320 display. Glyph sizes come from tools/gen_digit_glyphs.py.
#define BIG_W 94
#define BIG_H 260
#define SMALL_W 46
#define SMALL_H 125
#define PAIR_GAP 6        // between the two digits of hours / minutes
#define COLON_GAP 20      // between hours and minutes
#define SECONDS_GAP 8     // between minutes and the seconds column
#define SMALL_V_GAP (BIG_H - 2 * SMALL_H)
#define TOTAL_W (4 * BIG_W + 2 * PAIR_GAP + COLON_GAP + SECONDS_GAP + SMALL_W)

#define SECONDS_STEP 5    // seconds only visibly change every 5 s

enum { H_TENS, H_ONES, M_TENS, M_ONES, S_TENS, S_ONES, CARD_COUNT };

static const flip_glyphs big_glyphs = {&digit_big_a8[0][0], DIGIT_BIG_W, DIGIT_BIG_H};
static const flip_glyphs small_glyphs = {&digit_small_a8[0][0], DIGIT_SMALL_W, DIGIT_SMALL_H};

static flip_card *cards[CARD_COUNT];
static bool skip_animation;

static void compute_digits(const clock_time_t *t, int digits[CARD_COUNT]) {
  int hour = display_hour(t->hour);
  int sec = t->sec / SECONDS_STEP * SECONDS_STEP;
  digits[H_TENS] = hour / 10;
  digits[H_ONES] = hour % 10;
  digits[M_TENS] = t->min / 10;
  digits[M_ONES] = t->min % 10;
  digits[S_TENS] = sec / 10;
  digits[S_ONES] = sec % 10;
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

  const lv_coord_t x0 = (lv_disp_get_hor_res(NULL) - TOTAL_W) / 2;
  const lv_coord_t y0 = (lv_disp_get_ver_res(NULL) - BIG_H) / 2;

  lv_coord_t x = x0;
  cards[H_TENS] = flip_card_create(scr, x, y0, BIG_W, BIG_H, &big_glyphs, 0, true);
  x += BIG_W + PAIR_GAP;
  cards[H_ONES] = flip_card_create(scr, x, y0, BIG_W, BIG_H, &big_glyphs, 0, true);
  x += BIG_W;

  ui_colon(scr, x + COLON_GAP / 2, y0 + BIG_H / 2, 44);
  x += COLON_GAP;

  cards[M_TENS] = flip_card_create(scr, x, y0, BIG_W, BIG_H, &big_glyphs, 0, true);
  x += BIG_W + PAIR_GAP;
  cards[M_ONES] = flip_card_create(scr, x, y0, BIG_W, BIG_H, &big_glyphs, 0, true);
  x += BIG_W + SECONDS_GAP;

  cards[S_TENS] = flip_card_create(scr, x, y0, SMALL_W, SMALL_H, &small_glyphs, 0, true);
  cards[S_ONES] = flip_card_create(scr, x, y0 + SMALL_H + SMALL_V_GAP, SMALL_W, SMALL_H, &small_glyphs, 0, true);
  return scr;
}

static void on_time(const clock_time_t *now) {
  int digits[CARD_COUNT];
  compute_digits(now, digits);
  for (int i = 0; i < CARD_COUNT; i++) flip_card_set(cards[i], digits[i], !skip_animation);
  skip_animation = false;
}

static void enter(const clock_time_t *now) {
  // Show the current time immediately, without flipping every card.
  skip_animation = true;
  on_time(now);
}

static void leave(void) {}

const screen_ops checkpoint_clock_screen = {
  "TIME_DISPLAY",
  create,
  enter,
  leave,
  on_time,
};
