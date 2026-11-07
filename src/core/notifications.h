#pragma once

#include <stddef.h>
#include <stdint.h>
#include "lvgl.h"

// Notifications pushed over MQTT (see core/mqtt.h), kept in memory only: they are lost on
// restart. The newest NOTIFY_MAX are kept, newest first; when full, a new one replaces
// the oldest. Everything here runs on the LVGL thread only (the MQTT backend hands
// messages over through a queue), so there is no locking.

#define NOTIFY_MAX 16
#define NOTIFY_TEXT_MAX 100  // characters, after cleanup
#define NOTIFY_PER_PAGE 4    // rows on the notifications screen

struct notification {
  uint32_t id;          // unique and never reused (stays valid while others come and go)
  int64_t received_ms;  // time_source_uptime_ms() at arrival; monotonic, unaffected by NTP
  uint8_t icon;         // 0-9, see notify_icon() / notify_category()
  int8_t corner;        // clock-face corner while unread: 0 TL, 1 TR, 2 BR, 3 BL; -1 = none
  char label[3];        // 1-2 characters shown on the corner icon; "" = none
  uint8_t color;        // icon colour, see notify_icon_color(); 0 = the screen's default
  bool unread;
  char text[NOTIFY_TEXT_MAX + 1];
};

// Allocates the store (in PSRAM on the ESP32). Call once at startup.
void notifications_init(void);

// Parses an MQTT payload, cleans the text up for the ASCII-only fonts and stores it as a
// new unread notification. Format: "<digit>[<corner><colour>](<label>) <text>", where
// the [brackets] (a corner 0-3, a colour letter, or both) and the (label) (1-2
// characters, only used with a corner) are optional, and the digit prefix is optional
// too (just text gets the default icon). A message for a
// corner first deletes any older one for that corner; with no text it only does that
// (clears the corner). Returns false (and changes nothing) if no text is left after
// cleanup and no corner was cleared.
bool notifications_add_payload(const char *data, size_t len);

// As above, with an explicit arrival time (uptime ms); used to seed demo notifications.
bool notifications_add_payload_at(const char *data, size_t len, int64_t received_ms);

int notifications_count(void);
const notification *notifications_at(int i);         // 0 = newest; NULL if out of range
const notification *notifications_find(uint32_t id);  // NULL if gone (deleted or replaced)
void notifications_remove(uint32_t id);
void notifications_mark_read(uint32_t id);
int notifications_unread_count(void);
// Unread notifications without a corner: these are what the red dot on the clock is for.
int notifications_unread_plain_count(void);
// The unread notification for clock-face corner `c` (0-3), or NULL.
const notification *notifications_corner(int c);

// Changes whenever a notification is added, removed or marked read. Screens compare it
// with the value they last drew to decide whether to refresh.
uint32_t notifications_revision(void);

// The icon (24 px for list rows, 48 px for the detail view) and category label for an
// icon code; out-of-range codes get the default (0).
const lv_img_dsc_t *notify_icon(uint8_t code, bool large);
const char *notify_category(uint8_t code);

// The icon colour for a notification's `color` code: r red, o orange, y yellow, g green,
// b blue, p purple, w white; `fallback` when it has none.
lv_color_t notify_icon_color(uint8_t color, lv_color_t fallback);

// Age labels: short "now" / "2m" / "1h" / "3d", or long "just now" / "2 min ago" /
// "1 hr ago" / "3 days ago".
void format_age(int64_t age_ms, bool long_form, char *buf, size_t size);

// Clock time the notification arrived, e.g. "9:39 PM". Worked out from its age and the
// current clock, so it is right even if NTP corrected the clock after it arrived.
void notification_received_clock(const notification *n, char *buf, size_t size);
