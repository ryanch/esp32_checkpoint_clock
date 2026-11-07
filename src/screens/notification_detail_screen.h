#pragma once

#include <stdint.h>
#include "screens/screen.h"

// One notification in full: icon, category, the whole message, when it arrived, and a
// Delete button. Opening it marks the notification read.
extern const screen_ops notification_detail_screen;

// Shows notification `id` (from the list, or a corner icon on the clock face; Back returns
// there). Returns false if the screen didn't change.
bool notification_detail_open(uint32_t id);
