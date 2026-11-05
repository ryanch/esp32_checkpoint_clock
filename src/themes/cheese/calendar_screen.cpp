// Cheese Chase Calendar: the day of the month in cheese digits at the top, either side
// of the cat basket, and the month's three letters as dot-matrix letters below. Each
// time it opens the day starts as 88 and the mouse eats it down to the date.
#include "cheese_theme.h"

#include "core/app_state.h"
#include "screens/ui_style.h"

static const char *const calendar_maze[CHEESE_ROWS] = {
  "#######.########################.#######",
  "#o....................................o#",
  "#.#.##.########.#.####.#.########.##.#.#",
  "#.#...DDDDDDDDDD........DDDDDDDDDD...#.#",
  "#.#.##DDDDDDDDDD#.#..#.#DDDDDDDDDD##.#.#",
  "#.#.##DDDDDDDDDD#.#==#.#DDDDDDDDDD##.#.#",
  "#.#.##DDDDDDDDDD#.#HH#.#DDDDDDDDDD##.#.#",
  "..#...DDDDDDDDDD..#HH#..DDDDDDDDDD...#..",
  "#.#.##DDDDDDDDDD#.####.#DDDDDDDDDD##.#.#",
  "#.#.##DDDDDDDDDD#..P...#DDDDDDDDDD##.#.#",
  "#.#.##DDDDDDDDDD#.####.#DDDDDDDDDD##.#.#",
  "#.#...DDDDDDDDDD........DDDDDDDDDD...#.#",
  "#.#.##.########.########.########.##.#.#",
  "#......................................#",
  "#.#.########.###.###.###.###.#######.#.#",
  "#.#.######LLLLL#.#LLLLL#.#LLLLL#####.#.#",
  "#.#.######LLLLL#.#LLLLL#.#LLLLL#####.#.#",
  "#.#.######LLLLL#.#LLLLL#.#LLLLL#####.#.#",
  "..........LLLLL...LLLLL...LLLLL.........",
  "#.#.####.#LLLLL#.#LLLLL#.#LLLLL#.###.#.#",
  "#.#.####.#LLLLL#.#LLLLL#.#LLLLL#.###.#.#",
  "#.#.####.#LLLLL#.#LLLLL#.#LLLLL#.###.#.#",
  "#.#......###.###.###.###.###.###.....#.#",
  "#.#.########.###.###.###.###.#######.#.#",
  "#o....................................o#",
  "#######.########################.#######",
};

static const cheese_slot slots[5] = {
  {6, 3, false}, {24, 3, false}, {10, 15, true}, {18, 15, true}, {26, 15, true},
};
static const cheese_layout layout = {5, slots, calendar_maze};

static const char *const MONTHS[12] = {
  "JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC",
};

static cheese_clock *face;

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
  face = cheese_clock_create(scr, &layout);
  cheese_clock_set_cats(face, 1);
  return scr;
}

static void on_time(const clock_time_t *now) {
  char text[5];
  text_for(now, text);
  cheese_clock_set_text(face, text, true);
}

// Every digit is 8 with dots missing, so the mouse only has to eat.
static void enter(const clock_time_t *now) {
  char text[5];
  text_for(now, text);
  const char eights[5] = {'8', '8', text[2], text[3], text[4]};
  cheese_clock_set_text(face, eights, false);
  cheese_clock_set_text(face, text, true);
  cheese_clock_spawn_on_drop(face, 1, 1);  // upper left water drop: the mouse takes it, the cats get soaked
  cheese_clock_run(face, true);
}

static void leave(void) {
  cheese_clock_run(face, false);
}

const screen_ops cheese_calendar_screen = {
  "DATE_DISPLAY",
  create,
  enter,
  leave,
  on_time,
};
