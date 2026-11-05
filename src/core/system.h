#pragma once

// Hardware hook, implemented by each platform's entry point (main.cpp / main_sdl.cpp).
// Restarts the device (the desktop build re-executes itself); does not return.
void system_restart(void);
