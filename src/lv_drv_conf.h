#ifndef LV_DRV_CONF_H
#define LV_DRV_CONF_H

#include "lv_conf.h"

#define USE_MONITOR 0
#define USE_SDL 1
#if USE_SDL
#  define SDL_HOR_RES     480
#  define SDL_VER_RES     320
#  define SDL_ZOOM        1
#  define SDL_DOUBLE_BUFFERED 0
#  define SDL_INCLUDE_PATH    <SDL.h>
#  define SDL_VIRTUAL_MACHINE 0
#  define SDL_DUAL_DISPLAY    0
#endif

#define USE_SDL_GPU 0
#define USE_WAYLAND 0
#define USE_BSD_EVDEV 0
#define USE_EVDEV 0
#define USE_LIBINPUT 0
#define USE_XKB 0
#define USE_FBDEV 0
#define USE_DRM 0
#define USE_MOUSE 0
#define USE_MOUSEWHEEL 0
#define USE_KEYBOARD 0
#define USE_GTK 0
#define USE_X11 0
#define USE_ST7565 0
#define USE_UC1610 0
#define USE_SHARP_MIP 0
#define USE_ILI9341 0
#define USE_GC9A01 0
#define USE_R61581 0
#define USE_SSD1963 0
#define USE_ST7789 0
#define USE_FT5406EE8 0
#define USE_AD_TOUCH 0
#define USE_RA8875 0
#define USE_XPT2046 0
#define USE_FBDEV_TOUCH 0

#endif
