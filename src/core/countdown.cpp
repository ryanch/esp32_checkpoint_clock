#include "countdown.h"

#include "core/clock_time.h"

static bool active;
static int64_t target;

void countdown_start(int64_t target_ms) {
  target = target_ms;
  active = true;
}

void countdown_cancel(void) {
  active = false;
}

bool countdown_active(void) {
  return active;
}

int64_t countdown_remaining_ms(void) {
  return active ? target - time_source_now_ms() : 0;
}

void next_half_hours(long sec_of_day, int out_min[3]) {
  // At minute resolution: 4:15 -> 4:30, 5:00 -> 5:30, 5:30 -> 6:00.
  int first = (int)(sec_of_day / 60 / 30 + 1) * 30;
  for (int i = 0; i < 3; i++) out_min[i] = first + 30 * i;
}
