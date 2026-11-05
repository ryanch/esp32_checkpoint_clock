#pragma once

#include <stdint.h>

// NTP time sync. Syncs once the network is up after startup, then every 12 hours,
// and sets the clock with time_source_set_utc_ms(). A failed attempt (no network, or
// no NTP reply) is retried at the next scheduled sync; the clock keeps running from
// its last known time meanwhile.
void ntp_init(void);

// Platform implementation (src/platform/ntp_*.cpp), called from ntp.cpp on the LVGL
// thread. request() starts a non-blocking sync; poll() returns true once with the UTC
// time (ms since 1970-01-01) when it has finished.
void ntp_platform_request(void);
bool ntp_platform_poll(int64_t *utc_ms);

// The platform's own clock, if it holds a real time (e.g. set by an earlier NTP sync
// that survived a software restart on the ESP32). Returns false if it isn't set.
bool ntp_platform_system_utc_ms(int64_t *utc_ms);
