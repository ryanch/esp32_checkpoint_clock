#pragma once

#include <stdint.h>

#define WIFI_SSID_MAX 32
#define WIFI_PASS_MAX 64
#define THEME_ID_MAX 15
#define MQTT_HOST_MAX 63
#define MQTT_TOPIC_MAX 63
#define MQTT_USER_MAX 32
#define MQTT_PASS_MAX 64
#define MQTT_DEFAULT_PORT 1883
#define MQTT_DEFAULT_TOPIC "checkpoint/notify"
#define ALARM_ALL_DAYS 0x7F

// User-adjustable settings, shared by every screen. Loaded from persistent storage
// (ESP32 NVS) once at startup into an in-memory cache; reads never touch storage.
// The struct initializers are the defaults used when a key has never been stored.
struct app_settings {
  uint8_t day_bright = 80;    // backlight %, 0-100
  uint8_t night_bright = 20;  // backlight %, 0-100
  uint8_t volume = 60;        // alarm volume %, 0-100
  uint8_t alarm_song = 1;     // index into songs[] (assets/songs.h); 1 = Fur Elise
  bool alarm_on = false;      // the wake alarm (see core/alarm.h); separate from the countdown
  uint8_t alarm_hour = 7;     // 0-23
  uint8_t alarm_min = 0;      // 0-59
  uint8_t alarm_days = ALARM_ALL_DAYS;  // bit n = weekday n, 0 = Sunday
  uint8_t night_start = 22;   // hour, 1-24 (24 = midnight), always 24-hour
  uint8_t night_end = 6;      // hour, 1-24
  bool use_24h = false;       // display format only; time is always kept internally as 0-23
  bool dst = false;
  int8_t tz_offset = 0;       // hours from UTC, -12..+14
  char wifi_ssid[WIFI_SSID_MAX + 1] = "";  // the password is kept privately, see settings_wifi_password()
  char theme[THEME_ID_MAX + 1] = "checkpoint";  // theme id, applied at boot (see themes/theme.h)
  // MQTT broker for notifications (see core/mqtt.h); an empty host turns MQTT off. The
  // password is kept privately, see settings_mqtt_password().
  char mqtt_host[MQTT_HOST_MAX + 1] = "";
  uint16_t mqtt_port = MQTT_DEFAULT_PORT;
  char mqtt_topic[MQTT_TOPIC_MAX + 1] = MQTT_DEFAULT_TOPIC;
  char mqtt_user[MQTT_USER_MAX + 1] = "";
};

#define BRIGHT_MIN 0
#define BRIGHT_MAX 100
#define VOLUME_MIN 0
#define VOLUME_MAX 100
#define NIGHT_HOUR_MIN 1
#define NIGHT_HOUR_MAX 24
#define TZ_MIN (-12)
#define TZ_MAX 14

// The cached settings. Change them only through the setters below.
const app_settings &settings(void);

// Reads every setting from storage into the cache (defaults for missing keys).
void settings_load(void);

// Setters clamp to the valid range, update the cache and write the changed value to
// storage. Unchanged values are not rewritten.
void settings_set_day_bright(int pct);
void settings_set_night_bright(int pct);
void settings_set_volume(int pct);
void settings_set_alarm_song(int index);  // clamped to the song list
void settings_set_wake_alarm(bool on, int hour, int min, int days);
void settings_set_night_start(int hour);
void settings_set_night_end(int hour);
void settings_set_use_24h(bool use_24h);
void settings_set_dst(bool dst);
void settings_set_tz_offset(int hours);

// Saved WiFi credentials. Both strings are truncated to WIFI_SSID_MAX / WIFI_PASS_MAX.
// The password is not part of app_settings so it doesn't get copied around; only the
// network module should read it.
void settings_set_wifi(const char *ssid, const char *pass);
const char *settings_wifi_password(void);

// Saved theme id, truncated to THEME_ID_MAX. It takes effect at the next boot. The
// desktop build keeps it in the CHECKPOINT_THEME environment variable, which a restart
// (an exec of the program) inherits.
void settings_set_theme(const char *id);

// Saved MQTT broker settings, each string truncated to its maximum. A port of 0 becomes
// the default (1883). Like the WiFi password, the MQTT password is only for the MQTT module.
void settings_set_mqtt(const char *host, int port, const char *topic, const char *user, const char *pass);
const char *settings_mqtt_password(void);

// True if `hour` (0-23) falls in the night period [night_start, night_end), which may
// wrap past midnight (e.g. 22 -> 6). Equal start and end means no night period.
bool settings_is_night(int hour);
