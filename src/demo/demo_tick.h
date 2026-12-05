// The demo recorder's virtual millisecond clock, used as LVGL's tick (see lv_conf.h).
// It only moves when the recorder steps it, so every frame is exact however long it
// takes to render. Plain C: LVGL includes it.
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

uint32_t demo_tick_ms(void);

#ifdef __cplusplus
}
#endif
