// ESP32 audio backend: the WT32-SC01-PLUS speaker port is driven by an NS4168 I2S
// amplifier. A task on core 0 (LVGL runs on core 1) renders samples and writes them to
// I2S; it sleeps on a task notification while the synth is silent.
#ifdef ARDUINO

#include <Arduino.h>
#include <driver/i2s.h>
#include "core/audio.h"
#include "core/log.h"
#include "core/sound.h"

#define I2S_PORT I2S_NUM_0
#define PIN_LRCK 35
#define PIN_BCLK 36
#define PIN_DOUT 37
#define FRAMES 256  // samples rendered per write

static TaskHandle_t task;

static void audio_task(void *) {
  static int16_t mono[FRAMES];
  static int16_t stereo[FRAMES * 2];  // the same sample on both channels, whichever the amp uses
  for (;;) {
    if (!sound_render(mono, FRAMES)) {
      i2s_zero_dma_buffer(I2S_PORT);
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      continue;
    }
    for (int i = 0; i < FRAMES; i++) stereo[2 * i] = stereo[2 * i + 1] = mono[i];
    size_t written;
    i2s_write(I2S_PORT, stereo, sizeof stereo, &written, portMAX_DELAY);
  }
}

void audio_start(void) {
  i2s_config_t cfg = {};
  cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
  cfg.sample_rate = SOUND_RATE;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.dma_buf_count = 4;
  cfg.dma_buf_len = FRAMES;
  cfg.tx_desc_auto_clear = true;  // silence, not a repeated buffer, if we fall behind
  i2s_pin_config_t pins = {};
  pins.mck_io_num = I2S_PIN_NO_CHANGE;
  pins.bck_io_num = PIN_BCLK;
  pins.ws_io_num = PIN_LRCK;
  pins.data_out_num = PIN_DOUT;
  pins.data_in_num = I2S_PIN_NO_CHANGE;
  if (i2s_driver_install(I2S_PORT, &cfg, 0, NULL) != ESP_OK || i2s_set_pin(I2S_PORT, &pins) != ESP_OK) {
    APP_LOG("audio: I2S init failed");
    return;
  }
  xTaskCreatePinnedToCore(audio_task, "audio", 4096, NULL, 5, &task, 0);
}

void audio_wake(void) {
  if (task) xTaskNotifyGive(task);
}

#endif  // ARDUINO
