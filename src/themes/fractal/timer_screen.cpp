// Fractal Timer Display: an MM:SS countdown in triangles, stepping every 5 s, with the
// current time above it; touch anywhere to cancel. On expiry TIME unfolds, then folds over
// into OVER, and back, until touched or the alarm timeout.
#include "fractal_theme.h"

#include <string.h>
#include "assets/fonts.h"
#include "core/app_state.h"
#include "core/clock_time.h"
#include "core/countdown.h"
#include "core/time_format.h"
#include "screens/ui_style.h"
#include "themes/fractal/tri_clock.h"

#define CLOCK_Y 6
#define SECONDS_STEP 5     // the countdown only visibly changes every 5 s
#define WORD_POLL_MS 200
#define WORD_HOLD_MS 1500  // a finished word stays this long before it folds into the next

// Same places as the clock face.
static const tri_slot count_slots[4] = {{1, 1}, {1, 11}, {1, 23}, {1, 33}};
static const tri_layout count_layout = {30, 83, 4, count_slots, true, 4, 21, 1, 21};

// Four evenly spaced letters on the same lattice and background, no colon.
static const tri_slot word_slots[4] = {{1, -1}, {1, 11}, {1, 23}, {1, 35}};
static const tri_layout word_layout = {30, 83, 4, word_slots, false, 0, 0, 1, 21};

static const char *const ALARM_WORDS[2] = {"TIME", "OVER"};

static tri_clock *face;
static lv_obj_t *clock_label;
static bool alarm_mode;
static int alarm_word;
static int64_t alarm_started_ms;
static int64_t word_done_ms;  // when the shown word finished; 0 while it's building
static lv_timer_t *word_timer;
static char change_to[4];     // the next step's digits...
static uint32_t change_ms;    // ...and how long folding into them takes

// MM:SS for `secs` (already on the 5 s step), minutes capped at 99.
static void digits_for(int secs, char d[4]) {
  int min = secs / 60;
  if (min > 99) min = 99;
  const int sec = secs % 60;
  d[0] = (char)('0' + min / 10);
  d[1] = (char)('0' + min % 10);
  d[2] = (char)('0' + sec / 10);
  d[3] = (char)('0' + sec % 10);
}

// The digits to show now: the remaining time rounded *up* to the 5 s step (so it reads
// 00:05 until the alarm), or the next step's once there's just time to fold into them
// (never earlier than a step ahead).
static void target_digits(char d[4]) {
  const int64_t ms = countdown_remaining_ms();
  const int secs = ms > 0 ? (int)((ms + 999) / 1000) : 0;
  const int shown = (secs + SECONDS_STEP - 1) / SECONDS_STEP * SECONDS_STEP;
  const int next = shown > 0 ? shown - SECONDS_STEP : 0;
  char nxt[4];
  digits_for(shown, d);
  digits_for(next, nxt);
  if (memcmp(nxt, change_to, 4) != 0) {
    memcpy(change_to, nxt, 4);
    change_ms = tri_clock_change_ms(face, nxt);
  }
  if (shown > 0 && ms - next * 1000LL <= (int64_t)LV_MIN(change_ms, SECONDS_STEP * 1000u)) memcpy(d, nxt, 4);
}

static void update(const clock_time_t *now, bool animate) {
  char buf[8];
  format_hm(now->hour, now->min, buf, sizeof buf);
  lv_label_set_text(clock_label, buf);
  if (alarm_mode) return;  // the face belongs to the alarm words

  char d[4];
  target_digits(d);
  tri_clock_set_text(face, d, animate);
}

// Touch anywhere: cancels the countdown, or dismisses the alarm. leave() cleans up either way.
static void on_cancel(lv_event_t *) {
  app_state_post(EV_CANCEL);
}

// Once a word has finished building and been held, it folds over into the other one.
static void on_word_timer(lv_timer_t *) {
  if (tri_clock_busy(face)) {
    word_done_ms = 0;
    return;
  }
  const int64_t now = time_source_uptime_ms();
  if (!word_done_ms) word_done_ms = now;
  if (now - word_done_ms < WORD_HOLD_MS) return;
  alarm_word = 1 - alarm_word;
  tri_clock_set_text(face, ALARM_WORDS[alarm_word], true);
  word_done_ms = 0;
}

static void stop_alarm(void) {
  if (word_timer) {
    lv_timer_del(word_timer);
    word_timer = NULL;
  }
  if (alarm_mode) tri_clock_set_layout(face, &count_layout);
  alarm_mode = false;
}

// The digits make way for TIME, which unfolds from blank.
static void start_alarm(void) {
  if (alarm_mode) return;
  alarm_mode = true;
  alarm_started_ms = time_source_uptime_ms();
  tri_clock_set_layout(face, &word_layout);
  alarm_word = 0;
  word_done_ms = 0;
  tri_clock_set_text(face, ALARM_WORDS[0], true);
  word_timer = lv_timer_create(on_word_timer, WORD_POLL_MS, NULL);
}

static bool alarm_active(void) {
  return alarm_mode;
}

static int64_t alarm_elapsed_ms(void) {
  return alarm_mode ? time_source_uptime_ms() - alarm_started_ms : 0;
}

static lv_obj_t *create(void) {
  lv_obj_t *scr = ui_screen_create(on_cancel);  // the whole screen is the cancel button
  face = tri_clock_create(scr, &count_layout);

  // Created after the face so it draws over it.
  clock_label = lv_label_create(scr);
  lv_obj_set_style_text_font(clock_label, &font_oswald_15, 0);
  lv_obj_set_style_text_color(clock_label, lv_color_hex(theme_palette_active().text), 0);
  lv_obj_align(clock_label, LV_ALIGN_TOP_MID, 0, CLOCK_Y);
  return scr;
}

static void enter(const clock_time_t *now) {
  stop_alarm();  // the screen is reused: always start in countdown mode
  memset(change_to, 0, sizeof change_to);
  update(now, false);
  tri_clock_run(face, true);
}

static void on_time(const clock_time_t *now) {
  update(now, true);
  tri_clock_spin_colon(face);
}

// Whether cancelled or expired, the countdown and alarm must not outlive this screen.
static void leave(void) {
  countdown_cancel();
  stop_alarm();
  tri_clock_run(face, false);
}

const timer_screen_ops fractal_timer_screen = {
  {
    "TIMER_DISPLAY",
    create,
    enter,
    leave,
    on_time,
  },
  start_alarm,
  alarm_active,
  alarm_elapsed_ms,
};
