// board_sdc2.h — pin map of the JUZIPi SD PRO clock with the "SDC2" board.
//   ESP8684H (ESP32-C2), 4 MiB flash, 1.54" 240x240 ST7789 IPS over SPI.
//
// Pins from smalltv-mod v3.17.0 (src/board_esp32c2.h, SMALLTV_C2_SDC2),
// which took them from the CAW Clock driver for this board and confirmed
// them on an ESP8684H rev v2.0. The ESP32-C2 can put SPI on any pins, so
// the clock and data pins are given to the SPI bus explicitly.
#pragma once

#define TFT_SCLK    1   // SPI clock
#define TFT_MOSI    2   // SPI data
#define TFT_DC      0   // data/command
#define TFT_RST     3   // reset
#define TFT_BL      5   // backlight (PWM)
#define TFT_CS     -1   // CS is tied to GND on the panel: never driven

// Panel colour order: RGB, as on the ESP8266 SmallTV.
#define TFT_BGR     0

// The backlight is lit while the pin is LOW. Can be changed in the web page.
#define TFT_BL_DEFAULT_INVERTED true

// This board has no light sensor: automatic brightness is left out.
#define HAS_LDR     0
#define ADC_MAX  4095   // ESP32-C2 ADC is 12-bit (not used while HAS_LDR == 0)
