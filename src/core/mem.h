#pragma once

#include <stdlib.h>

#ifdef ARDUINO
#include <esp_heap_caps.h>
#endif

// Allocates a large buffer (pixels, the notification store, the LVGL heap), preferring
// PSRAM on the ESP32. Free with free(). Plain C: lv_conf.h uses it for the LVGL heap.
static inline void *alloc_large(size_t size) {
#ifdef ARDUINO
  void *p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (p) return p;
#endif
  return malloc(size);
}
