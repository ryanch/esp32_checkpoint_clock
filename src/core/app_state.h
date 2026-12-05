#pragma once

#include "core/clock_time.h"

enum app_state {
  STATE_TIME_DISPLAY,
  STATE_DATE_DISPLAY,
  STATE_TIMER_SELECTION,
  STATE_TIMER_DISPLAY,
  STATE_SETTINGS,
  STATE_WIFI_CONFIG,
  STATE_NOTIFICATIONS,
  STATE_NOTIFICATION_DETAIL,
  STATE_MQTT_CONFIG,
  STATE_ALARM_SET,
  STATE_COUNT
};

enum app_event {
  EV_TOUCH,           // screen touched anywhere (Date display)
  EV_TOUCH_LEFT,      // left half of the Time Display touched
  EV_TOUCH_RIGHT,     // right half of the Time Display touched
  EV_QUARTER_HOUR,    // xx:00:02, xx:15:02, xx:30:02, xx:45:02
  EV_DATE_TIMEOUT,    // Date Display has been shown for a minute
  EV_TIMER_SELECTED,  // a duration was picked on Timer Selection
  EV_OPEN_SETTINGS,
  EV_OPEN_WIFI_CONFIG, // Configure button on the WiFi settings card
  EV_EXIT,            // Exit button on Timer Selection / Settings; Save/Cancel on WiFi / MQTT
                      // config; Back (or Delete) on the notification screens
  EV_OPEN_NOTIFICATIONS, // unread dot on the Time Display; speech bubble on Timer Selection
  EV_OPEN_NOTIFICATION,  // a row on the notifications list, or a corner icon on the Time Display
  EV_CLOSE_TO_CLOCK,     // Back (or Delete) on a notification opened from a corner icon
  EV_CLOSE_TO_TIMERS,    // Back on the notifications list opened from Timer Selection
  EV_OPEN_MQTT_CONFIG,   // Configure button on the Notifications settings card
  EV_IDLE_TIMEOUT,       // no touch for a while on the notification or alarm setup screens
  EV_OPEN_ALARM,         // bell button on Timer Selection
  EV_WAKE_ALARM,         // the wake alarm is due; rings on Timer Display from any screen
  EV_CANCEL,          // touch on Timer Display (countdown or alarm)
  EV_ALARM_TIMEOUT,   // Timer Display alarm song has finished playing twice
};

// Load the initial screen (TIME_DISPLAY).
void app_state_init(const clock_time_t *now);

// Feed an event to the state machine; switches screens if the transition is valid
// and the target screen is implemented. Returns true if the screen changed.
// Events are ignored while a screen transition is animating.
bool app_state_post(app_event ev);

// Called by the app tick once per second.
void app_state_on_time(const clock_time_t *now);

// Called by the app tick on every tick: checks timer expiry and screen timeouts.
void app_state_poll(void);

app_state app_state_current(void);
