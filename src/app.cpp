#include "app.h"

#include "lvgl.h"
#include "core/app_state.h"
#include "core/audio.h"
#include "core/brightness.h"
#include "core/clock_time.h"
#include "core/mqtt.h"
#include "core/network.h"
#include "core/notifications.h"
#include "core/ntp.h"
#include "core/settings.h"
#include "core/sound.h"
#include "themes/theme.h"

// Polls the time source: forwards each new second to the state machine and lets it
// check timers/timeouts on every tick.
static void app_tick(lv_timer_t *) {
  static int last_sec = -1;
  clock_time_t now = time_source_now();
  if (now.sec != last_sec) {
    last_sec = now.sec;
    brightness_update(&now);
    app_state_on_time(&now);
  }
  app_state_poll();
}

void app_init(void) {
  settings_load();
  theme_init(settings().theme);
  sound_init();
  audio_start();
  time_source_init();
  network_init();
  network_connect();
  ntp_init();
  notifications_init();
  mqtt_init();
  clock_time_t now = time_source_now();
  brightness_update(&now);
  app_state_init(&now);
  lv_timer_create(app_tick, 50, NULL);
}
