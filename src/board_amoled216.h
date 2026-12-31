// Waveshare ESP32-S3-Touch-AMOLED-2.16: ESP32-S3R8, 16 MiB flash, 8 MiB
// PSRAM, 480 x 480 AMOLED (CO5300 over QSPI), touch CST9220, power chip
// AXP2101. Pins from pin_config.h of the maker's examples:
// https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-2.16
// Not checked on a real board yet.
#pragma once
#define TFT_QSPI_CS 12
#define TFT_QSPI_SCLK 38
#define TFT_QSPI_D0 4
#define TFT_QSPI_D1 5
#define TFT_QSPI_D2 6
#define TFT_QSPI_D3 7
#define TFT_RST 39
#define TFT_BGR 0
#define USP_PANEL_CO5300 1
// The points shine themselves: there is no backlight pin to turn over.
#define TFT_BL_DEFAULT_INVERTED false
#define HAS_LDR 0
#define ADC_MAX 4095
// The glass has 480 x 480 points. A 240 x 240 screen is drawn in memory and
// then enlarged (MiniGlass.h), so it needs no offsets on the panel itself.
#define TFT_MARGIN 120
// One I2C bus for the touch, the power chip, the clock and the motion sensor.
#define BOARD_I2C_SDA 15
#define BOARD_I2C_SCL 14
#define TOUCH_INT 11
#define TOUCH_RST 40
#define BOARD_KEY 18   // the owner's button, LOW while pressed
