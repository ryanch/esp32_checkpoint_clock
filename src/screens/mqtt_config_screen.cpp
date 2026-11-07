#include "mqtt_config_screen.h"

#include <stdio.h>
#include <stdlib.h>
#include "core/app_state.h"
#include "core/mqtt.h"
#include "core/settings.h"
#include "screens/form.h"

// Layout for a 480x320 display: three field rows and a button row above the keyboard.
//   Host ................ | Port .....
//   Topic ............................
//   User ........ | Pwd ........ [eye]
//            [Save]  [Cancel]
#define MARGIN 8
#define ROW_H 34
#define ROW_GAP 6
#define GAP 8           // between fields on one row
#define LABEL_W 46
#define PORT_LABEL_W 40
#define PORT_W 120      // port label + field
#define PORT_MAX_LEN 5
#define BTN_W 110
#define BTN_H 30
#define BTN_GAP 20
#define KB_H 160
#define INVALID_COLOR 0xe5484d

enum { F_HOST, F_PORT, F_TOPIC, F_USER, F_PASS, F_COUNT };

static lv_obj_t *fields[F_COUNT];
static lv_obj_t *kb;
static lv_obj_t *eye_btn;

// Points the keyboard at `ta` (digits only for the port) and clears any error mark.
static void focus(lv_obj_t *ta) {
  form_focus(fields, F_COUNT, ta, kb);
  lv_keyboard_set_mode(kb, ta == fields[F_PORT] ? LV_KEYBOARD_MODE_NUMBER : LV_KEYBOARD_MODE_TEXT_LOWER);
  lv_obj_remove_local_style_prop(ta, LV_STYLE_BORDER_COLOR, 0);
}

static void on_field_focused(lv_event_t *e) {
  focus(lv_event_get_target(e));
}

// Marks a field as invalid and puts the cursor in it.
static void reject(int f) {
  focus(fields[f]);
  lv_obj_set_style_border_color(fields[f], lv_color_hex(INVALID_COLOR), 0);
}

static void on_save(lv_event_t *) {
  const char *host = lv_textarea_get_text(fields[F_HOST]);
  const char *topic = lv_textarea_get_text(fields[F_TOPIC]);
  const int port = atoi(lv_textarea_get_text(fields[F_PORT]));
  // An empty host turns MQTT off; otherwise the port and topic must be usable.
  if (host[0] && (port < 1 || port > 65535)) return reject(F_PORT);
  if (host[0] && !topic[0]) return reject(F_TOPIC);
  settings_set_mqtt(host, port, topic, lv_textarea_get_text(fields[F_USER]),
                    lv_textarea_get_text(fields[F_PASS]));
  mqtt_reconfigure();
  app_state_post(EV_EXIT);
}

static void on_cancel(lv_event_t *) {
  app_state_post(EV_EXIT);
}

static lv_obj_t *create(void) {
  lv_obj_t *scr = lv_obj_create(NULL);
  lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
  const lv_coord_t hor = lv_disp_get_hor_res(NULL);
  const lv_coord_t full_w = hor - 2 * MARGIN;
  const lv_coord_t half_w = (full_w - ROW_H - 2 * GAP) / 2;  // user / password, leaving room for the eye
  lv_coord_t y = MARGIN;

  fields[F_HOST] = form_field(scr, MARGIN, y, full_w - PORT_W - GAP, ROW_H, "Host", LABEL_W, MQTT_HOST_MAX,
                              on_field_focused);
  fields[F_PORT] = form_field(scr, hor - MARGIN - PORT_W, y, PORT_W, ROW_H, "Port", PORT_LABEL_W, PORT_MAX_LEN,
                              on_field_focused);
  lv_textarea_set_accepted_chars(fields[F_PORT], "0123456789");
  y += ROW_H + ROW_GAP;
  fields[F_TOPIC] = form_field(scr, MARGIN, y, full_w, ROW_H, "Topic", LABEL_W, MQTT_TOPIC_MAX, on_field_focused);
  y += ROW_H + ROW_GAP;
  fields[F_USER] = form_field(scr, MARGIN, y, half_w, ROW_H, "User", LABEL_W, MQTT_USER_MAX, on_field_focused);
  fields[F_PASS] = form_field(scr, MARGIN + half_w + GAP, y, half_w, ROW_H, "Pwd", LABEL_W, MQTT_PASS_MAX,
                              on_field_focused);
  eye_btn = form_eye_button(scr, hor - MARGIN - ROW_H, y, ROW_H, fields[F_PASS]);
  y += ROW_H + ROW_GAP;

  const lv_coord_t btn_x = (hor - 2 * BTN_W - BTN_GAP) / 2;
  form_button(scr, btn_x, y, BTN_W, BTN_H, "Save", on_save);
  form_button(scr, btn_x + BTN_W + BTN_GAP, y, BTN_W, BTN_H, "Cancel", on_cancel);

  kb = lv_keyboard_create(scr);
  lv_obj_set_size(kb, hor, KB_H);
  lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, 0);
  return scr;
}

static void enter(const clock_time_t *) {
  const app_settings &s = settings();
  char port[8];
  snprintf(port, sizeof port, "%u", s.mqtt_port);
  lv_textarea_set_text(fields[F_HOST], s.mqtt_host);
  lv_textarea_set_text(fields[F_PORT], port);
  lv_textarea_set_text(fields[F_TOPIC], s.mqtt_topic);
  lv_textarea_set_text(fields[F_USER], s.mqtt_user);
  lv_textarea_set_text(fields[F_PASS], settings_mqtt_password());  // masked until the eye is tapped
  form_set_password_visible(eye_btn, false);
  for (lv_obj_t *f : fields) lv_obj_remove_local_style_prop(f, LV_STYLE_BORDER_COLOR, 0);
  focus(fields[F_HOST]);
}

// Clears the fields so no credentials stay in the widgets.
static void leave(void) {
  for (lv_obj_t *f : fields) lv_textarea_set_text(f, "");
}

static void on_time(const clock_time_t *) {}

const screen_ops mqtt_config_screen = {
  "MQTT_CONFIG",
  create,
  enter,
  leave,
  on_time,
};
