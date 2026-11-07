#include "mqtt.h"

#include <string.h>
#include "lvgl.h"
#include "core/log.h"
#include "core/network.h"
#include "core/notifications.h"

#define POLL_MS 200
#define MAX_PER_POLL 4  // a burst is spread over several ticks rather than one long one

static mqtt_status status = MQTT_NOT_CONFIGURED;
static bool started;  // the platform client has been given the current settings
static uint32_t dropped_logged;

static const char *const status_texts[] = {
  "Not configured", "Waiting for WiFi", "Connecting", "Connected", "Login failed", "Error",
};

static void fill_config(mqtt_config *c) {
  const app_settings &s = settings();
  memset(c, 0, sizeof *c);
  strncpy(c->host, s.mqtt_host, sizeof c->host - 1);
  c->port = s.mqtt_port;
  strncpy(c->topic, s.mqtt_topic, sizeof c->topic - 1);
  strncpy(c->user, s.mqtt_user, sizeof c->user - 1);
  strncpy(c->pass, settings_mqtt_password(), sizeof c->pass - 1);
}

static void start(void) {
  mqtt_config c;
  fill_config(&c);
  mqtt_platform_start(&c);
  started = c.host[0] != 0;
}

static void poll(lv_timer_t *) {
  char buf[MQTT_PAYLOAD_MAX];
  size_t len;
  for (int i = 0; i < MAX_PER_POLL && mqtt_platform_receive(buf, sizeof buf, &len); i++) {
    notifications_add_payload(buf, len);
  }
  const uint32_t dropped = mqtt_platform_dropped();
  if (dropped != dropped_logged) {
    APP_LOG("mqtt: %u message(s) dropped, queue full", (unsigned)(dropped - dropped_logged));
    dropped_logged = dropped;
  }

  // The client is started once the network first comes up; after that it reconnects by
  // itself across WiFi drops.
  mqtt_status s;
  if (!settings().mqtt_host[0]) s = MQTT_NOT_CONFIGURED;
  else if (!started && network_status() != NET_CONNECTED) s = MQTT_WAITING_NETWORK;
  else {
    if (!started) start();
    s = mqtt_platform_status();
  }
  if (s == status) return;
  status = s;
  APP_LOG("mqtt: %s", status_texts[s]);
}

void mqtt_init(void) {
  mqtt_platform_init();
  lv_timer_create(poll, POLL_MS, NULL);
}

void mqtt_reconfigure(void) {
  // Not started yet: the poll starts it with the new settings when the network is up.
  if (started) start();
}

mqtt_status mqtt_get_status(void) {
  return status;
}

const char *mqtt_status_text(mqtt_status s) {
  return status_texts[s];
}
