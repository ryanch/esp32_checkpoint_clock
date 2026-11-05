// Fractal Calendar: the day of the month in triangles in the top half, the month's three
// letters across the bottom half. Each time it opens the day starts as 88 and, once the
// screen has turned in, folds down into the date.
#include "fractal_theme.h"

#include "core/app_state.h"
#include "core/clock_time.h"
#include "screens/ui_style.h"
#include "themes/fractal/tri_clock.h"
#include "widgets/cube_transition.h"

// enter() runs before the cube turn, so the 88 waits until the turn is over (and a moment
// more) rather than folding down unseen behind the turn's snapshot.
#define FOLD_DELAY_MS (CUBE_TIME_MS + 500)

// Two rows apart, both centred; the lattice origin is shifted so they line up with it. The
// day sits in one band of the background and the month in the next, the line between them.
static const tri_slot slots[5] = {{0, 6}, {0, 16}, {9, 1}, {9, 11}, {9, 21}};
static const tri_layout layout = {90, 24, 5, slots, false, 0, 0, 4, 16};

static const char *const MONTHS[12] = {
  "JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC",
};

static tri_clock *face;
static lv_timer_t *fold_timer;  // pending while the 88 waits to fold down

// Day (two digits, like the clock: 07) then the month letters.
static void text_for(const clock_time_t *now, char text[5]) {
  text[0] = (char)('0' + now->mday / 10);
  text[1] = (char)('0' + now->mday % 10);
  for (int i = 0; i < 3; i++) text[2 + i] = MONTHS[now->mon - 1][i];
}

static void on_clicked(lv_event_t *) {
  app_state_post(EV_TOUCH);
}

static lv_obj_t *create(void) {
  lv_obj_t *scr = ui_screen_create(on_clicked);
  face = tri_clock_create(scr, &layout);
  return scr;
}

static void stop_fold_timer(void) {
  if (!fold_timer) return;
  lv_timer_del(fold_timer);
  fold_timer = NULL;
}

static void on_time(const clock_time_t *now) {
  if (fold_timer) return;  // still showing 88
  char text[5];
  text_for(now, text);
  tri_clock_set_text(face, text, true);
}

static void on_fold_timer(lv_timer_t *) {
  stop_fold_timer();
  const clock_time_t now = time_source_now();
  on_time(&now);
}

static void enter(const clock_time_t *now) {
  char text[5];
  text_for(now, text);
  const char eights[5] = {'8', '8', text[2], text[3], text[4]};
  tri_clock_set_text(face, eights, false);
  stop_fold_timer();
  fold_timer = lv_timer_create(on_fold_timer, FOLD_DELAY_MS, NULL);
  tri_clock_run(face, true);
}

static void leave(void) {
  stop_fold_timer();
  tri_clock_run(face, false);
}

const screen_ops fractal_calendar_screen = {
  "DATE_DISPLAY",
  create,
  enter,
  leave,
  on_time,
};
