#pragma once

#include "themes/cheese/cheese_clock.h"
#include "themes/theme.h"

// Cheese Chase: a cat-and-mouse maze game. Clock, calendar and timer are spelled out in
// cheese in a maze of brick walls, eaten away and refilled by a mouse as they change,
// with cats after it; the shared screens are brick red.
extern const theme cheese_theme;

extern const screen_ops cheese_clock_screen;
extern const screen_ops cheese_calendar_screen;
extern const timer_screen_ops cheese_timer_screen;

// The clock's maze (HH MM in a row), shared with the timer's MM SS.
extern const cheese_layout cheese_clock_layout;
