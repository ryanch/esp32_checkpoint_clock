// Desktop NTP backend: a minimal SNTP v4 client over UDP, run on a worker thread.
#ifndef ARDUINO

#include <netdb.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <atomic>
#include <thread>
#include "core/ntp.h"

#define NTP_SERVER "pool.ntp.org"
#define NTP_UNIX_OFFSET 2208988800LL  // seconds from 1900-01-01 to 1970-01-01

static std::atomic<bool> done{false};
static std::atomic<int64_t> result_ms{0};

static int64_t host_ms(void) {
  timeval tv;
  gettimeofday(&tv, nullptr);
  return (int64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000;
}

// Returns the server's UTC ms, or -1 on failure.
static int64_t query(void) {
  addrinfo hints = {};
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_DGRAM;
  addrinfo *res = nullptr;
  if (getaddrinfo(NTP_SERVER, "123", &hints, &res) != 0 || !res) return -1;
  const int fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
  int64_t utc = -1;
  if (fd >= 0) {
    timeval timeout = {5, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
    uint8_t pkt[48] = {0x23};  // LI 0, version 4, mode 3 (client)
    const int64_t sent = host_ms();
    if (sendto(fd, pkt, sizeof pkt, 0, res->ai_addr, res->ai_addrlen) == (ssize_t)sizeof pkt &&
        recv(fd, pkt, sizeof pkt, 0) == (ssize_t)sizeof pkt) {
      const int64_t rtt = host_ms() - sent;
      // Transmit timestamp: bytes 40-43 seconds, 44-47 fraction, big-endian.
      const uint32_t secs = (uint32_t)pkt[40] << 24 | pkt[41] << 16 | pkt[42] << 8 | pkt[43];
      const uint32_t frac = (uint32_t)pkt[44] << 24 | pkt[45] << 16 | pkt[46] << 8 | pkt[47];
      if (secs) utc = ((int64_t)secs - NTP_UNIX_OFFSET) * 1000 + (((uint64_t)frac * 1000) >> 32) + rtt / 2;
    }
    close(fd);
  }
  freeaddrinfo(res);
  return utc;
}

static void worker(void) {
  const int64_t utc = query();
  if (utc < 0) return;  // ntp.cpp times the request out
  result_ms = utc;
  done = true;
}

void ntp_platform_request(void) {
  done = false;
  std::thread(worker).detach();
}

bool ntp_platform_system_utc_ms(int64_t *utc_ms) {
  *utc_ms = host_ms();
  return true;
}

bool ntp_platform_poll(int64_t *utc_ms) {
  if (!done.exchange(false)) return false;
  *utc_ms = result_ms;
  return true;
}

#endif // ARDUINO
