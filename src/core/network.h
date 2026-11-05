#pragma once

// Network connection (WiFi on the ESP32, the host's network on the desktop). The
// credentials come from the settings module. Status changes are picked up by a poll
// timer on the LVGL thread, so network_status() is safe to call from UI code.
enum net_status { NET_NOT_CONNECTED, NET_CONNECTING, NET_CONNECTED, NET_FAILURE };

// Starts the status poll timer. Call once, after settings_load().
void network_init(void);

// (Re)connects with the saved credentials; the status becomes NET_CONNECTING and
// later NET_CONNECTED or NET_FAILURE. Never blocks.
void network_connect(void);

net_status network_status(void);

// "Connected", "Not Connected", "Connecting" or "Failure".
const char *network_status_text(net_status status);

// Platform implementation (src/platform/network_*.cpp), called from network.cpp.
void network_platform_connect(void);
net_status network_platform_poll(void);  // current status; called every poll tick
