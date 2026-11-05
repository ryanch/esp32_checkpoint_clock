#pragma once

#include <stdint.h>

// Alarm test mode: every timer choice goes off this many seconds after it's picked, to
// test the alarm without waiting. 0 = off (normal :00/:30 targets).
#ifndef ALARM_TEST_SECONDS
#define ALARM_TEST_SECONDS 0
#endif

// A single countdown to an absolute target time (time_source_now_ms() timebase).
// Remaining time is always computed as target - now, never by decrementing, so
// delays in the UI loop can't make it drift.
void countdown_start(int64_t target_ms);
void countdown_cancel(void);
bool countdown_active(void);
int64_t countdown_remaining_ms(void);  // <= 0 once expired; 0 when inactive

// The next three :00/:30 clock times strictly after `sec_of_day`, as minutes since the
// start of today (may be >= 24*60 when they fall after midnight).
void next_half_hours(long sec_of_day, int out_min[3]);
