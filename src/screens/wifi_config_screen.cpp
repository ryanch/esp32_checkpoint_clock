#include "wifi_config_screen.h"

#include "core/app_state.h"
#include "core/network.h"
#include "core/settings.h"
#include "screens/form.h"

// Layout for a 480x320 display: two field rows and a button row above the keyboard.
#define MARGIN 10
#define LABEL_W 50
#define ROW_H 40
#define ROW_GAP 8
#define BTN_W 110
#define BTN_H 36
#define BTN_GAP 20
#define KB_H 160

static lv_obj_t *ssid_ta;
static lv_obj_t *pass_ta;
static lv_obj_t *kb;
static lv_obj_t *eye_btn;

// Points the keyboard at `ta` and shows it as the only focused field.
static void focus(lv_obj_t *ta) {
  lv_obj_t *const fields[] = {ssid_ta, pass_ta};
  form_focus(fields, 2, ta, kb);
}

static void on_field_focused(lv_event_t *e) {
  focus(lv_event_get_target(e));
}

// Clears both fields so no credentials stay in the widgets.
static void clear_fields(void) {
  lv_textarea_set_text(ssid_ta, "");
  lv_textarea_set_text(pass_ta, "");
}

static void on_save(lv_event_t *) {
  settings_set_wifi(lv_textarea_get_text(ssid_ta), lv_textarea_get_text(pass_ta));
  network_connect();
  app_state_post(EV_EXIT);
}

static void on_cancel(lv_event_t *) {
  app_state_post(EV_EXIT);
}

static lv_obj_t *create(void) {
  lv_obj_t *scr = lv_obj_create(NULL);
  lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
  const lv_coord_t hor = lv_disp_get_hor_res(NULL);
  const lv_coord_t field_w = hor - 2 * MARGIN;
  const lv_coord_t pass_y = MARGIN + ROW_H + ROW_GAP;

  ssid_ta = form_field(scr, MARGIN, MARGIN, field_w, ROW_H, "SSID", LABEL_W, WIFI_SSID_MAX, on_field_focused);
  pass_ta = form_field(scr, MARGIN, pass_y, field_w - ROW_H - ROW_GAP, ROW_H, "PWD", LABEL_W, WIFI_PASS_MAX,
                       on_field_focused);
  eye_btn = form_eye_button(scr, hor - MARGIN - ROW_H, pass_y, ROW_H, pass_ta);

  const lv_coord_t btn_y = MARGIN + 2 * (ROW_H + ROW_GAP);
  const lv_coord_t btn_x = (hor - 2 * BTN_W - BTN_GAP) / 2;
  form_button(scr, btn_x, btn_y, BTN_W, BTN_H, "Save", on_save);
  form_button(scr, btn_x + BTN_W + BTN_GAP, btn_y, BTN_W, BTN_H, "Cancel", on_cancel);

  kb = lv_keyboard_create(scr);
  lv_obj_set_size(kb, hor, KB_H);
  lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, 0);
  return scr;
}

static void enter(const clock_time_t *) {
  lv_textarea_set_text(ssid_ta, settings().wifi_ssid);
  lv_textarea_set_text(pass_ta, "");
  form_set_password_visible(eye_btn, false);
  focus(ssid_ta);
}

static void leave(void) {
  clear_fields();
}

static void on_time(const clock_time_t *) {}

const screen_ops wifi_config_screen = {
  "WIFI_CONFIG",
  create,
  enter,
  leave,
  on_time,
};
