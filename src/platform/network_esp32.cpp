// ESP32 network backend: WiFi station mode with the saved credentials.
#ifdef ARDUINO

#include <Arduino.h>
#include <WiFi.h>
#include "core/network.h"
#include "core/settings.h"

#define CONNECT_TIMEOUT_MS 20000
#define RETRY_INTERVAL_MS 30000

static net_status status = NET_NOT_CONNECTED;
static uint32_t connect_started;
static uint32_t retry_from;  // when we last failed or dropped; retries count from here

void network_platform_connect(void) {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  const char *ssid = settings().wifi_ssid;
  if (!ssid[0]) {
    status = NET_NOT_CONNECTED;
    return;
  }
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid, settings_wifi_password());
  connect_started = millis();
  status = NET_CONNECTING;
}

net_status network_platform_poll(void) {
  const wl_status_t wl = WiFi.status();
  switch (status) {
    case NET_CONNECTING:
      if (wl == WL_CONNECTED) status = NET_CONNECTED;
      else if (wl == WL_CONNECT_FAILED || wl == WL_NO_SSID_AVAIL ||
               millis() - connect_started >= CONNECT_TIMEOUT_MS) {
        WiFi.disconnect();
        status = NET_FAILURE;
        retry_from = millis();
      }
      break;
    case NET_CONNECTED:
      if (wl != WL_CONNECTED) {  // dropped; auto-reconnect runs
        status = NET_NOT_CONNECTED;
        retry_from = millis();
      }
      break;
    case NET_NOT_CONNECTED:
      if (wl == WL_CONNECTED) status = NET_CONNECTED;  // auto-reconnect succeeded
      else if (settings().wifi_ssid[0] && millis() - retry_from >= RETRY_INTERVAL_MS)
        network_platform_connect();  // auto-reconnect didn't recover; start over
      break;
    case NET_FAILURE:
      if (millis() - retry_from >= RETRY_INTERVAL_MS) network_platform_connect();
      break;
  }
  return status;
}

#endif // ARDUINO
