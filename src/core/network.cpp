#include "network.h"

#include "lvgl.h"
#include "core/log.h"

#define POLL_MS 250

static net_status status = NET_NOT_CONNECTED;

static const char *const status_texts[] = {"Not Connected", "Connecting", "Connected", "Failure"};

static void poll(lv_timer_t *) {
  const net_status s = network_platform_poll();
  if (s == status) return;
  status = s;
  APP_LOG("network: %s", status_texts[s]);
}

void network_init(void) {
  lv_timer_create(poll, POLL_MS, NULL);
}

void network_connect(void) {
  network_platform_connect();
  poll(NULL);
}

net_status network_status(void) {
  return status;
}

const char *network_status_text(net_status s) {
  return status_texts[s];
}
