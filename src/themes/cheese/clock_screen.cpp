// Cheese Chase Clock: HH MM in dot-matrix cheese digits across the middle, eaten away and refilled
// as the minutes change.
#include "cheese_theme.h"

#include "core/app_state.h"
#include "core/time_format.h"
#include "screens/ui_style.h"

// Seconds before the minute changes that the mouse starts on the new digits: a base plus
// one per changed digit, at most 5 s.
#define LEAD_BASE_S 2
#define LEAD_PER_DIGIT_S 1
#define LEAD_MAX_S 5

// Four open boxes across the middle, hours then minutes, each holding a 5 x 7 dot digit,
// with corridors above and below, the cat basket under the gap between the hours and
// minutes, and a ring corridor round the edge (water drops in its corners).
static const char *const clock_maze[CHEESE_ROWS] = {
  "#######.########################.#######",
  "#o....................................o#",
  "#.####.###.###.##########.###.###.####.#",
  "#.####.###.###.##########.###.###.####.#",
  "#..................P...................#",
  "#.####.###.###.####..####.###.###.####.#",
  "#.####.###.###.####..####.###.###.####.#",
  "........................................",
  "#.####.###.###.###.##.###.###.###.####.#",
  "#.##LLLLL#.#LLLLL#.##.#LLLLL#.#LLLLL##.#",
  "#.##LLLLL#.#LLLLL#.##.#LLLLL#.#LLLLL##.#",
  "#.##LLLLL#.#LLLLL#.##.#LLLLL#.#LLLLL##.#",
  "#...LLLLL...LLLLL..##..LLLLL...LLLLL...#",
  "#.##LLLLL#.#LLLLL#.##.#LLLLL#.#LLLLL##.#",
  "#.##LLLLL#.#LLLLL#.##.#LLLLL#.#LLLLL##.#",
  "#.##LLLLL#.#LLLLL#.##.#LLLLL#.#LLLLL##.#",
  "#.####.###.###.###.##.###.###.###.####.#",
  "#......................................#",
  "..####.###.###.####..####.###.###.####..",
  "#.####.###.###.####==####.###.###.####.#",
  "#.####.###.###.##HHHHHH##.###.###.####.#",
  "#.####.........##HHHHHH##.........####.#",
  "#.####.###.###.##########.###.###.####.#",
  "#.####.###.###.##########.###.###.####.#",
  "#o....................................o#",
  "#######.########################.#######",
};

static const cheese_slot slots[4] = {
  {4, 9, true}, {12, 9, true}, {23, 9, true}, {31, 9, true},
};
const cheese_layout cheese_clock_layout = {4, slots, clock_maze};

static cheese_clock *face;

// Digits for hour:min, always with a leading zero (06:45).
static void digits_for(int hour, int min, char d[4]) {
  int h = display_hour(hour);
  d[0] = (char)('0' + h / 10);
  d[1] = (char)('0' + h % 10);
  d[2] = (char)('0' + min / 10);
  d[3] = (char)('0' + min % 10);
}

// The digits to show at `now`: the next minute's once the mouse should be working on them.
static void target_digits(const clock_time_t *now, char d[4]) {
  char cur[4], next[4];
  digits_for(now->hour, now->min, cur);
  digits_for(now->min == 59 ? now->hour + 1 : now->hour, (now->min + 1) % 60, next);
  int changed = 0;
  for (int i = 0; i < 4; i++) changed += cur[i] != next[i];
  const int lead = LV_MIN(LEAD_BASE_S + LEAD_PER_DIGIT_S * changed, LEAD_MAX_S);
  const bool early = now->sec >= 60 - lead;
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
  face = cheese_clock_create(scr, &cheese_clock_layout);
  return scr;
}

static void on_time(const clock_time_t *now) {
  char d[4];
  target_digits(now, d);
  cheese_clock_set_text(face, d, true);
}

static void enter(const clock_time_t *now) {
  char d[4];
  target_digits(now, d);
  cheese_clock_set_text(face, d, false);
  cheese_clock_run(face, true);
}

static void leave(void) {
  cheese_clock_run(face, false);
}

const screen_ops cheese_clock_screen = {
  "TIME_DISPLAY",
  create,
  enter,
  leave,
  on_time,
};
