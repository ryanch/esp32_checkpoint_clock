#pragma once

#include "screens/screen.h"

// Notifications list: newest first, four per page, with page arrows on the right.
extern const screen_ops notifications_screen;

// Opens the list on its first page, from the clock face (the unread dot) or Timer
// Selection (the speech bubble button); Back returns there.
void notifications_screen_open(void);
