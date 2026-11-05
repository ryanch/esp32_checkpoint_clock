#pragma once

#include <stdint.h>

// Speed multiplier for the fake clock. Raise it (e.g. 60) to fast-forward and test
// rollovers and the quarter-hour trigger.
#ifndef CLOCK_DEMO_SPEED
#define CLOCK_DEMO_SPEED 1
#endif

struct clock_time_t {
  int year;  // e.g. 2026
  int mon;   // 1-12
  int mday;  // 1-31
  int wday;  // 0 = Sunday
  int hour;  // 0-23
  int min;   // 0-59
  int sec;   // 0-59
};

// Local time source. Keeps UTC as a base anchored to lv_tick_get(); starts at the build
// time (taken as local time) and is re-anchored by NTP via time_source_set_utc_ms().
// Local time = UTC + the timezone and DST settings, applied on every read.
void time_source_init(void);
clock_time_t time_source_now(void);

// Current local time as milliseconds since 1970-01-01 (local, not UTC). Jumps when NTP
// corrects the clock or the timezone changes; use it for clock-time targets, and
// time_source_uptime_ms() for durations.
int64_t time_source_now_ms(void);

// Sets the current UTC time (ms since 1970-01-01), e.g. after an NTP sync.
void time_source_set_utc_ms(int64_t utc_ms);

// Monotonic milliseconds since time_source_init(); never jumps. Use it for timeouts.
int64_t time_source_uptime_ms(void);
