// Cheese Chase Timer Display: an MM SS countdown in cheese digits, stepping every 5 s, with the
// current time in the top wall; touch anywhere to cancel. On expiry the digits are
// eaten away and TIME / OVER flashes over the middle while the game goes on, until
// touched or the alarm timeout.
#include "cheese_theme.h"

#include "assets/fonts.h"
#include "core/app_state.h"
#include "core/clock_time.h"
#include "core/countdown.h"
#include "core/time_format.h"
#include "screens/ui_style.h"

#define SECONDS_STEP 5  // the countdown only visibly changes every 5 s
// How long before a step the mouse starts on it: a base plus some per changed digit,
// capped by the step itself.
#define LEAD_BASE_MS 1500
#define LEAD_PER_DIGIT_MS 1000
#define LEAD_MAX_MS 4000

static cheese_clock *face;
static lv_obj_t *clock_label;
static bool alarm_mode;
static int64_t alarm_started_ms;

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
// 00:05 until the alarm), or the next step's once the mouse should be working on it.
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
  const int lead = LV_MIN(LEAD_BASE_MS + LEAD_PER_DIGIT_MS * changed, LEAD_MAX_MS);
  const bool early = shown > 0 && ms - next * 1000LL <= lead;
  for (int i = 0; i < 4; i++) d[i] = early ? nxt[i] : cur[i];
}

static void update(const clock_time_t *now, bool animate) {
  char buf[8];
  format_hm(now->hour, now->min, buf, sizeof buf);
  lv_label_set_text(clock_label, buf);
  if (alarm_mode) return;  // the digits are gone for the alarm

  char d[4];
  target_digits(d);
  cheese_clock_set_text(face, d, animate);
}

// Touch anywhere: cancels the countdown, or dismisses the alarm. leave() cleans up either way.
static void on_cancel(lv_event_t *) {
  app_state_post(EV_CANCEL);
}

static void stop_alarm(void) {
  alarm_mode = false;
  cheese_clock_set_banner(face, NULL, NULL);
}

// The mouse eats the digits away and TIME / OVER flashes up over the game.
static void start_alarm(void) {
  if (alarm_mode) return;
  alarm_mode = true;
  alarm_started_ms = time_source_uptime_ms();
  cheese_clock_set_text(face, "    ", true);
  cheese_clock_set_banner(face, "TIME", "OVER");
}

static bool alarm_active(void) {
  return alarm_mode;
}

static int64_t alarm_elapsed_ms(void) {
  return alarm_mode ? time_source_uptime_ms() - alarm_started_ms : 0;
}

static lv_obj_t *create(void) {
  lv_obj_t *scr = ui_screen_create(on_cancel);  // the whole screen is the cancel button
  face = cheese_clock_create(scr, &cheese_clock_layout);
  cheese_clock_set_cats(face, 1);

  // In a gap in the top wall, like an arcade game's score; created after the face so it
  // draws over it.
  clock_label = lv_label_create(scr);
  lv_obj_set_style_text_font(clock_label, &font_oswald_15, 0);
  lv_obj_set_style_text_color(clock_label, lv_color_hex(theme_palette_active().text), 0);
  lv_obj_set_style_bg_color(clock_label, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(clock_label, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(clock_label, 6, 0);
  lv_obj_align(clock_label, LV_ALIGN_TOP_MID, 0, 0);
  return scr;
}

static void enter(const clock_time_t *now) {
  stop_alarm();  // the screen is reused: always start in countdown mode
  update(now, false);
  cheese_clock_run(face, true);
}

static void on_time(const clock_time_t *now) {
  update(now, true);
}

// Whether cancelled or expired, the countdown and alarm must not outlive this screen.
static void leave(void) {
  countdown_cancel();
  stop_alarm();
  cheese_clock_run(face, false);
}

const timer_screen_ops cheese_timer_screen = {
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
