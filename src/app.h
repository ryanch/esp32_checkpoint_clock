#pragma once

// Hardware-independent app entry point, shared by the ESP32 and SDL2 builds.
// Call after lv_init() and display/input registration.
void app_init(void);
