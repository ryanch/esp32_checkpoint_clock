#include "settings.h"

#include <stdlib.h>
#include <string.h>
#include "assets/songs.h"

#ifdef ARDUINO
#include <Preferences.h>
#endif

static app_settings g_settings;
static char g_wifi_pass[WIFI_PASS_MAX + 1];
static char g_mqtt_pass[MQTT_PASS_MAX + 1];

// NVS keys (max 15 chars).
#define KEY_DAY_BRIGHT "day_br"
#define KEY_NIGHT_BRIGHT "night_br"
#define KEY_VOLUME "volume"
#define KEY_ALARM_SONG "alarm_song"
#define KEY_ALARM_ON "alarm_on"
#define KEY_ALARM_HOUR "alarm_hour"
#define KEY_ALARM_MIN "alarm_min"
#define KEY_ALARM_DAYS "alarm_days"
#define KEY_NIGHT_START "night_st"
#define KEY_NIGHT_END "night_end"
#define KEY_USE_24H "use_24h"
#define KEY_DST "dst"
#define KEY_TZ "tz"
#define KEY_WIFI_SSID "wifi_ssid"
#define KEY_WIFI_PASS "wifi_pass"
#define KEY_THEME "theme"
#define KEY_MQTT_HOST "mqtt_host"
#define KEY_MQTT_PORT "mqtt_port"
#define KEY_MQTT_TOPIC "mqtt_topic"
#define KEY_MQTT_USER "mqtt_user"
#define KEY_MQTT_PASS "mqtt_pass"
#define ENV_THEME "CHECKPOINT_THEME"  // desktop only

// Storage backend: ESP32 NVS via Preferences. The desktop build keeps settings in
// memory only, so they reset on every run.
#ifdef ARDUINO
static Preferences prefs;
static bool prefs_open;

static void store_u8(const char *key, uint8_t v) {
  if (prefs_open) prefs.putUChar(key, v);
}
static void store_i8(const char *key, int8_t v) {
  if (prefs_open) prefs.putChar(key, v);
}
static void store_bool(const char *key, bool v) {
  if (prefs_open) prefs.putBool(key, v);
}
static void store_u16(const char *key, uint16_t v) {
  if (prefs_open) prefs.putUShort(key, v);
}
static void store_str(const char *key, const char *v) {
  if (prefs_open) prefs.putString(key, v);
}
#else
static void store_u8(const char *, uint8_t) {}
static void store_i8(const char *, int8_t) {}
static void store_bool(const char *, bool) {}
static void store_u16(const char *, uint16_t) {}
static void store_str(const char *key, const char *v) {
  if (strcmp(key, KEY_THEME) == 0) setenv(ENV_THEME, v, 1);
}
#endif

// Copies `src` into `dst` (capacity `size`), truncating; returns true if `dst` changed.
static bool copy_str(char *dst, size_t size, const char *src) {
  char tmp[64 + 1];  // the longest setting (WIFI_PASS_MAX, MQTT_PASS_MAX)
  strncpy(tmp, src ? src : "", sizeof tmp - 1);
  tmp[sizeof tmp - 1] = 0;
  if (strlen(tmp) >= size) tmp[size - 1] = 0;
  if (strcmp(dst, tmp) == 0) return false;
  strcpy(dst, tmp);
  return true;
}

static int clamp(int v, int lo, int hi) {
  return v < lo ? lo : v > hi ? hi : v;
}

const app_settings &settings(void) {
  return g_settings;
}

void settings_load(void) {
  const app_settings def;
  g_settings = def;
  g_wifi_pass[0] = 0;
  g_mqtt_pass[0] = 0;
#ifdef ARDUINO
  prefs_open = prefs.begin("settings", false);
  if (!prefs_open) return;
  app_settings &s = g_settings;
  s.day_bright = (uint8_t)clamp(prefs.getUChar(KEY_DAY_BRIGHT, def.day_bright), BRIGHT_MIN, BRIGHT_MAX);
  s.night_bright = (uint8_t)clamp(prefs.getUChar(KEY_NIGHT_BRIGHT, def.night_bright), BRIGHT_MIN, BRIGHT_MAX);
  s.volume = (uint8_t)clamp(prefs.getUChar(KEY_VOLUME, def.volume), VOLUME_MIN, VOLUME_MAX);
  s.alarm_song = (uint8_t)clamp(prefs.getUChar(KEY_ALARM_SONG, def.alarm_song), 0, SONG_COUNT - 1);
  s.alarm_on = prefs.getBool(KEY_ALARM_ON, def.alarm_on);
  s.alarm_hour = (uint8_t)clamp(prefs.getUChar(KEY_ALARM_HOUR, def.alarm_hour), 0, 23);
  s.alarm_min = (uint8_t)clamp(prefs.getUChar(KEY_ALARM_MIN, def.alarm_min), 0, 59);
  s.alarm_days = (uint8_t)(prefs.getUChar(KEY_ALARM_DAYS, def.alarm_days) & ALARM_ALL_DAYS);
  s.night_start = (uint8_t)clamp(prefs.getUChar(KEY_NIGHT_START, def.night_start), NIGHT_HOUR_MIN, NIGHT_HOUR_MAX);
  s.night_end = (uint8_t)clamp(prefs.getUChar(KEY_NIGHT_END, def.night_end), NIGHT_HOUR_MIN, NIGHT_HOUR_MAX);
  s.use_24h = prefs.getBool(KEY_USE_24H, def.use_24h);
  s.dst = prefs.getBool(KEY_DST, def.dst);
  s.tz_offset = (int8_t)clamp(prefs.getChar(KEY_TZ, def.tz_offset), TZ_MIN, TZ_MAX);
  copy_str(s.wifi_ssid, sizeof s.wifi_ssid, prefs.getString(KEY_WIFI_SSID, "").c_str());
  copy_str(g_wifi_pass, sizeof g_wifi_pass, prefs.getString(KEY_WIFI_PASS, "").c_str());
  copy_str(s.theme, sizeof s.theme, prefs.getString(KEY_THEME, def.theme).c_str());
  copy_str(s.mqtt_host, sizeof s.mqtt_host, prefs.getString(KEY_MQTT_HOST, "").c_str());
  s.mqtt_port = prefs.getUShort(KEY_MQTT_PORT, def.mqtt_port);
  if (!s.mqtt_port) s.mqtt_port = MQTT_DEFAULT_PORT;
  copy_str(s.mqtt_topic, sizeof s.mqtt_topic, prefs.getString(KEY_MQTT_TOPIC, def.mqtt_topic).c_str());
  copy_str(s.mqtt_user, sizeof s.mqtt_user, prefs.getString(KEY_MQTT_USER, "").c_str());
  copy_str(g_mqtt_pass, sizeof g_mqtt_pass, prefs.getString(KEY_MQTT_PASS, "").c_str());
#else
  if (const char *theme = getenv(ENV_THEME)) copy_str(g_settings.theme, sizeof g_settings.theme, theme);
#endif
}

static void set_u8(uint8_t &field, const char *key, int v, int lo, int hi) {
  const uint8_t c = (uint8_t)clamp(v, lo, hi);
  if (c == field) return;
  field = c;
  store_u8(key, c);
}

void settings_set_day_bright(int pct) {
  set_u8(g_settings.day_bright, KEY_DAY_BRIGHT, pct, BRIGHT_MIN, BRIGHT_MAX);
}

void settings_set_night_bright(int pct) {
  set_u8(g_settings.night_bright, KEY_NIGHT_BRIGHT, pct, BRIGHT_MIN, BRIGHT_MAX);
}

void settings_set_volume(int pct) {
  set_u8(g_settings.volume, KEY_VOLUME, pct, VOLUME_MIN, VOLUME_MAX);
}

void settings_set_alarm_song(int index) {
  set_u8(g_settings.alarm_song, KEY_ALARM_SONG, index, 0, SONG_COUNT - 1);
}

void settings_set_wake_alarm(bool on, int hour, int min, int days) {
  if (on != g_settings.alarm_on) {
    g_settings.alarm_on = on;
    store_bool(KEY_ALARM_ON, on);
  }
  set_u8(g_settings.alarm_hour, KEY_ALARM_HOUR, hour, 0, 23);
  set_u8(g_settings.alarm_min, KEY_ALARM_MIN, min, 0, 59);
  set_u8(g_settings.alarm_days, KEY_ALARM_DAYS, days & ALARM_ALL_DAYS, 0, ALARM_ALL_DAYS);
}

void settings_set_night_start(int hour) {
  set_u8(g_settings.night_start, KEY_NIGHT_START, hour, NIGHT_HOUR_MIN, NIGHT_HOUR_MAX);
}

void settings_set_night_end(int hour) {
  set_u8(g_settings.night_end, KEY_NIGHT_END, hour, NIGHT_HOUR_MIN, NIGHT_HOUR_MAX);
}

void settings_set_use_24h(bool use_24h) {
  if (use_24h == g_settings.use_24h) return;
  g_settings.use_24h = use_24h;
  store_bool(KEY_USE_24H, use_24h);
}

void settings_set_dst(bool dst) {
  if (dst == g_settings.dst) return;
  g_settings.dst = dst;
  store_bool(KEY_DST, dst);
}

void settings_set_tz_offset(int hours) {
  const int8_t c = (int8_t)clamp(hours, TZ_MIN, TZ_MAX);
  if (c == g_settings.tz_offset) return;
  g_settings.tz_offset = c;
  store_i8(KEY_TZ, c);
}

void settings_set_wifi(const char *ssid, const char *pass) {
  if (copy_str(g_settings.wifi_ssid, sizeof g_settings.wifi_ssid, ssid)) store_str(KEY_WIFI_SSID, g_settings.wifi_ssid);
  if (copy_str(g_wifi_pass, sizeof g_wifi_pass, pass)) store_str(KEY_WIFI_PASS, g_wifi_pass);
}

void settings_set_theme(const char *id) {
  if (copy_str(g_settings.theme, sizeof g_settings.theme, id)) store_str(KEY_THEME, g_settings.theme);
}

void settings_set_mqtt(const char *host, int port, const char *topic, const char *user, const char *pass) {
  app_settings &s = g_settings;
  if (copy_str(s.mqtt_host, sizeof s.mqtt_host, host)) store_str(KEY_MQTT_HOST, s.mqtt_host);
  const uint16_t p = (uint16_t)(port > 0 && port <= 65535 ? port : MQTT_DEFAULT_PORT);
  if (p != s.mqtt_port) {
    s.mqtt_port = p;
    store_u16(KEY_MQTT_PORT, p);
  }
  if (copy_str(s.mqtt_topic, sizeof s.mqtt_topic, topic)) store_str(KEY_MQTT_TOPIC, s.mqtt_topic);
  if (copy_str(s.mqtt_user, sizeof s.mqtt_user, user)) store_str(KEY_MQTT_USER, s.mqtt_user);
  if (copy_str(g_mqtt_pass, sizeof g_mqtt_pass, pass)) store_str(KEY_MQTT_PASS, g_mqtt_pass);
}

const char *settings_mqtt_password(void) {
  return g_mqtt_pass;
}

const char *settings_wifi_password(void) {
  return g_wifi_pass;
}

bool settings_is_night(int hour) {
  const int s = g_settings.night_start % 24;
  const int e = g_settings.night_end % 24;
  hour %= 24;
  if (s == e) return false;
  if (s < e) return hour >= s && hour < e;
  return hour >= s || hour < e;
}
