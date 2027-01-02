// SpotPear ESP32-S3 1.54" "MUMA" (the wooden horse): ESP32-S3R8, 16 MiB
// flash, 8 MiB PSRAM, 240 x 240 ST7789 screen, optional touch and battery.
// Pins from the maker's page and from the board "sp-esp32-s3-1.54-muma" of
// https://github.com/78/xiaozhi-esp32 (MIT); both say the same.
// Not checked on a real board yet.
#pragma once
#define TFT_SCLK 4
#define TFT_MOSI 2
#define TFT_DC 47
#define TFT_RST 38
#define TFT_CS 5
#define TFT_BL 42        // lit when the pin is low
#define TFT_BGR 0
#define TFT_BL_DEFAULT_INVERTED true
#define HAS_LDR 0
#define ADC_MAX 4095
// On the battery the board stays on only while this pin is high.
#define TFT_PWR_PIN 3
#define TFT_PWR_ON HIGH
