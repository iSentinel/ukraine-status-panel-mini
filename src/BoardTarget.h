#pragma once
// Development boards: serial-only until board-bound OTA is qualified.
#if (defined(USP_BOARD_SDC2) + defined(USP_BOARD_C2) + defined(USP_BOARD_NMTV) + defined(USP_BOARD_PRO) + defined(USP_BOARD_RADAR360) + defined(USP_BOARD_AMOLED216) + defined(USP_BOARD_MUMA154) + defined(USP_BOARD_STRIP349)) > 1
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
#elif defined(USP_BOARD_RADAR360) || defined(USP_BOARD_AMOLED216) || \
      defined(USP_BOARD_MUMA154) || defined(USP_BOARD_STRIP349)
#if !defined(CONFIG_IDF_TARGET_ESP32S3) || !CONFIG_IDF_TARGET_ESP32S3
#error "ESP32-S3 required"
#endif
#else
#error "Select explicit ESP32 board"
#endif
#elif !defined(ARDUINO_ARCH_ESP8266)
#error "Unsupported architecture"
#elif defined(USP_BOARD_SDC2) || defined(USP_BOARD_C2) || defined(USP_BOARD_NMTV) || defined(USP_BOARD_PRO) || defined(USP_BOARD_RADAR360) || defined(USP_BOARD_AMOLED216) || defined(USP_BOARD_MUMA154) || defined(USP_BOARD_STRIP349)
#error "ESP32 board on ESP8266"
#endif

#if defined(USP_BOARD_SDC2)
#define FW_BOARD "sdc2"
#define FW_HOST_MODEL "sdc2"  // model word in the network name
#include "board_sdc2.h"
#elif defined(USP_BOARD_C2)
#define FW_BOARD "c2"
#define FW_HOST_MODEL "c2"  // model word in the network name
#include "board_c2.h"
#elif defined(USP_BOARD_NMTV)
#define FW_BOARD "nmtv"
#define FW_HOST_MODEL "nmtv"  // model word in the network name
#include "board_nmtv.h"
#elif defined(USP_BOARD_PRO)
#define FW_BOARD "pro"
#define FW_HOST_MODEL "pro"  // model word in the network name
#include "board_pro.h"
#elif defined(USP_BOARD_RADAR360)
#define FW_BOARD "radar360"
#define FW_HOST_MODEL "radar360"  // model word in the network name
#include "board_radar360.h"
#elif defined(USP_BOARD_AMOLED216)
#define FW_BOARD "amoled216"
#define FW_HOST_MODEL "amoled216"  // model word in the network name
#include "board_amoled216.h"
#elif defined(USP_BOARD_MUMA154)
#define FW_BOARD "muma154"
#define FW_HOST_MODEL "muma154"  // model word in the network name
#include "board_muma154.h"
#elif defined(USP_BOARD_STRIP349)
#if USP_STRIP349_V1
#define FW_BOARD "strip349v1"   // the first version has other pins
#else
#define FW_BOARD "strip349"
#endif
#define FW_HOST_MODEL "strip349"  // model word in the network name
#include "board_strip349.h"
#else
#define FW_BOARD "esp8266"
// The first SmallTV and the SDPro clock run this build too; Ultra is the
// tested model and the most common one, so the name says "ultra".
#define FW_HOST_MODEL "ultra"  // model word in the network name
#include "board_esp8266.h"
#endif
