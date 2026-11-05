#pragma once

#include "lvgl.h"
#include "core/clock_time.h"

// Interface every screen implements. The state machine owns one per app_state.
struct screen_ops {
  const char *name;
  lv_obj_t *(*create)(void);                 // build the LVGL screen object (called once, lazily)
  void (*enter)(const clock_time_t *now);    // screen is about to become active
  void (*leave)(void);                       // screen is being replaced
  void (*on_time)(const clock_time_t *now);  // called once per second while active
};
