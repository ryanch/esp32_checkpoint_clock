// Checkpoint Timer Display: flip-clock MM:SS countdown, current time at the top, touch
// anywhere to cancel. When the countdown expires it switches to alarm mode: the same
// cards alternate TIME / OVER until touched or the alarm timeout.
#include "checkpoint_theme.h"

#include "assets/digit_glyphs.h"
#include "assets/fonts.h"
#include "core/app_state.h"
#include "core/clock_time.h"
#include "core/countdown.h"
#include "core/time_format.h"
#include "screens/ui_style.h"
#include "widgets/flip_card.h"

// Layout for a 480x320 display: a small centered clock above four big cards, the same
// digit assets as the main clock, vertically centered and as tall as the clock allows.
#define CARD_W 94
#define CLOCK_H 23        // font_oswald_15 line height
#define CLOCK_PAD 8       // gap between the clock and the countdown
#define PAIR_GAP 6
#define COLON_GAP 20
#define CLOCK_Y 6
#define CARD_H (320 - 2 * (CLOCK_Y + CLOCK_H + CLOCK_PAD))
#define TOTAL_W (4 * CARD_W + 2 * PAIR_GAP + COLON_GAP)

#define SECONDS_STEP 5   // countdown only visibly changes every 5 s, like the clock

enum { M_TENS, M_ONES, S_TENS, S_ONES, CARD_COUNT };

static const flip_glyphs big_glyphs = {&digit_big_a8[0][0], DIGIT_BIG_W, DIGIT_BIG_H};

// Alarm words, as indices into digit_big_a8 (letters follow the digits; see ALARM_LETTERS
// in tools/gen_digit_glyphs.py).
#define GLYPH_T (10)
#define GLYPH_I (11)
#define GLYPH_M (12)
#define GLYPH_E (13)
#define GLYPH_O (14)
#define GLYPH_V (15)
#define GLYPH_R (16)
static const int ALARM_WORDS[][CARD_COUNT] = {
  {GLYPH_T, GLYPH_I, GLYPH_M, GLYPH_E},
  {GLYPH_O, GLYPH_V, GLYPH_E, GLYPH_R},
};
#define ALARM_WORD_MS 2000  // time each word is shown
#define STAGGER_MS 40       // delay between neighbouring cards flipping

static flip_card *cards[CARD_COUNT];
static lv_obj_t *clock_label;
static lv_obj_t *colon;
static bool alarm_mode;
static int alarm_word;
static int64_t alarm_started_ms;
static lv_timer_t *word_timer;

// Remaining time rounded *up* to the 5 s step, so it reads 0:05 until the alarm
// rather than sitting on 0:00.
static void compute_digits(int digits[CARD_COUNT]) {
  int64_t ms = countdown_remaining_ms();
  int secs = ms > 0 ? (int)((ms + 999) / 1000) : 0;
  secs = (secs + SECONDS_STEP - 1) / SECONDS_STEP * SECONDS_STEP;
  int min = secs / 60;
  if (min > 99) min = 99;
  int sec = secs % 60;
  digits[M_TENS] = min / 10;
  digits[M_ONES] = min % 10;
  digits[S_TENS] = sec / 10;
  digits[S_ONES] = sec % 10;
}

static void update(const clock_time_t *now, bool animate) {
  char buf[8];
  format_hm(now->hour, now->min, buf, sizeof buf);
  lv_label_set_text(clock_label, buf);
  if (alarm_mode) return;  // the cards belong to the alarm words

  int digits[CARD_COUNT];
  compute_digits(digits);
  for (int i = 0; i < CARD_COUNT; i++) flip_card_set(cards[i], digits[i], animate);
}

// Touch anywhere: cancels the countdown, or dismisses the alarm. leave() cleans up either way.
static void on_cancel(lv_event_t *) {
  app_state_post(EV_CANCEL);
}

static void show_alarm_word(int w) {
  alarm_word = w;
  for (int i = 0; i < CARD_COUNT; i++) {
    flip_card_set(cards[i], ALARM_WORDS[w][i], true, i * STAGGER_MS);
  }
}

static void on_word_timer(lv_timer_t *) {
  show_alarm_word(1 - alarm_word);
}

static void stop_alarm(void) {
  if (word_timer) {
    lv_timer_del(word_timer);
    word_timer = NULL;
  }
  alarm_mode = false;
  lv_obj_clear_flag(colon, LV_OBJ_FLAG_HIDDEN);
}

static void start_alarm(void) {
  if (alarm_mode) return;
  alarm_mode = true;
  alarm_started_ms = time_source_uptime_ms();
  lv_obj_add_flag(colon, LV_OBJ_FLAG_HIDDEN);
  show_alarm_word(0);
  word_timer = lv_timer_create(on_word_timer, ALARM_WORD_MS, NULL);
}

static bool alarm_active(void) {
  return alarm_mode;
}

static int64_t alarm_elapsed_ms(void) {
  return alarm_mode ? time_source_uptime_ms() - alarm_started_ms : 0;
}

static lv_obj_t *create(void) {
  lv_obj_t *scr = ui_screen_create(NULL);

  clock_label = lv_label_create(scr);
  lv_obj_set_style_text_font(clock_label, &font_oswald_15, 0);
  lv_obj_set_style_text_color(clock_label, lv_color_hex(0xe8e8e0), 0);
  lv_obj_align(clock_label, LV_ALIGN_TOP_MID, 0, CLOCK_Y);

  // The whole screen is the cancel button.
  lv_obj_add_flag(scr, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(scr, on_cancel, LV_EVENT_CLICKED, NULL);

  const lv_coord_t y0 = (lv_disp_get_ver_res(NULL) - CARD_H) / 2;
  lv_coord_t x = (lv_disp_get_hor_res(NULL) - TOTAL_W) / 2;
  cards[M_TENS] = flip_card_create(scr, x, y0, CARD_W, CARD_H, &big_glyphs, 0, true);
  x += CARD_W + PAIR_GAP;
  cards[M_ONES] = flip_card_create(scr, x, y0, CARD_W, CARD_H, &big_glyphs, 0, true);
  x += CARD_W;
  colon = ui_colon(scr, x + COLON_GAP / 2, y0 + CARD_H / 2, 44);
  x += COLON_GAP;
  cards[S_TENS] = flip_card_create(scr, x, y0, CARD_W, CARD_H, &big_glyphs, 0, true);
  x += CARD_W + PAIR_GAP;
  cards[S_ONES] = flip_card_create(scr, x, y0, CARD_W, CARD_H, &big_glyphs, 0, true);
  return scr;
}

static void enter(const clock_time_t *now) {
  stop_alarm();  // the screen is reused: always start in countdown mode
  update(now, false);
}

static void on_time(const clock_time_t *now) {
  update(now, true);
}

// Whether cancelled or expired, the countdown and alarm must not outlive this screen.
static void leave(void) {
  countdown_cancel();
  stop_alarm();
}

const timer_screen_ops checkpoint_timer_screen = {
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
