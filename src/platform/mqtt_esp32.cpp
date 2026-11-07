// ESP32 MQTT backend: the ESP-IDF esp-mqtt client, which runs its own task and
// reconnects by itself.
//
// Threads: the esp-mqtt task runs on_event(), which only copies payloads into `inbox` and
// updates the atomic status; it never blocks, allocates or touches LVGL. A small worker
// task does the (re)starts, because stopping a client waits for its task, which can take
// the whole network timeout if it is mid-connect: the UI must not wait for that.
#ifdef ARDUINO

#include <Arduino.h>
#include <atomic>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <esp_mac.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_tls_errors.h"
#include "mqtt_client.h"
#include "core/log.h"
#include "core/mqtt.h"
#include "core/notifications.h"

#define INBOX_DEPTH NOTIFY_MAX  // a full store's worth of burst
#define NETWORK_TIMEOUT_MS 5000
#define KEEPALIVE_S 60
#define WORKER_STACK 4096
#define WORKER_PRIO 1
#define WORKER_CORE 0  // with WiFi, away from the LVGL loop on core 1
#define STATUS_ICON '7'          // wifi icon ("Network") for the clock's own MQTT messages
#define MAX_ERRORS_PER_OUTAGE 3  // distinct error notifications until the next connection

struct inbox_item {
  uint16_t len;
  char data[MQTT_PAYLOAD_MAX];
};

static QueueHandle_t inbox;  // esp-mqtt task -> LVGL thread
static std::atomic<int> status{MQTT_CONNECTING};
static std::atomic<uint32_t> dropped{0};

// Restart requests: the LVGL thread writes `pending` under the lock and notifies the worker.
static SemaphoreHandle_t pending_lock;
static mqtt_config pending;
static TaskHandle_t worker;

// Owned by the worker. `active` is only rewritten while no client exists, so the event
// handler can read it (the topic) without a lock.
static esp_mqtt_client_handle_t client;
static mqtt_config active;
static char client_id[32];

// Connection problems are shown as notifications, so the full text can be read on the
// detail screen. Touched only by the esp-mqtt task (and by the worker while no client runs).
static char last_error[MQTT_PAYLOAD_MAX];  // last one reported; the same error repeats on every retry
static int errors_reported;                // since the last successful connection
static bool session_up;                    // the broker accepted the current connection (CONNACK)
static bool attempt_failed;                // an error event came during the current attempt

// Queues a message from the clock itself, as if the broker had sent it.
static void post_local(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void post_local(const char *fmt, ...) {
  inbox_item item;
  char text[MQTT_PAYLOAD_MAX];
  va_list args;
  va_start(args, fmt);
  vsnprintf(text, sizeof text, fmt, args);
  va_end(args);
  const int n = snprintf(item.data, sizeof item.data, "%c MQTT: %s", STATUS_ICON, text);
  item.len = (uint16_t)(n < (int)sizeof item.data ? n : (int)sizeof item.data - 1);
  if (xQueueSend(inbox, &item, 0) != pdTRUE) dropped++;
}

// Explains a failed connection in plain words, with the codes for anything unusual.
static void describe_error(const esp_mqtt_error_codes_t *err, char *buf, size_t size) {
  const char *h = active.host;
  const unsigned p = active.port;
  if (!err) {
    snprintf(buf, size, "Unknown error with %s:%u.", h, p);
    return;
  }
  if (err->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED) {
    switch (err->connect_return_code) {
      case MQTT_CONNECTION_REFUSE_BAD_USERNAME:
      case MQTT_CONNECTION_REFUSE_NOT_AUTHORIZED:
        snprintf(buf, size, "%s:%u refused the login. Check the user and password.", h, p);
        return;
      case MQTT_CONNECTION_REFUSE_PROTOCOL:
        snprintf(buf, size, "%s:%u refused the protocol (the clock speaks MQTT 3.1.1).", h, p);
        return;
      case MQTT_CONNECTION_REFUSE_ID_REJECTED:
        snprintf(buf, size, "%s:%u rejected the client ID %s.", h, p, client_id);
        return;
      case MQTT_CONNECTION_REFUSE_SERVER_UNAVAILABLE:
        snprintf(buf, size, "%s:%u says the MQTT service is unavailable.", h, p);
        return;
      default:
        snprintf(buf, size, "%s:%u refused the connection (code %d).", h, p, (int)err->connect_return_code);
        return;
    }
  }
  if (err->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT) {
    const int e = err->esp_transport_sock_errno;
    if (err->esp_tls_last_esp_err == ESP_ERR_ESP_TLS_CANNOT_RESOLVE_HOSTNAME) {
      snprintf(buf, size, "Can't find host \"%s\". Check the host name or use its IP address.", h);
    } else if (e == ECONNREFUSED ||
               (e == ECONNRESET && err->esp_tls_last_esp_err == ESP_ERR_ESP_TLS_FAILED_CONNECT_TO_HOST)) {
      // Nothing listening on the port: lwIP reports the host's reset during connect() as
      // ECONNRESET rather than ECONNREFUSED.
      snprintf(buf, size, "%s:%u refused the connection. Is the broker running on that port?", h, p);
    } else if (e == EHOSTUNREACH || e == ENETUNREACH) {
      snprintf(buf, size, "Can't reach %s. Is it on the same network as the clock?", h);
    } else if (e == ETIMEDOUT || e == EAGAIN || err->esp_tls_last_esp_err == ESP_ERR_ESP_TLS_CONNECTION_TIMEOUT) {
      snprintf(buf, size, "No answer from %s:%u. Check the host, port and its firewall.", h, p);
    } else if (e == ECONNRESET || e == ENOTCONN) {
      // The TCP connection worked, so host, port and firewall are fine; the broker's log says why.
      if (session_up) {
        snprintf(buf, size, "%s:%u dropped the connection after login (errno %d). See the broker log.", h, p, e);
      } else {
        snprintf(buf, size, "%s:%u hung up during login (errno %d). Is it a plain MQTT port?", h, p, e);
      }
    } else {
      snprintf(buf, size, "Can't connect to %s:%u (error 0x%x, errno %d).", h, p,
               (unsigned)err->esp_tls_last_esp_err, e);
    }
    return;
  }
  snprintf(buf, size, "Error with %s:%u (type %d).", h, p, (int)err->error_type);
}

static void report_text(const char *text) {
  if (strcmp(text, last_error) == 0 || errors_reported >= MAX_ERRORS_PER_OUTAGE) return;
  strncpy(last_error, text, sizeof last_error - 1);
  errors_reported++;
  post_local("%s", text);
}

static void report_error(const esp_mqtt_error_codes_t *err) {
  char text[MQTT_PAYLOAD_MAX];
  describe_error(err, text, sizeof text);
  report_text(text);
}

// Serial log of the client's events, to diagnose connection problems. (Serial is
// thread-safe; these are a few lines per connection attempt.)
static void log_event(const esp_mqtt_event_handle_t e) {
  switch (e->event_id) {
    case MQTT_EVENT_BEFORE_CONNECT: APP_LOG("mqtt: connecting to %s:%u", active.host, (unsigned)active.port); break;
    case MQTT_EVENT_CONNECTED: APP_LOG("mqtt: connected, subscribing to %s", active.topic); break;
    case MQTT_EVENT_SUBSCRIBED: APP_LOG("mqtt: subscribed"); break;
    case MQTT_EVENT_DISCONNECTED: APP_LOG("mqtt: disconnected"); break;
    case MQTT_EVENT_ERROR:
      if (e->error_handle) {
        APP_LOG("mqtt: error type %d, connect code %d, esp-tls 0x%x, errno %d", (int)e->error_handle->error_type,
                (int)e->error_handle->connect_return_code, (unsigned)e->error_handle->esp_tls_last_esp_err,
                e->error_handle->esp_transport_sock_errno);
      } else {
        APP_LOG("mqtt: error (no details)");
      }
      break;
    case MQTT_EVENT_DATA:
      if (e->current_data_offset == 0) APP_LOG("mqtt: message, %d bytes%s", e->total_data_len, e->retain ? " (retained, ignored)" : "");
      break;
    default: break;
  }
}

static void on_event(void *, esp_event_base_t, int32_t, void *event_data) {
  const esp_mqtt_event_handle_t e = (esp_mqtt_event_handle_t)event_data;
  log_event(e);
  switch (e->event_id) {
    // A failure stays shown through the retries until a connection succeeds, rather than
    // flickering back to "Connecting" every reconnect attempt.
    case MQTT_EVENT_BEFORE_CONNECT:
      session_up = false;
      attempt_failed = false;
      if (status != MQTT_LOGIN_FAILED && status != MQTT_ERROR) status = MQTT_CONNECTING;
      break;
    case MQTT_EVENT_DISCONNECTED:  // auto-reconnect is on
      if (!session_up && !attempt_failed) {
        // The attempt ended without an error event: in this esp-mqtt version that's a
        // connect timeout (nothing answered at all).
        status = MQTT_ERROR;
        char text[MQTT_PAYLOAD_MAX];
        snprintf(text, sizeof text, "No answer from %s:%u. Is the clock on the same network as the broker?",
                 active.host, (unsigned)active.port);
        report_text(text);
      } else if (status != MQTT_LOGIN_FAILED && status != MQTT_ERROR) {
        status = MQTT_CONNECTING;
      }
      session_up = false;
      break;
    case MQTT_EVENT_CONNECTED:
      session_up = true;
      status = MQTT_CONNECTED;
      if (errors_reported) post_local("Connected to %s:%u.", active.host, (unsigned)active.port);
      errors_reported = 0;
      last_error[0] = 0;
      if (esp_mqtt_client_subscribe(e->client, active.topic, 1) < 0) {
        post_local("Connected, but couldn't subscribe to \"%s\".", active.topic);
      }
      break;
    case MQTT_EVENT_ERROR:
      if (e->error_handle && e->error_handle->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED &&
          (e->error_handle->connect_return_code == MQTT_CONNECTION_REFUSE_BAD_USERNAME ||
           e->error_handle->connect_return_code == MQTT_CONNECTION_REFUSE_NOT_AUTHORIZED)) {
        status = MQTT_LOGIN_FAILED;
      } else {
        status = MQTT_ERROR;
      }
      attempt_failed = true;
      report_error(e->error_handle);
      break;
    case MQTT_EVENT_DATA: {
      // Keep only the first fragment of a long message (it gets truncated anyway), and
      // skip retained messages: the broker replays those on every (re)subscribe.
      if (e->current_data_offset != 0 || e->retain) break;
      inbox_item item;
      item.len = (uint16_t)(e->data_len < MQTT_PAYLOAD_MAX ? e->data_len : MQTT_PAYLOAD_MAX);
      memcpy(item.data, e->data, item.len);
      if (xQueueSend(inbox, &item, 0) != pdTRUE) dropped++;
      break;
    }
    default:
      break;
  }
}

static void restart_client(void) {
  if (client) {
    APP_LOG("mqtt: stopping the old client");
    esp_mqtt_client_destroy(client);  // stops its task first; no more events after this
    client = NULL;
    APP_LOG("mqtt: old client stopped");
  }
  xSemaphoreTake(pending_lock, portMAX_DELAY);
  active = pending;
  xSemaphoreGive(pending_lock);
  last_error[0] = 0;  // new settings: report their errors afresh
  errors_reported = 0;
  if (!active.host[0]) return;

  status = MQTT_CONNECTING;
  esp_mqtt_client_config_t c = {};
  c.host = active.host;
  c.port = active.port;
  c.transport = MQTT_TRANSPORT_OVER_TCP;
  c.client_id = client_id;
  c.username = active.user[0] ? active.user : NULL;
  c.password = active.pass[0] ? active.pass : NULL;
  c.keepalive = KEEPALIVE_S;
  c.network_timeout_ms = NETWORK_TIMEOUT_MS;
  client = esp_mqtt_client_init(&c);  // copies the strings
  if (!client) {
    APP_LOG("mqtt: client init failed");
    status = MQTT_ERROR;
    return;
  }
  esp_mqtt_client_register_event(client, MQTT_EVENT_ANY, on_event, NULL);
  const esp_err_t err = esp_mqtt_client_start(client);
  APP_LOG("mqtt: client %s for %s:%u, topic %s, user %s, id %s", err == ESP_OK ? "started" : "failed to start",
          active.host, (unsigned)active.port, active.topic, active.user[0] ? active.user : "(none)", client_id);
  if (err != ESP_OK) status = MQTT_ERROR;
}

static void worker_task(void *) {
  for (;;) {
    // Requests made during a restart collapse into one more pass, with the newest config.
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    restart_client();
  }
}

void mqtt_platform_init(void) {
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  snprintf(client_id, sizeof client_id, "checkpoint-clock-%02x%02x%02x", mac[3], mac[4], mac[5]);
  inbox = xQueueCreate(INBOX_DEPTH, sizeof(inbox_item));
  pending_lock = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(worker_task, "mqtt_cfg", WORKER_STACK, NULL, WORKER_PRIO, &worker, WORKER_CORE);
}

void mqtt_platform_start(const mqtt_config *cfg) {
  xSemaphoreTake(pending_lock, portMAX_DELAY);  // held only for the copy, by either side
  pending = *cfg;
  xSemaphoreGive(pending_lock);
  xTaskNotifyGive(worker);
}

mqtt_status mqtt_platform_status(void) {
  return (mqtt_status)status.load();
}

bool mqtt_platform_receive(char *buf, size_t size, size_t *len) {
  inbox_item item;
  if (xQueueReceive(inbox, &item, 0) != pdTRUE) return false;
  *len = item.len < size ? item.len : size;
  memcpy(buf, item.data, *len);
  return true;
}

uint32_t mqtt_platform_dropped(void) {
  return dropped.load();
}

#endif  // ARDUINO
