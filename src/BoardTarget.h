#pragma once
// Development boards: serial-only until board-bound OTA is qualified.
#if (defined(USP_BOARD_SDC2) + defined(USP_BOARD_C2) + defined(USP_BOARD_NMTV) + defined(USP_BOARD_PRO)) > 1
#error "Select exactly one board"
#endif
#if defined(ARDUINO_ARCH_ESP32)
#include <sdkconfig.h>
#if defined(USP_BOARD_SDC2) || defined(USP_BOARD_C2)
#if !defined(CONFIG_IDF_TARGET_ESP32C2) || !CONFIG_IDF_TARGET_ESP32C2
#error "ESP32-C2 required"
#endif
#elif defined(USP_BOARD_NMTV) || defined(USP_BOARD_PRO)
#if !defined(CONFIG_IDF_TARGET_ESP32) || !CONFIG_IDF_TARGET_ESP32
#error "Classic ESP32 required"
#endif
#else
#error "Select explicit ESP32 board"
#endif
#elif !defined(ARDUINO_ARCH_ESP8266)
#error "Unsupported architecture"
#elif defined(USP_BOARD_SDC2) || defined(USP_BOARD_C2) || defined(USP_BOARD_NMTV) || defined(USP_BOARD_PRO)
#error "ESP32 board on ESP8266"
#endif

#if defined(USP_BOARD_SDC2)
#define FW_BOARD "sdc2"
#include "board_sdc2.h"
#elif defined(USP_BOARD_C2)
#define FW_BOARD "c2"
#define USP_EXPERIMENTAL_BOARD 1
#include "board_c2.h"
#elif defined(USP_BOARD_NMTV)
#define FW_BOARD "nmtv"
#define USP_EXPERIMENTAL_BOARD 1
#include "board_nmtv.h"
#elif defined(USP_BOARD_PRO)
#define FW_BOARD "pro"
#define USP_EXPERIMENTAL_BOARD 1
#include "board_pro.h"
#else
#define FW_BOARD "esp8266"
#include "board_esp8266.h"
#endif
