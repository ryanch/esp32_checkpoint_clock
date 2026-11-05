#pragma once

#include "screens/screen.h"

// WiFi configuration: SSID and password fields with an on-screen keyboard. Save stores
// the credentials and starts a connection; Cancel discards the edits. Both return to
// Settings. Plain LVGL default-theme widgets, not the flip-clock look.
extern const screen_ops wifi_config_screen;
