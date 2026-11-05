// Blocks Timer Display: an MM:SS countdown on the falling-block face, stepping every 5 s, with
// the current time above it; touch anywhere to cancel. On expiry TIME rains in, then
// OVER knocks it out letter by letter, and so on, until touched or the alarm timeout.
#include "blocks_theme.h"

#include "assets/fonts.h"
#include "core/app_state.h"
#include "core/clock_time.h"
#include "core/countdown.h"
#include "core/time_format.h"
#include "screens/ui_style.h"
#include "themes/blocks/blocks_colors.h"
#include "themes/blocks/block_clock.h"

#define CLOCK_Y 6
#define SECONDS_STEP 5     // the countdown only visibly changes every 5 s
// How long before a step the rebuild starts, per changed digit (plus a base), so the new
// digits are finished close to the step. Capped by the step itself.
#define LEAD_BASE_MS 500
#define LEAD_PER_DIGIT_MS 1300
#define WORD_POLL_MS 200
#define WORD_HOLD_MS 1500  // a finished word stays this long before the next rains in

// Same places as the clock face; the rain is quicker so a step fits in 5 s.
static const block_slot count_slots[4] = {
  {2, 3, BLOCKS_TEAL}, {8, 3, BLOCKS_CORAL}, {16, 3, BLOCKS_LIME}, {22, 3, BLOCKS_VIOLET},
};
static const block_layout count_layout = {4, count_slots, 14, true, 1};

// Four evenly spaced letters, no colon.
static const block_slot word_slots[4] = {
  {3, 3, BLOCKS_CRIMSON}, {9, 3, BLOCKS_GOLD}, {15, 3, BLOCKS_STEEL}, {21, 3, BLOCKS_LIME},
};
static const block_layout word_layout = {4, word_slots, -1, true, 1};

static const char *const ALARM_WORDS[2] = {"TIME", "OVER"};

static block_clock *face;
static lv_obj_t *clock_label;
static bool alarm_mode;
static int alarm_word;
static int64_t alarm_started_ms;
static int64_t word_done_ms;  // when the shown word finished; 0 while it's building
static lv_timer_t *word_timer;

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
// 00:05 until the alarm), or the next step's once its rebuild should be under way.
static void target_digits(char d[4]) {
  const int64_t ms = countdown_remaining_ms();
  const int secs = ms > 0 ? (int)((ms + 999) / 1000) : 0;
  const int shown = (secs + SECONDS_STEP - 1) / SECONDS_STEP * SECONDS_STEP;
  const int next = shown > 0 ? shown - SECONDS_STEP : 0;
  char cur[4], nxt[4];
  digits_for(shown, cur);
  digits_for(next, nxt);
  int changed = 0;
  for (int i = 0; i < 4; i++) changed += cur[i] != nxt[i];
  const bool early = shown > 0 && ms - next * 1000LL <= LEAD_BASE_MS + LEAD_PER_DIGIT_MS * changed;
  for (int i = 0; i < 4; i++) d[i] = early ? nxt[i] : cur[i];
}

static void update(const clock_time_t *now, bool animate) {
  char buf[8];
  format_hm(now->hour, now->min, buf, sizeof buf);
  lv_label_set_text(clock_label, buf);
  if (alarm_mode) return;  // the face belongs to the alarm words

  char d[4];
  target_digits(d);
  block_clock_set_text(face, d, animate);
}

// Touch anywhere: cancels the countdown, or dismisses the alarm. leave() cleans up either way.
static void on_cancel(lv_event_t *) {
  app_state_post(EV_CANCEL);
}

// Once a word has finished building and been held, the other one knocks it out.
static void on_word_timer(lv_timer_t *) {
  if (block_clock_busy(face)) {
    word_done_ms = 0;
    return;
  }
  const int64_t now = time_source_uptime_ms();
  if (!word_done_ms) word_done_ms = now;
  if (now - word_done_ms < WORD_HOLD_MS) return;
  alarm_word = 1 - alarm_word;
  block_clock_set_text(face, ALARM_WORDS[alarm_word], true);
  word_done_ms = 0;
}

static void stop_alarm(void) {
  if (word_timer) {
    lv_timer_del(word_timer);
    word_timer = NULL;
  }
  if (alarm_mode) block_clock_set_layout(face, &count_layout);
  alarm_mode = false;
}

// The digits make way for TIME, which rains in from blank.
static void start_alarm(void) {
  if (alarm_mode) return;
  alarm_mode = true;
  alarm_started_ms = time_source_uptime_ms();
  block_clock_set_layout(face, &word_layout);
  alarm_word = 0;
  word_done_ms = 0;
  block_clock_set_text(face, ALARM_WORDS[0], true);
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
  face = block_clock_create(scr, &count_layout);

  // Created after the face so it draws over any piece passing behind it.
  clock_label = lv_label_create(scr);
  lv_obj_set_style_text_font(clock_label, &font_oswald_15, 0);
  lv_obj_set_style_text_color(clock_label, lv_color_hex(theme_palette_active().text), 0);
  lv_obj_align(clock_label, LV_ALIGN_TOP_MID, 0, CLOCK_Y);
  return scr;
}

static void enter(const clock_time_t *now) {
  stop_alarm();  // the screen is reused: always start in countdown mode
  update(now, false);
  block_clock_run(face, true);
}

static void on_time(const clock_time_t *now) {
  update(now, true);
}

// Whether cancelled or expired, the countdown and alarm must not outlive this screen.
static void leave(void) {
  countdown_cancel();
  stop_alarm();
  block_clock_run(face, false);
}

const timer_screen_ops blocks_timer_screen = {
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
