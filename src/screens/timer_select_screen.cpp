#include "timer_select_screen.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "assets/fonts.h"
#include "assets/icons.h"
#include "core/app_state.h"
#include "core/countdown.h"
#include "core/notifications.h"
#include "core/settings.h"
#include "core/time_format.h"
#include "screens/notifications_screen.h"
#include "screens/ui_style.h"

// Layout for a 480x320 display. Each choice is an hours card and a minutes card with
// colon dots between, like the clock face.
#define CARD_W 58
#define CARD_H 88
#define COLON_GAP 12
#define PANEL_PAD 8
#define CHOICE_COUNT 3
#define TOUCH_PAD 8  // extra invisible hit area around each card

// Palette accents (themes with accents): X, the three choices left to right, the gear,
// the notifications button, the alarm bell.
#define ACCENT_X 0
#define ACCENT_CHOICE0 1
#define ACCENT_GEAR 4
#define ACCENT_NOTIFY 5
#define ACCENT_ALARM 6
#define NOTIFY_ICON_BELL 0
#define NOTIFY_ICON_MESSAGE 1  // the speech bubble

static lv_obj_t *hour_btns[CHOICE_COUNT];
static lv_obj_t *min_btns[CHOICE_COUNT];
static int choice_min[CHOICE_COUNT];  // minutes since start of today (may pass midnight)

static void refresh_labels(void) {
  char buf[8];
  const bool use_24h = settings().use_24h;
  for (int i = 0; i < CHOICE_COUNT; i++) {
    snprintf(buf, sizeof buf, use_24h ? "%02d" : "%d", display_hour(choice_min[i] / 60));
    ui_button_set_text(hour_btns[i], buf);
    snprintf(buf, sizeof buf, "%02d", choice_min[i] % 60);
    ui_button_set_text(min_btns[i], buf);
  }
}

static void refresh_choices(const clock_time_t *now) {
  next_half_hours(now->hour * 3600L + now->min * 60L + now->sec, choice_min);
  refresh_labels();
}

// The hours and minutes cards of a choice press down together.
static void on_press_sync(lv_event_t *e) {
  const int i = (int)(intptr_t)lv_event_get_user_data(e);
  lv_obj_t *other = lv_event_get_target(e) == hour_btns[i] ? min_btns[i] : hour_btns[i];
  if (lv_event_get_code(e) == LV_EVENT_PRESSED) lv_obj_add_state(other, LV_STATE_PRESSED);
  else lv_obj_clear_state(other, LV_STATE_PRESSED);
}

// Seconds until the alarm in test mode, or 0 for normal :00/:30 targets. On the desktop,
// setting TEST_ALARM in the environment turns it on regardless of the time picked.
static int alarm_test_seconds() {
#ifndef ARDUINO
  if (getenv("TEST_ALARM")) return 15;
#endif
  return ALARM_TEST_SECONDS;
}

// Starts a countdown to the chosen clock time and shows the Timer Display.
static void on_choice(lv_event_t *e) {
  const int i = (int)(intptr_t)lv_event_get_user_data(e);
  const int64_t now_ms = time_source_now_ms();
  const int64_t now_s = now_ms / 1000;
  const int64_t day_start_ms = (now_s - now_s % 86400) * 1000;
  int64_t target_ms = day_start_ms + (int64_t)choice_min[i] * 60 * 1000;
  const int test_s = alarm_test_seconds();
  if (test_s > 0) target_ms = now_ms + test_s * 1000LL;
  if (target_ms <= now_ms) {
    // The boundary passed since the labels were drawn; show the new choices instead.
    clock_time_t now = time_source_now();
    refresh_choices(&now);
    return;
  }
  countdown_start(target_ms);
  if (!app_state_post(EV_TIMER_SELECTED)) countdown_cancel();
}

static void on_settings(lv_event_t *) {
  app_state_post(EV_OPEN_SETTINGS);
}

static void on_alarm(lv_event_t *) {
  app_state_post(EV_OPEN_ALARM);
}

static void on_notifications(lv_event_t *) {
  notifications_screen_open();
}

static void on_exit(lv_event_t *) {
  app_state_post(EV_EXIT);
}

static lv_obj_t *create(void) {
  lv_obj_t *scr = ui_screen_create(NULL);

  const lv_coord_t group_w = 2 * CARD_W + COLON_GAP;
  const lv_coord_t panel_w = group_w + 2 * PANEL_PAD;
  const lv_coord_t panel_h = CARD_H + 2 * PANEL_PAD;
  const lv_coord_t hor = lv_disp_get_hor_res(NULL);
  const lv_coord_t edge = PANEL_PAD;  // left/right panels sit this far from the screen edges
  const lv_coord_t py = (lv_disp_get_ver_res(NULL) - panel_h) / 2;
  const lv_coord_t y0 = py + PANEL_PAD;
  for (int i = 0; i < CHOICE_COUNT; i++) {
    void *idx = (void *)(intptr_t)i;
    // Left panel at the left edge, middle centered, right panel at the right edge.
    const lv_coord_t px = (i == 0) ? edge : (i == 1) ? (hor - panel_w) / 2 : hor - edge - panel_w;
    const lv_coord_t x = px + PANEL_PAD;
    ui_panel(scr, px, py, panel_w, panel_h);
    lv_obj_t **pair[2] = {&hour_btns[i], &min_btns[i]};
    for (int k = 0; k < 2; k++) {
      *pair[k] = ui_button(scr, CARD_W, CARD_H, &font_oswald_52, "", on_choice, idx);
      lv_obj_set_pos(*pair[k], x + k * (CARD_W + COLON_GAP), y0);
      lv_obj_set_ext_click_area(*pair[k], TOUCH_PAD);
      ui_set_accent(*pair[k], ACCENT_CHOICE0 + i);
      lv_obj_add_event_cb(*pair[k], on_press_sync, LV_EVENT_PRESSED, idx);
      lv_obj_add_event_cb(*pair[k], on_press_sync, LV_EVENT_RELEASED, idx);
      lv_obj_add_event_cb(*pair[k], on_press_sync, LV_EVENT_PRESS_LOST, idx);
    }
    ui_colon(scr, x + CARD_W + COLON_GAP / 2, y0 + CARD_H / 2, 28);
  }

  ui_set_accent(ui_icon_button(scr, &icon_gear, on_settings), ACCENT_GEAR);
  ui_set_accent(ui_icon_button(scr, notify_icon(NOTIFY_ICON_MESSAGE, true), on_notifications, true), ACCENT_NOTIFY);
  ui_set_accent(ui_bottom_icon_button(scr, notify_icon(NOTIFY_ICON_BELL, true), on_alarm), ACCENT_ALARM);
  ui_set_accent(ui_x_button(scr, on_exit), ACCENT_X);
  return scr;
}

static void enter(const clock_time_t *now) {
  refresh_choices(now);
}

static void leave(void) {}

const screen_ops timer_select_screen = {
  "TIMER_SELECTION",
  create,
  enter,
  leave,
  refresh_choices,  // a boundary passing while open updates the buttons
};
