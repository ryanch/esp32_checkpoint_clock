#include "time_format.h"

#include <stdio.h>
#include "core/settings.h"

int display_hour(int hour) {
  hour %= 24;
  if (settings().use_24h) return hour;
  hour %= 12;
  return hour == 0 ? 12 : hour;
}

void format_hm(int hour, int min, char *buf, size_t size) {
  snprintf(buf, size, settings().use_24h ? "%02d:%02d" : "%d:%02d", display_hour(hour), min);
}
