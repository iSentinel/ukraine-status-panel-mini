// Waveshare ESP32-S3-Touch-LCD-3.49, also sold by SpotPear: ESP32-S3R8,
// 16 MiB flash, 8 MiB PSRAM, a long 172 x 640 LCD (AXS15231B over QSPI).
// Pins from https://docs.waveshare.com/ESP32-S3-Touch-LCD-3.49 and from the
// boards "esp32-s3-touch-lcd-3.49" of https://github.com/78/xiaozhi-esp32
// (MIT). The build flag USP_STRIP349_V1=1 is for the first version of the
// board; the second one has "Rev1.1" or "V2" on it.
// Not checked on a real board yet.
#pragma once
#define TFT_QSPI_CS 9
#define TFT_QSPI_SCLK 10
#define TFT_QSPI_D0 11
#define TFT_QSPI_D1 12
#define TFT_QSPI_D2 13
#define TFT_QSPI_D3 14
#if USP_STRIP349_V1
#define TFT_RST 21
#define TFT_BL 8
#else
#define TFT_RST -1       // on the chip with more pins, see PanelAxs15231b.h
#define TFT_BL 42
#endif
#define TFT_BGR 0
#define TFT_BL_DEFAULT_INVERTED true   // lit when the pin is low
#define HAS_LDR 0
#define ADC_MAX 4095
// The chip with more pins (TCA9554): the power, the reset, the backlight.
#define BOARD_I2C_SDA 47
#define BOARD_I2C_SCL 48
// The glass as the owner sees it, lying on its long side.
#define GLASS_WIDTH 640
#define GLASS_HEIGHT 172
