#pragma once

#include "lvgl.h"

// Notification indicators on the clock face:
// - a small red dot at the top middle, shown while any notification without a corner is
//   unread. Tapping it (anywhere in a much larger invisible area around it) opens the
//   notifications list.
// - up to four corner icons, one per unread corner notification: the large icon on a
//   black box, with its 1-2 character label (if any) on a white chip at the box's inner
//   corner. Tapping one opens that notification.
// While hidden they take no touches, so the clock face's own tap areas work as usual.

// Adds the dot and corner icons to `screen` (the Time Display). Call once, after the
// screen is built.
void notify_badge_attach(lv_obj_t *screen);

// Shows or hides the dot and corner icons to match the store, and keeps them above the
// clock face. Cheap when nothing changed; call after the clock face's own update.
void notify_badge_refresh(void);
