#pragma once

#include <stddef.h>

// Hour as shown to the user: 1-12 in 12-hour mode, 0-23 in 24-hour mode.
int display_hour(int hour);

// Formats hours:minutes per the 12/24-hour setting: "4:30" or "16:30".
// `hour` may be >= 24 (wraps to the next day).
void format_hm(int hour, int min, char *buf, size_t size);

// Formats a clock time for display, with " AM" / " PM" in 12-hour mode: "9:41 PM" or "21:41".
void format_clock(int hour, int min, char *buf, size_t size);
