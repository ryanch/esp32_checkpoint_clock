// Desktop (SDL2) entry point: runs the same LVGL UI in a 480x320 window.
#ifndef ARDUINO

#include <stdlib.h>
#include <unistd.h>
#include "lvgl.h"
#include "sdl/sdl.h"
#include "app.h"
#include "core/display.h"
#include "core/log.h"
#include "core/system.h"

// No backlight on the desktop: just log the requested level.
void display_set_brightness(uint8_t pct) {
  APP_LOG("brightness: %d%%", pct);
}

static char **program_argv;

// Re-executes the program in place; the environment (and so the saved theme) carries over.
void system_restart(void) {
  APP_LOG("restarting");
  fflush(stdout);
  execv(program_argv[0], program_argv);
  APP_LOG("restart failed");
  exit(1);
}

#define screenWidth 480
#define screenHeight 320

static lv_disp_draw_buf_t draw_buf;
static lv_color_t buf[screenWidth * 10];

int main(int, char **argv) {
  program_argv = argv;
  lv_init();
  sdl_init();

  lv_disp_draw_buf_init(&draw_buf, buf, NULL, screenWidth * 10);

  static lv_disp_drv_t disp_drv;
  lv_disp_drv_init(&disp_drv);
  disp_drv.hor_res = screenWidth;
  disp_drv.ver_res = screenHeight;
  disp_drv.flush_cb = sdl_display_flush;
  disp_drv.draw_buf = &draw_buf;
  lv_disp_drv_register(&disp_drv);

  // Mouse emulates the touch screen
  static lv_indev_drv_t indev_drv;
  lv_indev_drv_init(&indev_drv);
  indev_drv.type = LV_INDEV_TYPE_POINTER;
  indev_drv.read_cb = sdl_mouse_read;
  lv_indev_drv_register(&indev_drv);

  app_init();

  while (true) {
    lv_timer_handler();
    usleep(5000);
  }
  return 0;
}

#endif // ARDUINO
