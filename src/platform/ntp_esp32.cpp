// ESP32 NTP backend: the IDF SNTP client, which also sets the system time.
#ifdef ARDUINO

#include <Arduino.h>
#include <esp_sntp.h>
#include <sys/time.h>
#include <atomic>
#include "core/ntp.h"

static std::atomic<bool> synced{false};
static std::atomic<int64_t> synced_ms{0};

// Runs in the lwIP task.
static void on_sync(struct timeval *tv) {
  synced_ms = (int64_t)tv->tv_sec * 1000 + tv->tv_usec / 1000;
  synced = true;
}

void ntp_platform_request(void) {
  synced = false;
  sntp_set_time_sync_notification_cb(on_sync);
  sntp_set_sync_interval(12 * 3600 * 1000UL);  // ntp.cpp schedules the resyncs
  configTime(0, 0, "pool.ntp.org", "time.nist.gov");  // UTC; clock_time applies tz/DST
}

// The system time survives esp_restart(); before any sync it counts from 1970.
bool ntp_platform_system_utc_ms(int64_t *utc_ms) {
  timeval tv;
  if (gettimeofday(&tv, NULL) != 0 || tv.tv_sec < 1700000000) return false;  // before Nov 2023: never set
  *utc_ms = (int64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000;
  return true;
}

bool ntp_platform_poll(int64_t *utc_ms) {
  if (!synced.exchange(false)) return false;
  *utc_ms = synced_ms;
  return true;
}

#endif // ARDUINO
