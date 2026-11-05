#pragma once

#include <stdint.h>
#include "core/clock_time.h"

// Applies Day Bright or Night Bright to the backlight depending on the time of day.
// Only touches the hardware when the level changes. Called every second.
void brightness_update(const clock_time_t *now);

// Shows `pct` on the backlight right away (e.g. while a brightness setting is being
// edited), overriding brightness_update() until brightness_end_preview().
void brightness_preview(uint8_t pct);

// Ends a preview and restores the level for the current time of day.
void brightness_end_preview(void);
