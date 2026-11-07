#include "notifications.h"

#include <stdio.h>
#include <string.h>
#include "assets/notify_icons.h"
#include "core/clock_time.h"
#include "core/log.h"
#include "core/mem.h"
#include "core/time_format.h"

#define ICON_DEFAULT 0

// Category label per icon code; the icons are in the same order (tools/gen_notify_icons.py).
static const char *const categories[NOTIFY_ICON_COUNT] = {
  "Alert", "Message", "Mail", "Calendar", "Delivery",
  "Phone", "Security", "Network", "Battery", "Weather",
};

// Newest first. A plain array rather than a ring: with 16 entries, inserting at the front
// or deleting from the middle is one small memmove, and the order is the display order.
static notification *items;
static int count;
static uint32_t next_id = 1;
static uint32_t revision;

void notifications_init(void) {
  if (items) return;
  items = (notification *)alloc_large(sizeof(notification) * NOTIFY_MAX);
  if (!items) APP_LOG("notify: out of memory, notifications disabled");
}

// Decodes the UTF-8 sequence at `s` (`n` bytes left) and sets `*used` to its length.
// Malformed input decodes as U+FFFD, one byte at a time.
static uint32_t utf8_next(const unsigned char *s, size_t n, size_t *used) {
  const unsigned char c = s[0];
  int len;
  uint32_t cp;
  if (c < 0x80) { *used = 1; return c; }
  if ((c & 0xE0) == 0xC0) { len = 2; cp = c & 0x1F; }
  else if ((c & 0xF0) == 0xE0) { len = 3; cp = c & 0x0F; }
  else if ((c & 0xF8) == 0xF0) { len = 4; cp = c & 0x07; }
  else { *used = 1; return 0xFFFD; }
  if ((size_t)len > n) { *used = 1; return 0xFFFD; }
  for (int i = 1; i < len; i++) {
    if ((s[i] & 0xC0) != 0x80) { *used = 1; return 0xFFFD; }
    cp = (cp << 6) | (s[i] & 0x3F);
  }
  *used = len;
  return cp;
}

// ASCII stand-in for a codepoint: printable ASCII as is, control characters (newlines,
// tabs) as a space, common typographic punctuation as its plain equivalent. NULL drops it
// (the fonts only have printable ASCII).
static const char *ascii_for(uint32_t cp, char *one) {
  if (cp >= 0x20 && cp < 0x7F) { one[0] = (char)cp; one[1] = 0; return one; }
  if (cp < 0x20 || cp == 0x7F || cp == 0xA0) return " ";
  switch (cp) {
    case 0x2018: case 0x2019: case 0x201A: case 0x201B: case 0x2032: return "'";
    case 0x201C: case 0x201D: case 0x201E: case 0x2033: return "\"";
    case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: case 0x2212: return "-";
    case 0x2026: return "...";
    case 0x2022: case 0x00B7: return "*";
    default: return NULL;
  }
}

// Writes the cleaned-up text into `out` (NOTIFY_TEXT_MAX + 1 bytes): ASCII only, runs of
// whitespace collapsed to one space, trimmed, truncated. Returns its length.
static size_t clean_text(const char *data, size_t len, char *out) {
  const unsigned char *s = (const unsigned char *)data;
  size_t o = 0;
  char one[2];
  for (size_t i = 0; i < len && o < NOTIFY_TEXT_MAX;) {
    size_t used;
    const char *rep = ascii_for(utf8_next(s + i, len - i, &used), one);
    i += used;
    for (; rep && *rep && o < NOTIFY_TEXT_MAX; rep++) {
      if (*rep == ' ' && (o == 0 || out[o - 1] == ' ')) continue;
      out[o++] = *rep;
    }
  }
  while (o > 0 && out[o - 1] == ' ') o--;
  out[o] = 0;
  return o;
}

bool notifications_add_payload_at(const char *data, size_t len, int64_t received_ms) {
  if (!items) notifications_init();
  if (!items || !data) return false;

  // "<digit> <text>" picks the icon; anything else is all text with the default icon.
  uint8_t icon = ICON_DEFAULT;
  if (len >= 1 && data[0] >= '0' && data[0] <= '9' && (len == 1 || data[1] == ' ')) {
    icon = (uint8_t)(data[0] - '0');
    data += len == 1 ? 1 : 2;
    len -= len == 1 ? 1 : 2;
  }

  notification n = {};
  if (!clean_text(data, len, n.text)) {
    APP_LOG("notify: ignored a message with no text");
    return false;
  }
  n.id = next_id++;
  n.received_ms = received_ms;
  n.icon = icon;
  n.unread = true;

  if (count == NOTIFY_MAX) count--;  // full: the oldest (last) one makes room
  memmove(&items[1], &items[0], count * sizeof(notification));
  items[0] = n;
  count++;
  revision++;
  APP_LOG("notify: [%s] %s", categories[icon], n.text);
  return true;
}

bool notifications_add_payload(const char *data, size_t len) {
  return notifications_add_payload_at(data, len, time_source_uptime_ms());
}

int notifications_count(void) {
  return count;
}

const notification *notifications_at(int i) {
  return i >= 0 && i < count ? &items[i] : NULL;
}

static int index_of(uint32_t id) {
  for (int i = 0; i < count; i++) {
    if (items[i].id == id) return i;
  }
  return -1;
}

const notification *notifications_find(uint32_t id) {
  const int i = index_of(id);
  return i < 0 ? NULL : &items[i];
}

void notifications_remove(uint32_t id) {
  const int i = index_of(id);
  if (i < 0) return;
  memmove(&items[i], &items[i + 1], (count - i - 1) * sizeof(notification));
  count--;
  revision++;
}

void notifications_mark_read(uint32_t id) {
  const int i = index_of(id);
  if (i < 0 || !items[i].unread) return;
  items[i].unread = false;
  revision++;
}

int notifications_unread_count(void) {
  int n = 0;
  for (int i = 0; i < count; i++) n += items[i].unread;
  return n;
}

uint32_t notifications_revision(void) {
  return revision;
}

const lv_img_dsc_t *notify_icon(uint8_t code, bool large) {
  if (code >= NOTIFY_ICON_COUNT) code = ICON_DEFAULT;
  return large ? notify_icons_48[code] : notify_icons_24[code];
}

const char *notify_category(uint8_t code) {
  return categories[code < NOTIFY_ICON_COUNT ? code : ICON_DEFAULT];
}

void format_age(int64_t age_ms, bool long_form, char *buf, size_t size) {
  const long s = age_ms > 0 ? (long)(age_ms / 1000) : 0;
  const long m = s / 60, h = m / 60, d = h / 24;
  if (!long_form) {
    if (m < 1) snprintf(buf, size, "now");
    else if (h < 1) snprintf(buf, size, "%ldm", m);
    else if (d < 1) snprintf(buf, size, "%ldh", h);
    else snprintf(buf, size, "%ldd", d);
    return;
  }
  if (m < 1) snprintf(buf, size, "just now");
  else if (h < 1) snprintf(buf, size, "%ld min ago", m);
  else if (d < 1) snprintf(buf, size, "%ld hr ago", h);
  else snprintf(buf, size, "%ld day%s ago", d, d == 1 ? "" : "s");
}

void notification_received_clock(const notification *n, char *buf, size_t size) {
  const int64_t age_ms = time_source_uptime_ms() - n->received_ms;
  const int64_t local_ms = time_source_now_ms() - age_ms;
  int64_t day_min = (local_ms / 60000) % (24 * 60);
  if (day_min < 0) day_min += 24 * 60;
  format_clock((int)(day_min / 60), (int)(day_min % 60), buf, size);
}
