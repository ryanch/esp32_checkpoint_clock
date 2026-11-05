// Blocks Calendar: the day of the month in blocks in the middle of the screen,
// with the month's three letters raining down into the bottom rows each time it opens.
#include "blocks_theme.h"

#include "core/app_state.h"
#include "screens/ui_style.h"
#include "themes/blocks/blocks_colors.h"
#include "themes/blocks/block_clock.h"

// Day digits centred at the clock's digit row; the month across the bottom, where the
// clock's well is.
static const block_slot slots[5] = {
  {9, 3, BLOCKS_TEAL}, {15, 3, BLOCKS_CORAL},
  {5, 13, BLOCKS_CRIMSON}, {12, 13, BLOCKS_GOLD}, {19, 13, BLOCKS_VIOLET},
};
static const block_layout layout = {5, slots, -1, false, 2};

static const char *const MONTHS[12] = {
  "JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC",
};

static block_clock *face;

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
  face = block_clock_create(scr, &layout);
  return scr;
}

static void on_time(const clock_time_t *now) {
  char text[5];
  text_for(now, text);
  block_clock_set_text(face, text, true);
}

// The day is shown at once; the month starts blank so its letters rain in.
static void enter(const clock_time_t *now) {
  char text[5];
  text_for(now, text);
  const char day_only[5] = {text[0], text[1], ' ', ' ', ' '};
  block_clock_set_text(face, day_only, false);
  block_clock_set_text(face, text, true);
  block_clock_run(face, true);
}

static void leave(void) {
  block_clock_run(face, false);
}

const screen_ops blocks_calendar_screen = {
  "DATE_DISPLAY",
  create,
  enter,
  leave,
  on_time,
};
