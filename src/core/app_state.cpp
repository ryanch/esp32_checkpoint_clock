#include "app_state.h"

#include "core/alarm.h"
#include "core/brightness.h"
#include "core/countdown.h"
#include "core/log.h"
#include "core/settings.h"
#include "core/sound.h"
#include "screens/alarm_screen.h"
#include "screens/mqtt_config_screen.h"
#include "screens/notification_detail_screen.h"
#include "screens/notifications_screen.h"
#include "screens/screen.h"
#include "screens/settings_screen.h"
#include "screens/timer_select_screen.h"
#include "screens/wifi_config_screen.h"
#include "themes/theme.h"
#include "widgets/cube_transition.h"
#include "widgets/notify_badge.h"

// One screen per state, each created once on first use and reused afterwards.
// Unimplemented screens are NULL: transitions into them are logged and ignored.
// To add a screen, implement its screen_ops and register it here. The NULL entries
// are the themed screens, filled in from the active theme by app_state_init().
static const screen_ops *screens[STATE_COUNT] = {
  /* STATE_TIME_DISPLAY    */ NULL,
  /* STATE_DATE_DISPLAY    */ NULL,
  /* STATE_TIMER_SELECTION */ &timer_select_screen,
  /* STATE_TIMER_DISPLAY   */ NULL,
  /* STATE_SETTINGS        */ &settings_screen,
  /* STATE_WIFI_CONFIG     */ &wifi_config_screen,
  /* STATE_NOTIFICATIONS   */ &notifications_screen,
  /* STATE_NOTIFICATION_DETAIL */ &notification_detail_screen,
  /* STATE_MQTT_CONFIG     */ &mqtt_config_screen,
  /* STATE_ALARM_SET       */ &alarm_screen,
};
static const timer_screen_ops *timer;  // the themed Timer Display, with its alarm hooks

static const char *const state_names[STATE_COUNT] = {
  "TIME_DISPLAY", "DATE_DISPLAY", "TIMER_SELECTION", "TIMER_DISPLAY", "SETTINGS", "WIFI_CONFIG",
  "NOTIFICATIONS", "NOTIFICATION_DETAIL", "MQTT_CONFIG", "ALARM_SET",
};

#define DATE_SHOW_MS (60 * 1000LL)
#define ALARM_PASSES 2          // the alarm plays its song twice, then ends
#define ALARM_SLACK_MS 10000LL  // ends anyway this long after the song should have
#define MAX_TIME_STEP_S 120  // larger steps between seconds are clock jumps
#define IDLE_MS (2 * 60 * 1000LL)  // notification and alarm setup screens return to the clock after this
#define WAKE_MIN_BRIGHT 30  // a ringing wake alarm is shown at least this bright (%)

static lv_obj_t *screen_objs[STATE_COUNT];
static app_state current = STATE_TIME_DISPLAY;
static clock_time_t last_time;
static bool transitioning;     // events are ignored while a screen transition runs
static int64_t entered_at_ms;  // when the current state was entered
static int64_t alarm_max_ms;   // the alarm ends after this even if the song is still on
static bool wake_pending;      // the wake alarm is due and not yet ringing

// Navigation table. Returns `s` itself when the event has no effect in that state.
static app_state next_state(app_state s, app_event ev) {
  if (ev == EV_WAKE_ALARM) return STATE_TIMER_DISPLAY;
  switch (s) {
    case STATE_TIME_DISPLAY:
      if (ev == EV_TOUCH_LEFT) return STATE_TIMER_SELECTION;
      if (ev == EV_TOUCH_RIGHT) return STATE_DATE_DISPLAY;
      if (ev == EV_QUARTER_HOUR) return STATE_DATE_DISPLAY;
      if (ev == EV_OPEN_NOTIFICATIONS) return STATE_NOTIFICATIONS;
      if (ev == EV_OPEN_NOTIFICATION) return STATE_NOTIFICATION_DETAIL;  // a corner icon
      break;
    case STATE_NOTIFICATIONS:
      if (ev == EV_OPEN_NOTIFICATION) return STATE_NOTIFICATION_DETAIL;
      if (ev == EV_EXIT || ev == EV_IDLE_TIMEOUT) return STATE_TIME_DISPLAY;
      if (ev == EV_CLOSE_TO_TIMERS) return STATE_TIMER_SELECTION;
      break;
    case STATE_NOTIFICATION_DETAIL:
      if (ev == EV_EXIT) return STATE_NOTIFICATIONS;
      if (ev == EV_CLOSE_TO_CLOCK || ev == EV_IDLE_TIMEOUT) return STATE_TIME_DISPLAY;
      break;
    case STATE_DATE_DISPLAY:
      if (ev == EV_TOUCH) return STATE_TIME_DISPLAY;
      if (ev == EV_DATE_TIMEOUT) return STATE_TIME_DISPLAY;
      break;
    case STATE_TIMER_SELECTION:
      if (ev == EV_TIMER_SELECTED) return STATE_TIMER_DISPLAY;
      if (ev == EV_OPEN_SETTINGS) return STATE_SETTINGS;
      if (ev == EV_OPEN_ALARM) return STATE_ALARM_SET;
      if (ev == EV_OPEN_NOTIFICATIONS) return STATE_NOTIFICATIONS;
      if (ev == EV_EXIT) return STATE_TIME_DISPLAY;
      break;
    case STATE_ALARM_SET:
      if (ev == EV_EXIT) return STATE_TIMER_SELECTION;
      if (ev == EV_IDLE_TIMEOUT) return STATE_TIME_DISPLAY;
      break;
    case STATE_SETTINGS:
      if (ev == EV_EXIT) return STATE_TIMER_SELECTION;
      if (ev == EV_OPEN_WIFI_CONFIG) return STATE_WIFI_CONFIG;
      if (ev == EV_OPEN_MQTT_CONFIG) return STATE_MQTT_CONFIG;
      break;
    case STATE_WIFI_CONFIG:
    case STATE_MQTT_CONFIG:
      if (ev == EV_EXIT) return STATE_SETTINGS;
      break;
    case STATE_TIMER_DISPLAY:
      if (ev == EV_CANCEL) return STATE_TIME_DISPLAY;
      if (ev == EV_ALARM_TIMEOUT) return STATE_TIME_DISPLAY;
      break;
    default:
      break;
  }
  return s;
}

// Which way the cube turns for each screen change, so the new screen arrives as the
// adjacent face. Time is the front face with Date to its right; the timer flow goes
// around the other way (Time -> Selection -> Timer), and backing out (cancelling the
// countdown or dismissing the alarm) turns back.
struct cube_route {
  app_state from, to;
  cube_dir dir;
};
static const cube_route routes[] = {
  {STATE_TIME_DISPLAY, STATE_DATE_DISPLAY, CUBE_LEFT},
  {STATE_DATE_DISPLAY, STATE_TIME_DISPLAY, CUBE_RIGHT},
  {STATE_TIME_DISPLAY, STATE_TIMER_SELECTION, CUBE_RIGHT},
  {STATE_TIMER_SELECTION, STATE_TIMER_DISPLAY, CUBE_RIGHT},
  {STATE_TIMER_SELECTION, STATE_TIME_DISPLAY, CUBE_LEFT},
  {STATE_TIMER_SELECTION, STATE_SETTINGS, CUBE_RIGHT},
  {STATE_TIMER_SELECTION, STATE_ALARM_SET, CUBE_RIGHT},
  {STATE_ALARM_SET, STATE_TIMER_SELECTION, CUBE_LEFT},
  {STATE_SETTINGS, STATE_TIMER_SELECTION, CUBE_LEFT},
  {STATE_SETTINGS, STATE_WIFI_CONFIG, CUBE_RIGHT},
  {STATE_WIFI_CONFIG, STATE_SETTINGS, CUBE_LEFT},
  {STATE_TIMER_DISPLAY, STATE_TIME_DISPLAY, CUBE_LEFT},
  {STATE_SETTINGS, STATE_MQTT_CONFIG, CUBE_RIGHT},
  {STATE_MQTT_CONFIG, STATE_SETTINGS, CUBE_LEFT},
  // Notifications go the Date's way (left) and deeper; backing out turns back.
  {STATE_TIME_DISPLAY, STATE_NOTIFICATIONS, CUBE_LEFT},
  {STATE_TIME_DISPLAY, STATE_NOTIFICATION_DETAIL, CUBE_LEFT},
  {STATE_NOTIFICATIONS, STATE_NOTIFICATION_DETAIL, CUBE_LEFT},
  {STATE_NOTIFICATION_DETAIL, STATE_NOTIFICATIONS, CUBE_RIGHT},
  {STATE_NOTIFICATIONS, STATE_TIME_DISPLAY, CUBE_RIGHT},
  {STATE_NOTIFICATION_DETAIL, STATE_TIME_DISPLAY, CUBE_RIGHT},
  // From Timer Selection they go deeper the Settings' way (right), and back.
  {STATE_TIMER_SELECTION, STATE_NOTIFICATIONS, CUBE_RIGHT},
  {STATE_NOTIFICATIONS, STATE_TIMER_SELECTION, CUBE_LEFT},
};

static cube_dir route_dir(app_state from, app_state to) {
  for (const cube_route &r : routes) {
    if (r.from == from && r.to == to) return r.dir;
  }
  return CUBE_LEFT;
}

static void transition_done(void) {
  transitioning = false;
}

// Logs how much of LVGL's heap is left, after each screen is built.
static void log_lvgl_memory(const char *screen) {
  lv_mem_monitor_t mon;
  lv_mem_monitor(&mon);
  APP_LOG("lvgl mem after %s: %u free, %u largest block, %d%% fragmented", screen,
          (unsigned)mon.free_size, (unsigned)mon.free_biggest_size, mon.frag_pct);
}

// Makes `s` the active screen, rotating the cube from `prev` if given.
static void activate(app_state s, const app_state *prev) {
  const screen_ops *ops = screens[s];
  if (!screen_objs[s]) {
    screen_objs[s] = ops->create();
    // The unread dot and corner icons sit on whichever theme's clock face is in use.
    if (s == STATE_TIME_DISPLAY) notify_badge_attach(screen_objs[s]);
    log_lvgl_memory(ops->name);
  }
  ops->enter(&last_time);  // before the snapshot, so the incoming face shows current data
  if (s == STATE_TIME_DISPLAY) notify_badge_refresh();
  entered_at_ms = time_source_uptime_ms();

  if (!prev) {
    lv_disp_load_scr(screen_objs[s]);
    return;
  }
  transitioning = true;
  cube_transition_start(screen_objs[*prev], screen_objs[s], route_dir(*prev, s), transition_done);
}

void app_state_init(const clock_time_t *now) {
  const theme &t = theme_active();
  screens[STATE_TIME_DISPLAY] = t.clock;
  screens[STATE_DATE_DISPLAY] = t.calendar;
  screens[STATE_TIMER_DISPLAY] = &t.timer->base;
  timer = t.timer;
  last_time = *now;
  current = STATE_TIME_DISPLAY;
  activate(current, NULL);
}

bool app_state_post(app_event ev) {
  if (transitioning) return false;
  app_state next = next_state(current, ev);
  if (next == current) return false;
  if (!screens[next]) {
    APP_LOG("state: %s -> %s ignored (screen not implemented)", state_names[current], state_names[next]);
    return false;
  }
  APP_LOG("state: %s -> %s", state_names[current], state_names[next]);
  screens[current]->leave();
  if (current == STATE_TIMER_DISPLAY) {  // alarm dismissed or timed out
    sound_stop();
    brightness_end_preview();
  }
  app_state prev = current;
  current = next;
  activate(current, &prev);
  return true;
}

// True when the clock has passed a quarter-hour mark plus 2 s (xx:00:02, xx:15:02, ...)
// since the previous call. Edge-detected so a skipped second can't miss it; a clock
// jump (NTP correction, timezone change) doesn't count as crossing.
static bool crossed_quarter_hour(const clock_time_t *now) {
  static long prev = -1;
  long t = now->hour * 3600L + now->min * 60L + now->sec;
  long mark = t - ((now->min % 15) * 60L + now->sec) + 2;  // latest quarter + 2 s
  if (mark > t) mark -= 15 * 60;
  bool first = prev < 0;
  if (t < prev) prev -= 24 * 3600L;  // wrapped past midnight
  bool jumped = t - prev > MAX_TIME_STEP_S;
  bool crossed = !first && !jumped && prev < mark && mark <= t;
  prev = t;
  return crossed;
}

void app_state_on_time(const clock_time_t *now) {
  last_time = *now;
  screens[current]->on_time(now);
  if (current == STATE_TIME_DISPLAY) notify_badge_refresh();
  if (wake_alarm_due(now)) wake_pending = true;

  if (crossed_quarter_hour(now)) app_state_post(EV_QUARTER_HOUR);
}

// Switches the Timer Display into alarm mode and plays the alarm song.
static void start_ringing(void) {
  timer->start_alarm();  // no effect if it is already in alarm mode
  const int song = settings().alarm_song;
  sound_set_volume(settings().volume);
  sound_play(song, ALARM_PASSES);
  alarm_max_ms = timer->alarm_elapsed_ms() + sound_length_ms(song, ALARM_PASSES) + ALARM_SLACK_MS;
}

// Rings the wake alarm on the Timer Display, ending any countdown there.
static void ring_wake_alarm(void) {
  countdown_cancel();
  const int day = settings().day_bright;  // the night level may be too dim, or off
  brightness_preview((uint8_t)(day > WAKE_MIN_BRIGHT ? day : WAKE_MIN_BRIGHT));
  start_ringing();
}

// Level-triggered: if a post is refused because a transition is running, the same
// condition is still true on the next tick and gets posted again.
void app_state_poll(void) {
  if (transitioning) return;
  if (wake_pending) {
    if (current != STATE_TIMER_DISPLAY) {
      app_state_post(EV_WAKE_ALARM);  // rings once the screen has arrived
    } else {
      wake_pending = false;
      ring_wake_alarm();
    }
    return;
  }
  const int64_t shown_ms = time_source_uptime_ms() - entered_at_ms;
  switch (current) {
    case STATE_TIMER_DISPLAY:
      // Expiry switches the timer screen into alarm mode in place (no state change).
      // Leaving TIMER_DISPLAY cancels the countdown, so this fires exactly once.
      if (timer->alarm_active()) {
        // Normally the end of the song; the time limit covers a stalled audio output.
        if (!sound_playing() || timer->alarm_elapsed_ms() >= alarm_max_ms) app_state_post(EV_ALARM_TIMEOUT);
      } else if (countdown_active() && countdown_remaining_ms() <= 0) {
        start_ringing();
      }
      break;
    case STATE_DATE_DISPLAY:
      if (shown_ms >= DATE_SHOW_MS) app_state_post(EV_DATE_TIMEOUT);
      break;
    case STATE_NOTIFICATIONS:
    case STATE_NOTIFICATION_DETAIL:
    case STATE_ALARM_SET:
      // Don't leave the clock showing a screen nobody is using. (Doesn't mark anything read.)
      if (shown_ms >= IDLE_MS && lv_disp_get_inactive_time(NULL) >= IDLE_MS) {
        app_state_post(EV_IDLE_TIMEOUT);
      }
      break;
    default:
      break;
  }
}

app_state app_state_current(void) {
  return current;
}
