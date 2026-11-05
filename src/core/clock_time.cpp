#include "clock_time.h"

#include <string.h>
#include "lvgl.h"
#include "core/ntp.h"
#include "core/settings.h"

static int64_t base_utc_ms;     // UTC at uptime `base_uptime_ms`
static int64_t base_uptime_ms;
static int64_t elapsed_ms;      // accumulated, survives lv_tick wrap
static uint32_t last_tick;

// Local time minus UTC, from the timezone and DST settings.
static int64_t local_offset_ms(void) {
  const app_settings &s = settings();
  return (int64_t)(s.tz_offset + (s.dst ? 1 : 0)) * 3600 * 1000;
}

// Days since 1970-01-01 for a proleptic Gregorian date (Howard Hinnant's algorithm).
static int64_t days_from_civil(int y, int m, int d) {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const int yoe = (int)(y - era * 400);
  const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

static void civil_from_days(int64_t z, int *y, int *m, int *d) {
  z += 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const int doe = (int)(z - era * 146097);
  const int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int mp = (5 * doy + 2) / 153;
  *d = doy - (153 * mp + 2) / 5 + 1;
  *m = mp + (mp < 10 ? 3 : -9);
  *y = (int)(yoe + era * 400) + (*m <= 2);
}

// Parse the compiler's __DATE__ ("Oct  1 2026") and __TIME__ ("20:36:05").
static int64_t build_epoch_s(void) {
  static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
  const char *date = __DATE__;
  const char *time = __TIME__;
  char mon_str[4] = {date[0], date[1], date[2], 0};
  int mon = (int)((strstr(months, mon_str) - months) / 3) + 1;
  int day = (date[4] == ' ' ? 0 : date[4] - '0') * 10 + (date[5] - '0');
  int year = (date[7] - '0') * 1000 + (date[8] - '0') * 100 + (date[9] - '0') * 10 + (date[10] - '0');
  int hh = (time[0] - '0') * 10 + (time[1] - '0');
  int mm = (time[3] - '0') * 10 + (time[4] - '0');
  int ss = (time[6] - '0') * 10 + (time[7] - '0');
  return days_from_civil(year, mon, day) * 86400 + hh * 3600 + mm * 60 + ss;
}

void time_source_init(void) {
  elapsed_ms = 0;
  last_tick = lv_tick_get();
  base_uptime_ms = 0;
  // Keeps the time across a restart (e.g. applying a theme) until NTP syncs again.
  int64_t system_ms;
  const int64_t build_ms = build_epoch_s() * 1000 - local_offset_ms();
  base_utc_ms = ntp_platform_system_utc_ms(&system_ms) && system_ms > build_ms ? system_ms : build_ms;
}

int64_t time_source_uptime_ms(void) {
  uint32_t now = lv_tick_get();
  elapsed_ms += (uint32_t)(now - last_tick);  // unsigned diff handles wrap
  last_tick = now;
  return elapsed_ms;
}

void time_source_set_utc_ms(int64_t utc_ms) {
  base_uptime_ms = time_source_uptime_ms();
  base_utc_ms = utc_ms;
}

int64_t time_source_now_ms(void) {
  const int64_t utc = base_utc_ms + (time_source_uptime_ms() - base_uptime_ms) * CLOCK_DEMO_SPEED;
  return utc + local_offset_ms();
}

clock_time_t time_source_now(void) {
  int64_t t = time_source_now_ms() / 1000;
  int64_t days = t / 86400;
  int secs = (int)(t % 86400);

  clock_time_t ct;
  civil_from_days(days, &ct.year, &ct.mon, &ct.mday);
  ct.wday = (int)((days + 4) % 7);  // 1970-01-01 was a Thursday
  ct.hour = secs / 3600;
  ct.min = secs / 60 % 60;
  ct.sec = secs % 60;
  return ct;
}
