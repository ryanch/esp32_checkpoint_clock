// Desktop network backend: uses the host's network connection. There is no WiFi to
// join, so "connecting" just checks that DNS resolves the NTP server.
#ifndef ARDUINO

#include <netdb.h>
#include <atomic>
#include <thread>
#include "core/log.h"
#include "core/network.h"
#include "core/settings.h"

static std::atomic<int> status{NET_NOT_CONNECTED};
static std::atomic<unsigned> attempt{0};  // a newer connect makes older checks stale

static void check(unsigned id) {
  addrinfo hints = {};
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_DGRAM;
  addrinfo *res = nullptr;
  const bool ok = getaddrinfo("pool.ntp.org", "123", &hints, &res) == 0;
  if (res) freeaddrinfo(res);
  if (id == attempt) status = ok ? NET_CONNECTED : NET_FAILURE;
}

void network_platform_connect(void) {
  APP_LOG("network: desktop build uses the host network (SSID \"%s\" not used)", settings().wifi_ssid);
  status = NET_CONNECTING;
  std::thread(check, ++attempt).detach();
}

net_status network_platform_poll(void) {
  return (net_status)status.load();
}

#endif // ARDUINO
