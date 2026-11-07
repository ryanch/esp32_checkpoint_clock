#pragma once

#include <stddef.h>
#include <stdint.h>
#include "core/settings.h"

// MQTT subscription for notifications. Broker, topic and login come from the settings;
// each message received on the topic becomes a notification (core/notifications.h).
//
// Threading: the platform client runs on its own task and only copies incoming payloads
// into a queue. A poll timer on the LVGL thread drains that queue (never waiting) and
// starts the client once the network is up, so nothing here blocks the UI.
enum mqtt_status {
  MQTT_NOT_CONFIGURED,   // no broker host saved
  MQTT_WAITING_NETWORK,  // host saved, waiting for WiFi
  MQTT_CONNECTING,
  MQTT_CONNECTED,
  MQTT_LOGIN_FAILED,     // broker refused the username / password
  MQTT_ERROR,            // other failure; the client keeps retrying
};

#define MQTT_PAYLOAD_MAX 256  // longer payloads are truncated (notifications keep 100 chars)

// Starts the poll timer. Call once, after settings_load(), network_init() and
// notifications_init().
void mqtt_init(void);

// Applies changed broker settings: restarts the client (in the background) or stops it
// if the host was cleared. Never blocks.
void mqtt_reconfigure(void);

mqtt_status mqtt_get_status(void);
const char *mqtt_status_text(mqtt_status status);

// Platform implementation (src/platform/mqtt_*.cpp). All called on the LVGL thread.
struct mqtt_config {
  char host[MQTT_HOST_MAX + 1];
  uint16_t port;
  char topic[MQTT_TOPIC_MAX + 1];
  char user[MQTT_USER_MAX + 1];
  char pass[MQTT_PASS_MAX + 1];
};
void mqtt_platform_init(void);
// (Re)starts the client with `cfg`, or stops it if cfg->host is empty. Returns at once;
// the restart happens in the background and the newest config wins.
void mqtt_platform_start(const mqtt_config *cfg);
mqtt_status mqtt_platform_status(void);
// Takes the next received payload (not NUL-terminated) without waiting; false if none.
bool mqtt_platform_receive(char *buf, size_t size, size_t *len);
uint32_t mqtt_platform_dropped(void);  // payloads lost to a full queue, since boot
