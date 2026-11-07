// Desktop MQTT backend: no broker. Each line typed on stdin (or piped in) arrives as an
// MQTT message, e.g. `1 Sam: Are we still on for dinner at 7?`. Read with a zero-timeout
// poll() on the LVGL thread, so there are no extra threads and stdin is left blocking
// (making it non-blocking would leak into the shell after exit).
//
// NOTIFY_DEMO=1 in the environment seeds a few back-dated notifications at startup.
#ifndef ARDUINO

#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "core/clock_time.h"
#include "core/log.h"
#include "core/mqtt.h"
#include "core/notifications.h"

#define ACC_SIZE 4096

static char acc[ACC_SIZE];  // bytes read but not yet split into lines
static size_t acc_len;
static bool stdin_closed;

static void seed_demo(void) {
  struct demo { long age_s; const char *payload; };
  static const demo demos[] = {  // oldest first, so the newest ends up on top
    {26 * 3600, "9 Rain expected after 4 PM today"},
    {5 * 3600, "8[o] Smoke detector battery is low"},
    {3 * 3600 + 60, "0 Front door opened"},
    {65 * 60, "2 Your package has shipped and arrives Thursday"},
    {14 * 60, "3 Standup moved to 10:30 tomorrow morning"},
    {2 * 60 + 5, "1 Sam: Are we still on for dinner at 7?"},
    {40 * 60, "4[0](23) 23 packages at front door"},
    {9 * 60, "8[1y] Garage sensor battery is low"},
    {30, "0[2g](!) Print complete"},
  };
  const int64_t now = time_source_uptime_ms();
  for (const demo &d : demos) notifications_add_payload_at(d.payload, strlen(d.payload), now - d.age_s * 1000LL);
}

void mqtt_platform_init(void) {
  APP_LOG("mqtt: desktop build; type messages on stdin, e.g. \"1 Hello\"");
  if (getenv("NOTIFY_DEMO")) seed_demo();
}

void mqtt_platform_start(const mqtt_config *cfg) {
  if (cfg->host[0]) APP_LOG("mqtt: desktop build reads stdin (broker %s:%u not used)", cfg->host, cfg->port);
}

mqtt_status mqtt_platform_status(void) {
  return MQTT_CONNECTED;
}

static void read_stdin(void) {
  if (stdin_closed || acc_len == ACC_SIZE) return;
  // Run in the background of a terminal (`program &`), reading it would stop the process (SIGTTIN).
  if (isatty(STDIN_FILENO) && tcgetpgrp(STDIN_FILENO) != getpgrp()) return;
  pollfd p = {STDIN_FILENO, POLLIN, 0};
  if (::poll(&p, 1, 0) <= 0 || !(p.revents & (POLLIN | POLLHUP))) return;
  const ssize_t n = read(STDIN_FILENO, acc + acc_len, ACC_SIZE - acc_len);
  if (n <= 0) stdin_closed = true;  // EOF (end of a pipe) or error: stop polling
  else acc_len += n;
}

bool mqtt_platform_receive(char *buf, size_t size, size_t *len) {
  read_stdin();
  char *nl = (char *)memchr(acc, '\n', acc_len);
  size_t line;
  if (nl) line = nl - acc;
  else if (acc_len == ACC_SIZE || (stdin_closed && acc_len)) line = acc_len;  // unterminated
  else return false;
  const size_t take = line < acc_len ? line + 1 : line;  // with the newline
  size_t l = line;
  if (l && acc[l - 1] == '\r') l--;
  *len = l < size ? l : size;
  memcpy(buf, acc, *len);
  memmove(acc, acc + take, acc_len - take);
  acc_len -= take;
  return true;
}

uint32_t mqtt_platform_dropped(void) {
  return 0;
}

#endif  // ARDUINO
