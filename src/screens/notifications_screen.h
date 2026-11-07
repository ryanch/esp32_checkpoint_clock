#pragma once

#include "screens/screen.h"

// Notifications list: newest first, four per page, with page arrows on the right.
extern const screen_ops notifications_screen;

// Opens the list from the clock face (the unread dot), on its first page.
void notifications_screen_open(void);
