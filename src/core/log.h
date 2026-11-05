#pragma once

// Minimal printf-style logging to the serial port (ESP32) or stdout (desktop).
#ifdef ARDUINO
#include <Arduino.h>
#define APP_LOG(fmt, ...) Serial.printf(fmt "\n", ##__VA_ARGS__)
#else
#include <stdio.h>
#define APP_LOG(fmt, ...) printf(fmt "\n", ##__VA_ARGS__)
#endif
