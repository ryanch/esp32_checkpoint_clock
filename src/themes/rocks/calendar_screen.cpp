// Rocks Calendar: the day of the month in rock segments in the top half, the month's
// three letters across the bottom half. Each time it opens the day starts as 88 and the
// ship shoots it down into the date.
#include "rocks_theme.h"

#include "core/app_state.h"
#include "screens/ui_style.h"
#include "themes/rocks/rock_clock.h"

static const rock_slot slots[5] = {
  {158, 18, 70, 120, false}, {252, 18, 70, 120, false},
  {105, 190, 70, 110, true}, {205, 190, 70, 110, true}, {305, 190, 70, 110, true},
};
static const rock_layout layout = {5, slots, false};

static const char *const MONTHS[12] = {
  "JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC",
};

static rock_clock *face;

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
  face = rock_clock_create(scr, &layout);
  return scr;
}

static void on_time(const clock_time_t *now) {
  char text[5];
  text_for(now, text);
  rock_clock_set_text(face, text, true);
}

// Every digit is 8 with segments missing, so the ship only has to shoot pieces off.
static void enter(const clock_time_t *now) {
  char text[5];
  text_for(now, text);
  const char eights[5] = {'8', '8', text[2], text[3], text[4]};
  rock_clock_set_text(face, eights, false);
  rock_clock_set_text(face, text, true);
  rock_clock_run(face, true);
}

static void leave(void) {
  rock_clock_run(face, false);
}

const screen_ops rocks_calendar_screen = {
  "DATE_DISPLAY",
  create,
  enter,
  leave,
  on_time,
};
