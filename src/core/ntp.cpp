#include "ntp.h"

#include "lvgl.h"
#include "core/clock_time.h"
#include "core/log.h"
#include "core/network.h"

#define TICK_MS 1000
#define SYNC_INTERVAL_MS (12 * 3600 * 1000LL)
#define REQUEST_TIMEOUT_MS (30 * 1000LL)

static bool due = true;           // a sync should happen now
static int64_t next_due_ms;       // uptime of the next scheduled sync
static bool requesting;
static int64_t request_started_ms;
static bool reconnect_tried;      // network_connect() already called for this sync
static bool synced_once;
static net_status last_net = NET_NOT_CONNECTED;

static void schedule_next(int64_t now) {
  due = false;
  reconnect_tried = false;
  next_due_ms = now + SYNC_INTERVAL_MS;
}

static void tick(lv_timer_t *) {
  const int64_t now = time_source_uptime_ms();
  const net_status net = network_status();
  // Never synced yet (startup attempt failed): sync as soon as the network comes up,
  // e.g. after new credentials are saved, instead of waiting 12 hours.
  if (net == NET_CONNECTED && last_net != NET_CONNECTED && !synced_once && !requesting) due = true;
  last_net = net;
  if (!due && !requesting && now >= next_due_ms) due = true;

  if (requesting) {
    int64_t utc_ms;
    if (ntp_platform_poll(&utc_ms)) {
      requesting = false;
      synced_once = true;
      time_source_set_utc_ms(utc_ms);
      APP_LOG("ntp: synced, utc %lld s", (long long)(utc_ms / 1000));
      schedule_next(now);
    } else if (now - request_started_ms >= REQUEST_TIMEOUT_MS) {
      requesting = false;
      APP_LOG("ntp: no reply, retrying in 12 h");
      schedule_next(now);
    }
    return;
  }
  if (!due) return;

  switch (net) {
    case NET_CONNECTED:
      ntp_platform_request();
      requesting = true;
      request_started_ms = now;
      break;
    case NET_CONNECTING:
      break;  // wait for the result
    default:
      if (!reconnect_tried) {
        reconnect_tried = true;
        network_connect();
      } else {
        APP_LOG("ntp: network unavailable, retrying in 12 h");
        schedule_next(now);
      }
      break;
  }
}

void ntp_init(void) {
  reconnect_tried = true;  // app_init() has just started the first connection
  lv_timer_create(tick, TICK_MS, NULL);
}
