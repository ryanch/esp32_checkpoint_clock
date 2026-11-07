#include "settings_screen.h"

#include <stdint.h>
#include <stdio.h>
#include "assets/fonts.h"
#include "assets/songs.h"
#include "core/app_state.h"
#include "core/brightness.h"
#include "core/mem.h"
#include "core/mqtt.h"
#include "core/network.h"
#include "core/settings.h"
#include "core/sound.h"
#include "core/system.h"
#include "screens/ui_style.h"
#include "themes/theme.h"
#include "widgets/flip_card.h"

// Layout for a 480x320 display: up arrow, the setting card, down arrow, stacked and
// centred; the card stays clear of the X button's panel in the top-right corner.
#define CARD_W 320
#define CARD_H 200
#define ARROW_W 120
#define ARROW_H 44
#define EDGE 8          // arrows from the top/bottom screen edges
#define TITLE_Y 14
#define STEP_W 64       // "-" / "+" buttons
#define STEP_H 88
#define STEP_MARGIN 14
#define OPTION_W 132    // toggle option buttons
#define OPTION_H 88
#define OPTION_GAP 12
#define WIFI_SSID_Y 50  // WiFi/MQTT/Theme card: SSID, broker or theme name above the hinge, button below it
#define WIFI_STATUS_Y 104
#define WIFI_BTN_W 150
#define WIFI_BTN_H 54
#define WIFI_BTN_Y 134

#define PERCENT_STEP 5
#define VOLUME_STEP 10
#define SONG_NAME_W (CARD_W - 2 * (STEP_MARGIN + STEP_W) - 8)  // between "-" and "+"

enum setting_kind { K_PERCENT, K_VOLUME, K_SONG, K_HOUR, K_TZ, K_TOGGLE, K_LIST, K_WIFI, K_MQTT };

enum setting_id {
  S_THEME,
  S_DAY_BRIGHT,
  S_NIGHT_BRIGHT,
  S_VOLUME,
  S_ALARM_SONG,
  S_NIGHT_START,
  S_NIGHT_END,
  S_HOUR_MODE,
  S_DST,
  S_TIMEZONE,
  S_WIFI,
  S_NOTIFY,
  S_COUNT
};

struct setting_def {
  const char *title;
  setting_kind kind;
  const char *options[2];  // K_TOGGLE labels, left and right
};

static const setting_def defs[S_COUNT] = {
  /* S_THEME        */ {"Theme", K_LIST, {}},
  /* S_DAY_BRIGHT   */ {"Day Bright", K_PERCENT, {}},
  /* S_NIGHT_BRIGHT */ {"Night Bright", K_PERCENT, {}},
  /* S_VOLUME       */ {"Alarm Volume", K_VOLUME, {}},
  /* S_ALARM_SONG   */ {"Alarm Song", K_SONG, {}},
  /* S_NIGHT_START  */ {"Night Start", K_HOUR, {}},
  /* S_NIGHT_END    */ {"Night End", K_HOUR, {}},
  /* S_HOUR_MODE    */ {"Hour Mode", K_TOGGLE, {"12 hour", "24 hour"}},
  /* S_DST          */ {"DST", K_TOGGLE, {"On", "Off"}},
  /* S_TIMEZONE     */ {"Timezone", K_TZ, {}},
  /* S_WIFI        */ {"WiFi Settings", K_WIFI, {}},
  /* S_NOTIFY       */ {"Notifications", K_MQTT, {}},
};

static lv_obj_t *card;         // live, interactive card face
static lv_obj_t *title_label;
static lv_obj_t *value_label;
static lv_obj_t *step_btns[2];    // [0] = "-", [1] = "+"
static lv_obj_t *option_btns[2];  // toggle options
static lv_obj_t *wifi_ssid_label;  // WiFi and Notifications (MQTT) cards: name, status, Configure
static lv_obj_t *wifi_status_label;
static lv_obj_t *wifi_btn;
static lv_obj_t *apply_btn;    // theme card, shown while a different theme is picked
static int pending_theme;      // theme picked on the theme card, applied by restarting
static flip_card *flipper;     // image card shown over `card` while flipping
static lv_color_t *faces[2];   // snapshots of `card`: allocated once, kept
static int last_to;            // face used as the target of the latest flip
static bool flipping;
static int cur;                // shown setting
static lv_obj_t *frame_btns[3];  // up, down, X
static int card_accent = -1;   // palette accent of the card face (themes with accents)

// Value of setting `id`: the number for steppers, the selected option index for toggles.
static int get_value(int id) {
  const app_settings &s = settings();
  switch (id) {
    case S_DAY_BRIGHT: return s.day_bright;
    case S_NIGHT_BRIGHT: return s.night_bright;
    case S_VOLUME: return s.volume;
    case S_ALARM_SONG: return s.alarm_song;
    case S_NIGHT_START: return s.night_start;
    case S_NIGHT_END: return s.night_end;
    case S_HOUR_MODE: return s.use_24h ? 1 : 0;
    case S_DST: return s.dst ? 0 : 1;
    case S_TIMEZONE: return s.tz_offset;
    case S_THEME: return pending_theme;
    default: return 0;
  }
}

static void set_value(int id, int v) {
  switch (id) {
    case S_DAY_BRIGHT: settings_set_day_bright(v); break;
    case S_NIGHT_BRIGHT: settings_set_night_bright(v); break;
    case S_VOLUME: settings_set_volume(v); break;
    case S_ALARM_SONG: settings_set_alarm_song((v + SONG_COUNT) % SONG_COUNT); break;  // wraps
    case S_NIGHT_START: settings_set_night_start(v); break;
    case S_NIGHT_END: settings_set_night_end(v); break;
    case S_HOUR_MODE: settings_set_use_24h(v == 1); break;
    case S_DST: settings_set_dst(v == 0); break;
    case S_TIMEZONE: settings_set_tz_offset(v); break;
    case S_THEME: pending_theme = (v + theme_count()) % theme_count(); break;  // wraps
    default: break;
  }
}

static void show_hide(lv_obj_t *obj, bool show) {
  if (show) lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

// Shows the current value of setting `cur` on the live card.
static void refresh_value(void) {
  const setting_def &d = defs[cur];
  const int v = get_value(cur);
  char buf[24];
  switch (d.kind) {
    case K_PERCENT:
    case K_VOLUME: snprintf(buf, sizeof buf, "%d%%", v); break;
    case K_SONG: snprintf(buf, sizeof buf, "%s", songs[v].name); break;
    case K_HOUR: snprintf(buf, sizeof buf, "%d", v); break;  // always 24-hour
    case K_TZ: snprintf(buf, sizeof buf, v == 0 ? "0" : "%+d", v); break;
    case K_WIFI:
      buf[0] = 0;
      lv_label_set_text(wifi_ssid_label, settings().wifi_ssid[0] ? settings().wifi_ssid : "Not configured");
      lv_label_set_text(wifi_status_label, network_status_text(network_status()));
      break;
    case K_MQTT:
      buf[0] = 0;
      if (settings().mqtt_host[0]) lv_label_set_text_fmt(wifi_ssid_label, "%s:%u", settings().mqtt_host, settings().mqtt_port);
      else lv_label_set_text(wifi_ssid_label, "No broker");
      lv_label_set_text(wifi_status_label, mqtt_status_text(mqtt_get_status()));
      break;
    case K_LIST:
      snprintf(buf, sizeof buf, "%s", theme_at(v).name);
      show_hide(apply_btn, v != theme_index(theme_active().id));
      break;
    case K_TOGGLE:
      buf[0] = 0;
      ui_button_set_dim(option_btns[0], v != 0);
      ui_button_set_dim(option_btns[1], v != 1);
      break;
  }
  lv_label_set_text(value_label, buf);
  // Brightness settings show their value on the backlight while they are being viewed.
  if (d.kind == K_PERCENT) brightness_preview((uint8_t)v);
}

// In a theme with accents, every setting gets a new card colour, with its controls in
// another one.
static void recolor_card(void) {
  card_accent = ui_random_accent(card_accent);
  ui_set_accent(card, card_accent);
  const int c = ui_random_accent(card_accent);
  lv_obj_t *const controls[] = {step_btns[0], step_btns[1], option_btns[0], option_btns[1], wifi_btn, apply_btn};
  for (lv_obj_t *btn : controls) ui_set_accent(btn, c);
}

// Lays out the live card for setting `id`.
static void populate(int id) {
  cur = id;
  recolor_card();
  const setting_def &d = defs[id];
  lv_label_set_text(title_label, d.title);
  const bool stepper = d.kind == K_PERCENT || d.kind == K_VOLUME || d.kind == K_SONG || d.kind == K_HOUR || d.kind == K_TZ || d.kind == K_LIST;
  for (int k = 0; k < 2; k++) {
    show_hide(step_btns[k], stepper);
    show_hide(option_btns[k], d.kind == K_TOGGLE);
    if (d.kind == K_TOGGLE) ui_button_set_text(option_btns[k], d.options[k]);
  }
  const bool connection = d.kind == K_WIFI || d.kind == K_MQTT;
  show_hide(wifi_ssid_label, connection);
  show_hide(wifi_status_label, connection);
  show_hide(wifi_btn, connection);
  show_hide(value_label, d.kind != K_TOGGLE && !connection);
  if (d.kind != K_LIST) show_hide(apply_btn, false);  // refresh_value() decides for the list
  const bool list = d.kind == K_LIST;
  const bool song = d.kind == K_SONG;  // name wraps onto two lines between "-" and "+"
  lv_obj_set_style_text_font(value_label, list || song ? &font_oswald_30 : &font_oswald_52, 0);
  lv_obj_set_width(value_label, song ? SONG_NAME_W : LV_SIZE_CONTENT);
  if (list) lv_obj_align(value_label, LV_ALIGN_TOP_MID, 0, WIFI_SSID_Y);
  else if (song) lv_obj_align(value_label, LV_ALIGN_CENTER, 0, TITLE_Y);
  else lv_obj_align(value_label, LV_ALIGN_CENTER, 0, ui_digit_center_shift(&font_oswald_52));
  if (d.kind != K_PERCENT) brightness_end_preview();
  if (d.kind != K_VOLUME && d.kind != K_SONG) sound_stop();
  refresh_value();
}

static void on_step(lv_event_t *e) {
  const int dir = lv_event_get_user_data(e) ? 1 : -1;
  const setting_kind kind = defs[cur].kind;
  const int step = kind == K_PERCENT ? PERCENT_STEP : kind == K_VOLUME ? VOLUME_STEP : 1;
  set_value(cur, get_value(cur) + dir * step);  // setters clamp
  refresh_value();
  // The volume and song cards play the alarm song from the first change until the card
  // is left; picking another song starts it from the beginning.
  if (kind == K_VOLUME || kind == K_SONG) {
    sound_set_volume(settings().volume);
    if (kind == K_SONG || !sound_playing()) sound_play(settings().alarm_song, 0);
  }
}

static void on_option(lv_event_t *e) {
  set_value(cur, (int)(intptr_t)lv_event_get_user_data(e));
  refresh_value();
}

// Allocates the two card-sized snapshot buffers the first time they're needed.
static bool ensure_faces(void) {
  if (faces[0] && faces[1]) return true;
  const uint32_t size = lv_snapshot_buf_size_needed(card, LV_IMG_CF_TRUE_COLOR);
  if (size != CARD_W * CARD_H * sizeof(lv_color_t)) return false;  // card must have no extra draw area
  for (int i = 0; i < 2; i++) {
    if (!faces[i]) faces[i] = (lv_color_t *)alloc_large(size);
  }
  return faces[0] && faces[1];
}

static bool snapshot(lv_color_t *buf) {
  lv_obj_update_layout(card);
  lv_img_dsc_t dsc;
  return lv_snapshot_take_to_buf(card, LV_IMG_CF_TRUE_COLOR, &dsc, buf,
                                 CARD_W * CARD_H * sizeof(lv_color_t)) == LV_RES_OK;
}

static void flip_done(void *) {
  flipping = false;
  lv_obj_add_flag(flip_card_obj(flipper), LV_OBJ_FLAG_HIDDEN);
}

// Moves `dir` (+1 next, -1 previous) through the circular list, flipping the card
// downwards for next and upwards for previous. The live card is updated underneath the
// flip card, which covers it until the flip ends.
static void go(int dir) {
  const int next = (cur + dir + S_COUNT) % S_COUNT;
  // While a flip runs the screen shows its target face, so the new flip starts from it.
  const int from = flipping ? last_to : last_to ^ 1;
  const int to = from ^ 1;
  if (!ensure_faces() || (!flipping && !snapshot(faces[from]))) {
    populate(next);  // no memory for the effect: switch without it
    return;
  }
  populate(next);
  if (!snapshot(faces[to])) {
    flip_done(NULL);
    return;
  }
  last_to = to;
  flipping = true;
  lv_obj_clear_flag(flip_card_obj(flipper), LV_OBJ_FLAG_HIDDEN);
  flip_card_flip_images(flipper, faces[from], faces[to], dir < 0, flip_done, NULL);
}

static void on_up(lv_event_t *) {
  go(1);
}

static void on_down(lv_event_t *) {
  go(-1);
}

static void on_configure(lv_event_t *) {
  app_state_post(defs[cur].kind == K_MQTT ? EV_OPEN_MQTT_CONFIG : EV_OPEN_WIFI_CONFIG);
}

// Saves the picked theme and restarts into it.
static void on_apply(lv_event_t *) {
  settings_set_theme(theme_at(pending_theme).id);
  system_restart();
}

static void on_exit(lv_event_t *) {
  app_state_post(EV_EXIT);
}

// A "-"/"+" or option button inset into the card face.
static lv_obj_t *control(lv_coord_t w, lv_coord_t h, const lv_font_t *font, const char *text,
                         lv_event_cb_t cb, void *user) {
  lv_obj_t *btn = ui_button(card, w, h, font, text, cb, user);
  lv_obj_set_style_bg_color(btn, ui_control_color(), 0);  // pressed style still wins
  return btn;
}

static lv_obj_t *create(void) {
  lv_obj_t *scr = ui_screen_create(NULL);
  const lv_coord_t hor = lv_disp_get_hor_res(NULL);
  const lv_coord_t ver = lv_disp_get_ver_res(NULL);
  const lv_coord_t cx = (hor - CARD_W) / 2;
  const lv_coord_t cy = (ver - CARD_H) / 2;

  lv_obj_t *up = ui_arrow_button(scr, ARROW_W, ARROW_H, true, on_up, NULL);
  lv_obj_align(up, LV_ALIGN_TOP_MID, 0, EDGE);
  lv_obj_t *down = ui_arrow_button(scr, ARROW_W, ARROW_H, false, on_down, NULL);
  lv_obj_align(down, LV_ALIGN_BOTTOM_MID, 0, -EDGE);
  frame_btns[0] = up;
  frame_btns[1] = down;

  card = ui_card(scr, cx, cy, CARD_W, CARD_H);

  title_label = lv_label_create(card);
  lv_obj_set_style_text_font(title_label, &font_oswald_30, 0);
  lv_label_set_text(title_label, "");
  lv_obj_align(title_label, LV_ALIGN_TOP_MID, 0, TITLE_Y);

  value_label = lv_label_create(card);
  lv_obj_set_style_text_font(value_label, &font_oswald_52, 0);
  lv_obj_set_style_text_align(value_label, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(value_label, "");
  lv_obj_align(value_label, LV_ALIGN_CENTER, 0, ui_digit_center_shift(&font_oswald_52));

  const lv_coord_t ctrl_y = (CARD_H - STEP_H) / 2;
  step_btns[0] = control(STEP_W, STEP_H, &font_oswald_52, "-", on_step, NULL);
  lv_obj_set_pos(step_btns[0], STEP_MARGIN, ctrl_y);
  step_btns[1] = control(STEP_W, STEP_H, &font_oswald_52, "+", on_step, (void *)1);
  lv_obj_set_pos(step_btns[1], CARD_W - STEP_MARGIN - STEP_W, ctrl_y);

  const lv_coord_t ox = (CARD_W - 2 * OPTION_W - OPTION_GAP) / 2;
  for (int k = 0; k < 2; k++) {
    option_btns[k] = control(OPTION_W, OPTION_H, &font_oswald_30, "", on_option, (void *)(intptr_t)k);
    lv_obj_set_pos(option_btns[k], ox + k * (OPTION_W + OPTION_GAP), (CARD_H - OPTION_H) / 2);
  }

  wifi_ssid_label = lv_label_create(card);
  lv_obj_set_style_text_font(wifi_ssid_label, &font_oswald_30, 0);
  lv_obj_set_style_text_align(wifi_ssid_label, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_width(wifi_ssid_label, CARD_W - 2 * STEP_MARGIN);
  lv_label_set_long_mode(wifi_ssid_label, LV_LABEL_LONG_DOT);
  lv_obj_align(wifi_ssid_label, LV_ALIGN_TOP_MID, 0, WIFI_SSID_Y);
  wifi_status_label = lv_label_create(card);
  lv_obj_set_style_text_font(wifi_status_label, &font_oswald_15, 0);
  lv_obj_align(wifi_status_label, LV_ALIGN_TOP_MID, 0, WIFI_STATUS_Y);
  wifi_btn = control(WIFI_BTN_W, WIFI_BTN_H, &font_oswald_30, "Configure", on_configure, NULL);
  lv_obj_set_pos(wifi_btn, (CARD_W - WIFI_BTN_W) / 2, WIFI_BTN_Y);
  apply_btn = control(WIFI_BTN_W, WIFI_BTN_H, &font_oswald_30, "Apply", on_apply, NULL);
  lv_obj_set_pos(apply_btn, (CARD_W - WIFI_BTN_W) / 2, WIFI_BTN_Y);

  // Created after the card so it draws on top of it.
  flipper = flip_card_create(scr, cx, cy, CARD_W, CARD_H, NULL, 0, true);
  flip_card_set_hinge(flipper, theme_palette_active().flip_style);
  lv_obj_add_flag(flip_card_obj(flipper), LV_OBJ_FLAG_HIDDEN);

  frame_btns[2] = ui_x_button(scr, on_exit);
  return scr;
}

static void enter(const clock_time_t *) {
  // In a theme with accents, the arrows and X get a fresh random colour each visit.
  int prev = -1;
  for (lv_obj_t *btn : frame_btns) ui_set_accent(btn, prev = ui_random_accent(prev));
  pending_theme = theme_index(theme_active().id);  // an unapplied pick is dropped
  cur = S_THEME;  // always opens on the theme card
  populate(cur);
}

static void leave(void) {
  brightness_end_preview();
  sound_stop();
}

// Keeps the WiFi / MQTT card's status (e.g. Connecting -> Connected) current while it's shown.
static void on_time(const clock_time_t *) {
  if ((defs[cur].kind == K_WIFI || defs[cur].kind == K_MQTT) && !flipping) refresh_value();
}

const screen_ops settings_screen = {
  "SETTINGS",
  create,
  enter,
  leave,
  on_time,
};
