// Headless desktop entry point that records the UI for the demo GIF: runs the app on a
// virtual clock from a chosen time, plays scripted notifications and taps, and writes
// one PPM image per frame. Driven by the scripts in tools/demo/.
//
//   program --out DIR --start HH:MM:SS --duration S [--date YYYY-MM-DD] [--warmup S]
//           [--fps N] [--notify "T PAYLOAD"]... [--tap "T X Y"]... [--key "T LABEL"]...
//
// --key taps the on-screen keyboard button with that label (e.g. "q", "ABC", "1#").
// Each tap is logged with where it landed. T is in seconds from the first recorded frame. The theme is picked with
// CHECKPOINT_THEME, as in the other desktop build.
#if !defined(ARDUINO) && defined(DEMO_RECORD)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <string>
#include <vector>
#include "lvgl.h"
#include "app.h"
#include "core/clock_time.h"
#include "core/display.h"
#include "core/log.h"
#include "core/network.h"
#include "core/notifications.h"
#include "core/ntp.h"
#include "core/settings.h"
#include "core/system.h"
#include "demo/demo_tick.h"

#define SCREEN_W 480
#define SCREEN_H 320
#define STEP_MS 5       // how far the virtual clock moves between LVGL timer runs
#define TAP_MS 150      // how long a scripted tap holds the screen
#define WIFI_JOIN_MS 5000  // how long the pretend WiFi takes to connect

static uint32_t tick_ms;

uint32_t demo_tick_ms(void) {
  return tick_ms;
}

// Hardware hooks.
void display_set_brightness(uint8_t) {}

void system_restart(void) {
  APP_LOG("demo: unexpected restart");
  exit(1);
}

// No NTP and no host clock: the recorder alone decides what time it is.
void ntp_platform_request(void) {}
bool ntp_platform_poll(int64_t *) { return false; }

// The time at startup, which the themes seed their random motion from. A fixed one (later
// than any build time, so it's the one used) makes every build record the same frames.
bool ntp_platform_system_utc_ms(int64_t *utc_ms) {
  *utc_ms = 4000000000000LL;  // in 2096
  return true;
}

// Pretend WiFi, behaving like the device's when the network is there: no real lookups, so
// every run is the same.
static net_status wifi = NET_NOT_CONNECTED;
static uint32_t wifi_started;

void network_platform_connect(void) {
  wifi = settings().wifi_ssid[0] ? NET_CONNECTING : NET_NOT_CONNECTED;
  wifi_started = tick_ms;
}

net_status network_platform_poll(void) {
  if (wifi == NET_CONNECTING && tick_ms - wifi_started >= WIFI_JOIN_MS) wifi = NET_CONNECTED;
  return wifi;
}

struct notify_step {
  int64_t at_ms;
  std::string payload;
  bool done;
};
struct tap_step {
  int64_t at_ms;
  int x, y;
  std::string key;  // keyboard button to aim at, looked up when the tap is due
  bool started;
};

static std::vector<notify_step> notifies;
static std::vector<tap_step> taps;
static int64_t rec_ms = -1;  // time since the first recorded frame; negative while warming up

static lv_color_t frame[SCREEN_W * SCREEN_H];
static lv_color_t draw_pixels[SCREEN_W * 10];
static lv_disp_draw_buf_t draw_buf;

static void flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *pixels) {
  const int w = lv_area_get_width(area);
  for (int y = area->y1; y <= area->y2; y++, pixels += w) {
    memcpy(&frame[y * SCREEN_W + area->x1], pixels, w * sizeof(lv_color_t));
  }
  lv_disp_flush_ready(drv);
}

static void read_touch(lv_indev_drv_t *, lv_indev_data_t *data) {
  static lv_point_t last = {0, 0};
  data->state = LV_INDEV_STATE_RELEASED;
  for (const tap_step &t : taps) {
    if (t.started && rec_ms < t.at_ms + TAP_MS) {
      last.x = (lv_coord_t)t.x;
      last.y = (lv_coord_t)t.y;
      data->state = LV_INDEV_STATE_PRESSED;
    }
  }
  data->point = last;
}

// The centre of the button labelled `label` on the active screen's keyboard.
static bool find_key(const char *label, int *x, int *y) {
  lv_obj_t *scr = lv_scr_act();
  for (uint32_t c = 0; c < lv_obj_get_child_cnt(scr); c++) {
    lv_obj_t *kb = lv_obj_get_child(scr, c);
    if (!lv_obj_check_type(kb, &lv_keyboard_class)) continue;
    const lv_btnmatrix_t *m = (const lv_btnmatrix_t *)kb;
    for (uint16_t i = 0; i < m->btn_cnt; i++) {
      const char *text = lv_btnmatrix_get_btn_text(kb, i);
      if (!text || strcmp(text, label) != 0) continue;
      const lv_area_t &a = m->button_areas[i];  // relative to the keyboard
      *x = kb->coords.x1 + (a.x1 + a.x2) / 2;
      *y = kb->coords.y1 + (a.y1 + a.y2) / 2;
      return true;
    }
  }
  return false;
}

static void start_taps(void) {
  for (tap_step &t : taps) {
    if (t.started || rec_ms < t.at_ms) continue;
    t.started = true;
    if (!t.key.empty() && !find_key(t.key.c_str(), &t.x, &t.y)) {
      APP_LOG("demo: no key \"%s\" on screen at %.2f s", t.key.c_str(), t.at_ms / 1000.0);
      exit(1);
    }
    APP_LOG("demo: tap %.2f %d %d %s", t.at_ms / 1000.0, t.x, t.y, t.key.empty() ? "screen" : "key");
  }
}

static void step(void) {
  tick_ms += STEP_MS;
  if (rec_ms >= 0) rec_ms += STEP_MS;
  for (notify_step &n : notifies) {
    if (!n.done && rec_ms >= n.at_ms) {
      n.done = true;
      notifications_add_payload(n.payload.c_str(), n.payload.size());
    }
  }
  start_taps();
  lv_timer_handler();
}

static bool write_ppm(const char *dir, int index) {
  char path[1024];
  snprintf(path, sizeof path, "%s/frame_%05d.ppm", dir, index);
  FILE *f = fopen(path, "wb");
  if (!f) return false;
  fprintf(f, "P6\n%d %d\n255\n", SCREEN_W, SCREEN_H);
  static uint8_t rgb[SCREEN_W * SCREEN_H * 3];
  for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
    lv_color32_t c;
    c.full = lv_color_to32(frame[i]);
    rgb[3 * i] = c.ch.red;
    rgb[3 * i + 1] = c.ch.green;
    rgb[3 * i + 2] = c.ch.blue;
  }
  const bool ok = fwrite(rgb, 1, sizeof rgb, f) == sizeof rgb;
  return fclose(f) == 0 && ok;
}

static void usage(const char *problem) {
  fprintf(stderr, "demo: %s\n", problem);
  exit(2);
}

int main(int argc, char **argv) {
  const char *out = NULL, *date = "2026-10-14", *start = NULL;
  double duration = 0, warmup = 60;
  int fps = 20;
  for (int i = 1; i + 1 < argc; i += 2) {
    const char *key = argv[i], *value = argv[i + 1];
    if (!strcmp(key, "--out")) out = value;
    else if (!strcmp(key, "--date")) date = value;
    else if (!strcmp(key, "--start")) start = value;
    else if (!strcmp(key, "--duration")) duration = atof(value);
    else if (!strcmp(key, "--warmup")) warmup = atof(value);
    else if (!strcmp(key, "--fps")) fps = atoi(value);
    else if (!strcmp(key, "--notify")) {
      double at;
      int used = 0;
      if (sscanf(value, "%lf %n", &at, &used) != 1 || !used) usage("bad --notify");
      notifies.push_back({(int64_t)(at * 1000), value + used, false});
    } else if (!strcmp(key, "--tap")) {
      double at;
      int x, y;
      if (sscanf(value, "%lf %d %d", &at, &x, &y) != 3) usage("bad --tap");
      taps.push_back({(int64_t)(at * 1000), x, y, "", false});
    } else if (!strcmp(key, "--key")) {
      double at;
      int used = 0;
      if (sscanf(value, "%lf %n", &at, &used) != 1 || !used) usage("bad --key");
      taps.push_back({(int64_t)(at * 1000), 0, 0, value + used, false});
    } else usage("unknown argument");
  }
  tm when = {};
  if (!out || !start || duration <= 0 || fps <= 0 || argc % 2 != 1) usage("need --out, --start and --duration");
  if (sscanf(date, "%d-%d-%d", &when.tm_year, &when.tm_mon, &when.tm_mday) != 3) usage("bad --date");
  if (sscanf(start, "%d:%d:%d", &when.tm_hour, &when.tm_min, &when.tm_sec) != 3) usage("bad --start");
  when.tm_year -= 1900;
  when.tm_mon -= 1;

  lv_init();
  lv_disp_draw_buf_init(&draw_buf, draw_pixels, NULL, SCREEN_W * 10);
  static lv_disp_drv_t disp_drv;
  lv_disp_drv_init(&disp_drv);
  disp_drv.hor_res = SCREEN_W;
  disp_drv.ver_res = SCREEN_H;
  disp_drv.flush_cb = flush;
  disp_drv.draw_buf = &draw_buf;
  lv_disp_drv_register(&disp_drv);
  static lv_indev_drv_t indev_drv;
  lv_indev_drv_init(&indev_drv);
  indev_drv.type = LV_INDEV_TYPE_POINTER;
  indev_drv.read_cb = read_touch;
  lv_indev_drv_register(&indev_drv);

  app_init();
  // The desktop settings' timezone is UTC, so local time is set directly. The warm-up
  // gives the face time to animate from its startup time to this one.
  const int64_t warmup_ms = (int64_t)(warmup * 1000);
  time_source_set_utc_ms((int64_t)timegm(&when) * 1000 - warmup_ms);
  for (int64_t t = 0; t < warmup_ms; t += STEP_MS) step();

  rec_ms = 0;
  const int frames = (int)(duration * fps + 0.5);
  for (int i = 0; i < frames; i++) {
    while (rec_ms < (int64_t)i * 1000 / fps) step();
    lv_refr_now(NULL);
    if (!write_ppm(out, i)) usage("cannot write a frame");
  }
  APP_LOG("demo: wrote %d frames to %s", frames, out);
  return 0;
}

#endif
