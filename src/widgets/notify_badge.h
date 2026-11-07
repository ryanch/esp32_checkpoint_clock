#pragma once

#include "lvgl.h"

// Unread-notifications indicator: a small red dot at the top middle of the clock face,
// shown while any notification is unread. Tapping it (anywhere in a much larger invisible
// area around it) opens the notifications list. While it's hidden it takes no touches,
// so the clock face's own tap areas work as usual.

// Adds the dot to `screen` (the Time Display). Call once, after the screen is built.
void notify_badge_attach(lv_obj_t *screen);

// Shows or hides the dot to match the unread count. Cheap when nothing changed.
void notify_badge_refresh(void);
