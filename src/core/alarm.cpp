#include "alarm.h"

#include <stdint.h>
#include "core/settings.h"

bool wake_alarm_due(const clock_time_t *now) {
  static int64_t prev = -1, fired = -1;
  // Identifies one minute of one date.
  const int64_t minute = (((now->year * 100LL + now->mon) * 100 + now->mday) * 100 + now->hour) * 100 + now->min;
  const bool entered = prev >= 0 && minute != prev;
  prev = minute;
  if (!entered || minute == fired) return false;

  const app_settings &s = settings();
  if (!s.alarm_on || !(s.alarm_days & (1 << now->wday))) return false;
  if (now->hour != s.alarm_hour || now->min != s.alarm_min) return false;
  fired = minute;
  return true;
}
