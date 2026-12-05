// Wake alarm setup: ON/OFF top left, X top right, the time in the middle with + above and
// - below the hour and the minutes (and AM/PM beside it in 12-hour mode), and a button for
// each day of the week along the bottom. Changes are saved as they are made.
#include "alarm_screen.h"

#include <stdint.h>
#include <stdio.h>
#include "assets/fonts.h"
#include "core/app_state.h"
#include "core/settings.h"
#include "core/time_format.h"
#include "screens/ui_style.h"
#include "themes/theme.h"

// Layout for a 480x320 display.
#define FIELD_W 110       // the hour and minute cards and their + / - buttons
#define COLON_GAP 24
#define STEP_H 54
#define CARD_H 96
#define PLUS_Y 14
#define CARD_Y 76
#define MINUS_Y 180
#define DAY_W 60
#define DAY_H 60
#define DAY_GAP 8
#define DAY_Y 248
#define ON_W 96
#define ON_H 56
#define AMPM_W 72
#define AMPM_H 56
#define CORNER 12         // margin of the ON/OFF button, matching the X
#define CORNER_PAD 8      // its backing panel's border, matching the X
#define DAY_COUNT 7

// Palette accents (themes with accents).
#define ACCENT_X 0
#define ACCENT_ON 3
#define ACCENT_HOUR 1
#define ACCENT_MIN 2
#define ACCENT_AMPM 4
#define ACCENT_DAY0 0     // the days take consecutive accents

enum { FIELD_HOUR, FIELD_MIN, FIELD_COUNT };

// A step is encoded in a button's user data as field * 2 + (up ? 1 : 0).
#define STEP_CODE(field, up) ((void *)(intptr_t)((field) * 2 + (up)))

static const char *const day_names[DAY_COUNT] = {"S", "M", "T", "W", "Th", "F", "S"};

// The alarm being edited; copied from settings on enter.
static bool on;
static int hour, minute, days;

static lv_obj_t *on_btn, *ampm_btn, *no_days_label;
static lv_obj_t *field_labels[FIELD_COUNT];
static lv_obj_t *day_btns[DAY_COUNT];

static void save(void) {
  settings_set_wake_alarm(on, hour, minute, days);
}

static lv_obj_t *add_label(lv_obj_t *parent, const lv_font_t *font, const char *text) {
  lv_obj_t *label = lv_label_create(parent);
  lv_obj_set_style_text_font(label, font, 0);
  lv_label_set_text(label, text);
  lv_obj_center(label);
  return label;
}

// A selected toggle looks like a button; an unselected one sinks into the background.
static void paint_toggle(lv_obj_t *btn, bool selected, int accent) {
  lv_obj_remove_local_style_prop(btn, LV_STYLE_BG_COLOR, 0);
  lv_obj_remove_local_style_prop(btn, LV_STYLE_TEXT_COLOR, 0);
  if (selected) {
    ui_set_accent(btn, accent);
  } else {
    lv_obj_set_style_bg_color(btn, lv_color_hex(theme_palette_active().panel), 0);
    lv_obj_set_style_text_color(btn, lv_color_hex(theme_palette_active().dim), 0);
  }
}

static void refresh(void) {
  char buf[8];
  const bool use_24h = settings().use_24h;
  snprintf(buf, sizeof buf, use_24h ? "%02d" : "%d", display_hour(hour));
  lv_label_set_text(field_labels[FIELD_HOUR], buf);
  snprintf(buf, sizeof buf, "%02d", minute);
  lv_label_set_text(field_labels[FIELD_MIN], buf);

  if (use_24h) lv_obj_add_flag(ampm_btn, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_clear_flag(ampm_btn, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(lv_obj_get_child(ampm_btn, 0), hour < 12 ? "AM" : "PM");

  lv_label_set_text(lv_obj_get_child(on_btn, 0), on ? "ON" : "OFF");
  paint_toggle(on_btn, on, ACCENT_ON);
  for (int i = 0; i < DAY_COUNT; i++) paint_toggle(day_btns[i], days & (1 << i), ACCENT_DAY0 + i);

  if (on && !days) lv_obj_clear_flag(no_days_label, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(no_days_label, LV_OBJ_FLAG_HIDDEN);
}

static void step(int code) {
  const int delta = (code & 1) ? 1 : -1;
  if (code / 2 == FIELD_HOUR) hour = (hour + 24 + delta) % 24;
  else minute = (minute + 60 + delta) % 60;  // wraps without carrying into the hour
  refresh();
}

// A tap steps once and a hold repeats. A held run is saved once, on release.
static void on_step(lv_event_t *e) {
  const lv_event_code_t event = lv_event_get_code(e);
  if (event == LV_EVENT_SHORT_CLICKED || event == LV_EVENT_LONG_PRESSED_REPEAT) {
    step((int)(intptr_t)lv_event_get_user_data(e));
  }
  if (event != LV_EVENT_LONG_PRESSED_REPEAT) save();
}

static void on_toggle_on(lv_event_t *) {
  on = !on;
  refresh();
  save();
}

static void on_toggle_day(lv_event_t *e) {
  days ^= 1 << (int)(intptr_t)lv_event_get_user_data(e);
  refresh();
  save();
}

static void on_toggle_ampm(lv_event_t *) {
  hour = (hour + 12) % 24;
  refresh();
  save();
}

static void on_exit(lv_event_t *) {
  app_state_post(EV_EXIT);
}

// No hinge on the + / - buttons: it would hide the minus.
static void add_step_button(lv_obj_t *scr, lv_coord_t x, lv_coord_t y, int field, bool up) {
  lv_obj_t *btn = ui_plain_button(scr, FIELD_W, STEP_H, NULL, NULL);
  lv_obj_set_pos(btn, x, y);
  lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
  const lv_event_code_t events[] = {LV_EVENT_SHORT_CLICKED, LV_EVENT_LONG_PRESSED_REPEAT,
                                    LV_EVENT_RELEASED, LV_EVENT_PRESS_LOST};
  for (lv_event_code_t event : events) lv_obj_add_event_cb(btn, on_step, event, STEP_CODE(field, up));
  add_label(btn, &font_oswald_30, up ? "+" : "-");
  ui_set_accent(btn, field == FIELD_HOUR ? ACCENT_HOUR : ACCENT_MIN);
}

static lv_obj_t *create(void) {
  lv_obj_t *scr = ui_screen_create(NULL);
  const lv_coord_t hor = lv_disp_get_hor_res(NULL);

  const lv_coord_t x0 = (hor - 2 * FIELD_W - COLON_GAP) / 2;
  for (int f = 0; f < FIELD_COUNT; f++) {
    const lv_coord_t x = x0 + f * (FIELD_W + COLON_GAP);
    add_step_button(scr, x, PLUS_Y, f, true);
    lv_obj_t *card = ui_card(scr, x, CARD_Y, FIELD_W, CARD_H);
    field_labels[f] = add_label(card, &font_oswald_52, "");
    lv_obj_align(field_labels[f], LV_ALIGN_CENTER, 0, ui_digit_center_shift(&font_oswald_52));
    add_step_button(scr, x, MINUS_Y, f, false);
  }
  ui_colon(scr, hor / 2, CARD_Y + CARD_H / 2, 28);

  // Centred in the space to the right of the minutes.
  const lv_coord_t right = x0 + 2 * FIELD_W + COLON_GAP;
  ampm_btn = ui_plain_button(scr, AMPM_W, AMPM_H, on_toggle_ampm, NULL);
  lv_obj_set_pos(ampm_btn, right + (hor - right - AMPM_W) / 2, CARD_Y + (CARD_H - AMPM_H) / 2);
  add_label(ampm_btn, &font_oswald_26, "");
  ui_set_accent(ampm_btn, ACCENT_AMPM);

  no_days_label = lv_label_create(scr);
  lv_obj_set_style_text_font(no_days_label, &font_oswald_15, 0);
  lv_obj_set_style_text_color(no_days_label, lv_color_hex(theme_palette_active().text), 0);
  lv_obj_set_style_text_align(no_days_label, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_width(no_days_label, x0);
  lv_label_set_text(no_days_label, "No days\nselected");
  lv_obj_set_pos(no_days_label, 0, CARD_Y + CARD_H / 2 - font_oswald_15.line_height);

  ui_panel(scr, CORNER - CORNER_PAD, CORNER - CORNER_PAD, ON_W + 2 * CORNER_PAD, ON_H + 2 * CORNER_PAD);
  on_btn = ui_plain_button(scr, ON_W, ON_H, on_toggle_on, NULL);
  lv_obj_set_pos(on_btn, CORNER, CORNER);
  add_label(on_btn, &font_oswald_26, "");

  const lv_coord_t days_x = (hor - DAY_COUNT * DAY_W - (DAY_COUNT - 1) * DAY_GAP) / 2;
  for (int i = 0; i < DAY_COUNT; i++) {
    day_btns[i] = ui_plain_button(scr, DAY_W, DAY_H, on_toggle_day, (void *)(intptr_t)i);
    lv_obj_set_pos(day_btns[i], days_x + i * (DAY_W + DAY_GAP), DAY_Y);
    add_label(day_btns[i], &font_oswald_26, day_names[i]);
  }

  ui_set_accent(ui_x_button(scr, on_exit), ACCENT_X);
  return scr;
}

static void enter(const clock_time_t *) {
  const app_settings &s = settings();
  on = s.alarm_on;
  hour = s.alarm_hour;
  minute = s.alarm_min;
  days = s.alarm_days;
  refresh();
}

static void leave(void) {
  save();  // in case the screen is replaced while a button is still held
}

static void on_time(const clock_time_t *) {}

const screen_ops alarm_screen = {
  "ALARM_SET",
  create,
  enter,
  leave,
  on_time,
};
