#include "wifi_config_screen.h"

#include "assets/icons.h"
#include "core/app_state.h"
#include "core/network.h"
#include "core/settings.h"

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
static lv_obj_t *eye_img;

// Points the keyboard at `ta` and shows it as the only focused field.
static void focus(lv_obj_t *ta) {
  lv_obj_t *other = ta == ssid_ta ? pass_ta : ssid_ta;
  lv_obj_clear_state(other, LV_STATE_FOCUSED);
  lv_obj_add_state(ta, LV_STATE_FOCUSED);
  lv_keyboard_set_textarea(kb, ta);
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

// Shows or hides the password and updates the eye icon to match.
static void set_pass_visible(bool visible) {
  lv_textarea_set_password_mode(pass_ta, !visible);
  lv_img_set_src(eye_img, visible ? &icon_eye_off : &icon_eye);
}

static void on_toggle_pass(lv_event_t *) {
  set_pass_visible(lv_textarea_get_password_mode(pass_ta));
}

static void on_cancel(lv_event_t *) {
  app_state_post(EV_EXIT);
}

static lv_obj_t *field(lv_obj_t *scr, lv_coord_t y, const char *label, uint32_t max_len) {
  lv_obj_t *l = lv_label_create(scr);
  lv_label_set_text(l, label);
  lv_obj_set_pos(l, MARGIN, y + (ROW_H - lv_font_get_line_height(LV_FONT_DEFAULT)) / 2);

  lv_obj_t *ta = lv_textarea_create(scr);
  lv_textarea_set_one_line(ta, true);
  lv_textarea_set_max_length(ta, max_len);
  lv_obj_set_size(ta, lv_disp_get_hor_res(NULL) - 2 * MARGIN - LABEL_W, ROW_H);
  lv_obj_set_pos(ta, MARGIN + LABEL_W, y);
  lv_obj_add_event_cb(ta, on_field_focused, LV_EVENT_FOCUSED, NULL);
  return ta;
}

static lv_obj_t *button(lv_obj_t *scr, lv_coord_t x, lv_coord_t y, const char *text, lv_event_cb_t cb) {
  lv_obj_t *btn = lv_btn_create(scr);
  lv_obj_set_size(btn, BTN_W, BTN_H);
  lv_obj_set_pos(btn, x, y);
  lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);
  lv_obj_t *l = lv_label_create(btn);
  lv_label_set_text(l, text);
  lv_obj_center(l);
  return btn;
}

static lv_obj_t *create(void) {
  lv_obj_t *scr = lv_obj_create(NULL);
  lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
  const lv_coord_t hor = lv_disp_get_hor_res(NULL);

  ssid_ta = field(scr, MARGIN, "SSID", WIFI_SSID_MAX);
  pass_ta = field(scr, MARGIN + ROW_H + ROW_GAP, "PWD", WIFI_PASS_MAX);
  const lv_coord_t pass_y = MARGIN + ROW_H + ROW_GAP;
  lv_obj_set_width(pass_ta, hor - 2 * MARGIN - LABEL_W - ROW_H - ROW_GAP);

  lv_obj_t *eye_btn = lv_btn_create(scr);
  lv_obj_set_size(eye_btn, ROW_H, ROW_H);
  lv_obj_set_pos(eye_btn, hor - MARGIN - ROW_H, pass_y);
  lv_obj_set_style_pad_all(eye_btn, 0, 0);
  lv_obj_add_event_cb(eye_btn, on_toggle_pass, LV_EVENT_CLICKED, NULL);
  eye_img = lv_img_create(eye_btn);
  lv_obj_set_style_img_recolor(eye_img, lv_color_white(), 0);
  lv_obj_set_style_img_recolor_opa(eye_img, LV_OPA_COVER, 0);
  lv_obj_center(eye_img);
  set_pass_visible(false);

  const lv_coord_t btn_y = MARGIN + 2 * (ROW_H + ROW_GAP);
  const lv_coord_t btn_x = (hor - 2 * BTN_W - BTN_GAP) / 2;
  button(scr, btn_x, btn_y, "Save", on_save);
  button(scr, btn_x + BTN_W + BTN_GAP, btn_y, "Cancel", on_cancel);

  kb = lv_keyboard_create(scr);
  lv_obj_set_size(kb, hor, KB_H);
  lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, 0);
  return scr;
}

static void enter(const clock_time_t *) {
  lv_textarea_set_text(ssid_ta, settings().wifi_ssid);
  lv_textarea_set_text(pass_ta, "");
  set_pass_visible(false);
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
