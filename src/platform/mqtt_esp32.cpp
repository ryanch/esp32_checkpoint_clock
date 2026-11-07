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
#include <string.h>
#include <esp_mac.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "mqtt_client.h"
#include "core/mqtt.h"
#include "core/notifications.h"

#define INBOX_DEPTH NOTIFY_MAX  // a full store's worth of burst
#define NETWORK_TIMEOUT_MS 5000
#define KEEPALIVE_S 60
#define WORKER_STACK 4096
#define WORKER_PRIO 1
#define WORKER_CORE 0  // with WiFi, away from the LVGL loop on core 1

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

static void on_event(void *, esp_event_base_t, int32_t, void *event_data) {
  const esp_mqtt_event_handle_t e = (esp_mqtt_event_handle_t)event_data;
  switch (e->event_id) {
    // A failure stays shown through the retries until a connection succeeds, rather than
    // flickering back to "Connecting" every reconnect attempt.
    case MQTT_EVENT_BEFORE_CONNECT:
    case MQTT_EVENT_DISCONNECTED:  // auto-reconnect is on
      if (status != MQTT_LOGIN_FAILED && status != MQTT_ERROR) status = MQTT_CONNECTING;
      break;
    case MQTT_EVENT_CONNECTED:
      status = MQTT_CONNECTED;
      esp_mqtt_client_subscribe(e->client, active.topic, 1);
      break;
    case MQTT_EVENT_ERROR:
      if (e->error_handle && e->error_handle->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED &&
          (e->error_handle->connect_return_code == MQTT_CONNECTION_REFUSE_BAD_USERNAME ||
           e->error_handle->connect_return_code == MQTT_CONNECTION_REFUSE_NOT_AUTHORIZED)) {
        status = MQTT_LOGIN_FAILED;
      } else {
        status = MQTT_ERROR;
      }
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
    esp_mqtt_client_destroy(client);  // stops its task first; no more events after this
    client = NULL;
  }
  xSemaphoreTake(pending_lock, portMAX_DELAY);
  active = pending;
  xSemaphoreGive(pending_lock);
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
    status = MQTT_ERROR;
    return;
  }
  esp_mqtt_client_register_event(client, MQTT_EVENT_ANY, on_event, NULL);
  if (esp_mqtt_client_start(client) != ESP_OK) status = MQTT_ERROR;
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
