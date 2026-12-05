#pragma once

#include "core/clock_time.h"

// The wake alarm: a set time of day on chosen weekdays, kept in settings(). Unlike the
// countdown (core/countdown.h) it can go off from any screen.

// Call once per second. True when the clock has just entered the alarm's minute on an
// enabled day. Changing the alarm to the current minute doesn't count, nor does the
// first call after boot, and a clock stepped backwards can't fire the same minute twice.
bool wake_alarm_due(const clock_time_t *now);
