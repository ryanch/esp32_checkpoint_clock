#pragma once

#include "lvgl.h"
#include "core/clock_time.h"

// Pieces shared by the notifications list and detail screens.

// Header: Back button top-left, optional title next to it, current time top-right.
struct notify_header {
  lv_obj_t *clock;
  int shown_min;  // minute of day shown, -1 = redraw
};
void notify_header_create(lv_obj_t *scr, const char *title, lv_event_cb_t on_back, notify_header *h);
// Redraws the clock if the minute changed (or always, with `force`: e.g. 12/24 h changed).
void notify_header_update(notify_header *h, const clock_time_t *now, bool force);

// A filled circle of `size` with a recoloured icon image centred in it; returns the image.
lv_obj_t *notify_icon_circle(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t size);

// Text colours on a card face: secondary (category, age) and highlight (icons, unread).
lv_color_t notify_secondary_color(void);

// lv_label_set_text, skipped when the text is unchanged (avoids needless redraws).
void notify_set_text(lv_obj_t *label, const char *text);
