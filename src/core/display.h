#pragma once

#include <stdint.h>

// Hardware hook, implemented by each platform's entry point (main.cpp / main_sdl.cpp).
// Sets the backlight to `pct` percent (0-100).
void display_set_brightness(uint8_t pct);
