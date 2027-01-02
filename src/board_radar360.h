// board_radar360.h — GeekMagic Radar 360 (model RD03, stock name "radar21en").
//   ESP32-S3R8 (16 MiB flash, 8 MiB PSRAM), round 2.1" 360x360 IPS screen,
//   GC9B72 controller over SPI.
// EXPERIMENTAL: never run on a real device. The pin map was found by the
// authors of github.com/scottbambrick/esphome-geekmagic-radar-360 (MIT) on
// their own devices.
#pragma once
#define TFT_SCLK 12
#define TFT_MOSI 11
#define TFT_DC   13
#define TFT_RST  8
#define TFT_CS   -1      // tied low on the board
#define TFT_BL   5       // lit when the pin is low
#define TFT_BGR  0
#define TFT_BL_DEFAULT_INVERTED true
#define HAS_LDR  0
#define ADC_MAX  4095
#define USP_PANEL_GC9B72 1
// The fastest SPI clock that was tried on this device.
#define TFT_SPI_HZ 20000000
// The round screens (MiniRound.h) take the whole 360 x 360 glass. The others
// stay 240 x 240 points, in its middle: that square fits inside the circle with its corners (170 points from the
// centre, the edge is at 180). The margin is the same on all four sides, so
// it is right in every rotation.
#define TFT_MARGIN 60
#define TFT_COL_OFFSET1 TFT_MARGIN
#define TFT_ROW_OFFSET1 TFT_MARGIN
#define TFT_COL_OFFSET2 TFT_MARGIN
#define TFT_ROW_OFFSET2 TFT_MARGIN
